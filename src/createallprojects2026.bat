@rem BEGIN Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
@echo off
setlocal
pushd "%~dp0"
devtools\bin\vpc.exe /2022 /win64 /hl2 /define:SOURCESDK /define:VS2026 +everything /mksln everything.sln
if "%errorlevel%"=="0" python "%~dp0vphysics_jolt\register_solution.py" "everything.sln"

set "vpcResult=%errorlevel%"

if not "%vpcResult%"=="0" goto finish

powershell -NoProfile -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "Get-ChildItem -Path . -Recurse -Filter '*.vcxproj' -File | ForEach-Object {" ^
    "    $old = [IO.File]::ReadAllText($_.FullName);" ^
    "    $new = $old.Replace('<PlatformToolset>v143</PlatformToolset>', '<PlatformToolset>v145</PlatformToolset>');" ^
    "    if ($old -ne $new) {" ^
    "        [IO.File]::WriteAllText($_.FullName, $new, [Text.UTF8Encoding]::new($false));" ^
    "        Write-Host ('[UPDATED] ' + $_.Name) -ForegroundColor Green;" ^
    "    }" ^
    "}"

set "vpcResult=%errorlevel%"

if not "%vpcResult%"=="0" goto finish

echo.
echo [OK] Visual Studio 2026 projects ready.

:finish
popd
pause
exit /b %vpcResult%
@rem END Chest-Software
