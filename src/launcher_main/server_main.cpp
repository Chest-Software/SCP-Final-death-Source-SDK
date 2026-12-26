// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace fs = std::filesystem;

namespace
{
constexpr wchar_t kEngineFlag[] = L"-scp-server-engine";

bool ReadLaunchCommands( const fs::path &path, std::wstring &arguments, bool &insecure )
{
    std::ifstream file( path, std::ios::binary );
    if ( !file )
    {
        std::fwprintf( stderr, L"Could not open %ls. Keep servstart.cfg beside the server EXE.\n", path.c_str() );
        return false;
    }

    const std::string bytes{ std::istreambuf_iterator<char>( file ), std::istreambuf_iterator<char>() };
    if ( bytes.empty() || bytes.size() > 32767 || bytes.find( '\0' ) != std::string::npos )
    {
        std::fwprintf( stderr, L"servstart.cfg must contain a short list of server commands.\n" );
        return false;
    }

    const int count = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>( bytes.size() ), nullptr, 0 );
    if ( !count )
    {
        std::fwprintf( stderr, L"Save servstart.cfg as UTF-8.\n" );
        return false;
    }
    std::wstring contents( count, L'\0' );
    MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>( bytes.size() ), contents.data(), count );

    std::wstring command;
    bool quoted = false;
    bool comment = false;
    const auto appendCommand = [&]()
    {
        const auto first = command.find_first_not_of( L" \t" );
        if ( first != std::wstring::npos )
        {
            const std::wstring_view entry = std::wstring_view( command ).substr(
                first, command.find_last_not_of( L" \t" ) - first + 1 );
            if ( entry == L"-insecure" )
            {
                insecure = true;
            }
            else
            {
                arguments += L" +";
                arguments.append( entry );
            }
        }
        command.clear();
    };

    const size_t start = contents.front() == 0xFEFF ? 1 : 0;
    for ( size_t i = start; i < contents.size(); ++i )
    {
        const wchar_t c = contents[i];
        if ( c == L'\r' || c == L'\n' )
        {
            if ( quoted )
                break;
            appendCommand();
            comment = false;
            continue;
        }
        if ( comment )
            continue;
        if ( !quoted && c == L'/' && i + 1 < contents.size() && contents[i + 1] == L'/' &&
             ( command.empty() || command.back() == L' ' || command.back() == L'\t' ) )
        {
            comment = true;
            continue;
        }
        if ( !quoted && c == L';' )
        {
            appendCommand();
            continue;
        }
        if ( c == L'"' )
            quoted = !quoted;
        command += c;
    }

    if ( quoted )
    {
        std::fwprintf( stderr, L"Unclosed quote in servstart.cfg.\n" );
        return false;
    }
    appendCommand();
    if ( arguments.empty() )
    {
        std::fwprintf( stderr, L"No server commands in servstart.cfg.\n" );
        return false;
    }
    return true;
}

int RunEngine( const fs::path &root )
{
    const fs::path bin = root / L"bin" / L"x64";
    const fs::path dll = bin / L"dedicated.dll";
    if ( !SetDllDirectoryW( bin.c_str() ) || !SetEnvironmentVariableW( L"SDK_EXEC_DIR", root.c_str() ) )
    {
        std::fwprintf( stderr, L"Could not set the server engine directory (Windows error %lu).\n", GetLastError() );
        return 1;
    }
    const HMODULE engine = LoadLibraryExW( dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH );
    if ( !engine )
    {
        std::fwprintf( stderr, L"Could not load %ls (Windows error %lu).\n", dll.c_str(), GetLastError() );
        return 1;
    }
    using DedicatedMain = int (WINAPI *)( HINSTANCE, HINSTANCE, LPSTR, int );
    const auto run = reinterpret_cast<DedicatedMain>( GetProcAddress( engine, "DedicatedMain" ) );
    if ( !run )
    {
        std::fwprintf( stderr, L"DedicatedMain was not found in dedicated.dll.\n" );
        return 1;
    }
    return run( GetModuleHandleW( nullptr ), nullptr, nullptr, SW_SHOWNORMAL );
}

int StartServer( const fs::path &exe )
{
    const fs::path root = exe.parent_path();
    const fs::path cfg = root / L"servstart.cfg";
    std::wstring arguments;
    bool insecure = false;
    if ( !ReadLaunchCommands( cfg, arguments, insecure ) )
        return 1;

    std::wstring command = L"\"" + exe.wstring() + L"\" " + kEngineFlag + L" -console -game scp";
    if ( insecure )
        command += L" -insecure";
    command += arguments;
    if ( command.size() >= 32767 )
    {
        std::fwprintf( stderr, L"servstart.cfg has too many server commands.\n" );
        return 1;
    }

    std::wprintf( L"Loading %ls\n", cfg.c_str() );
    std::fflush( stdout );
    // DedicatedMain reads the process command line and allocates its own console.
    STARTUPINFOW startup{};
    startup.cb = sizeof( startup );
    PROCESS_INFORMATION child{};
    if ( !CreateProcessW( exe.c_str(), command.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, root.c_str(), &startup, &child ) )
    {
        std::fwprintf( stderr, L"Could not start the server (Windows error %lu).\n", GetLastError() );
        return 1;
    }
    CloseHandle( child.hThread );
    DWORD status = 1;
    if ( WaitForSingleObject( child.hProcess, INFINITE ) == WAIT_OBJECT_0 )
        GetExitCodeProcess( child.hProcess, &status );
    CloseHandle( child.hProcess );
    return static_cast<int>( status );
}
}

int wmain( int argc, wchar_t **argv )
{
    std::wstring path( 32768, L'\0' );
    const DWORD length = GetModuleFileNameW( nullptr, path.data(), static_cast<DWORD>( path.size() ) );
    if ( !length || length >= path.size() )
    {
        std::fwprintf( stderr, L"Could not find the server EXE directory.\n" );
        return 1;
    }
    path.resize( length );
    const fs::path exe( path );
    if ( argc > 1 && std::wstring_view( argv[1] ) == kEngineFlag )
        return RunEngine( exe.parent_path() );

    const int status = StartServer( exe );
    if ( status )
    {
        std::fwprintf( stderr, L"Server exited with code %d. Press Enter to close.\n", status );
        if ( GetFileType( GetStdHandle( STD_INPUT_HANDLE ) ) == FILE_TYPE_CHAR )
            std::getwchar();
    }
    return status;
}
