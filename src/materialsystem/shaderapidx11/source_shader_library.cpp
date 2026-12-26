// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "source_shader_library.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <string_view>

#include "filesystem.h"
#include "source_shader_vcs.h"
#include "dx9asm/dx9asm_translator.h"
#include "probe_shader.inl"
#include "contact_bytecode.inc"

namespace scp::dx11
{
namespace
{
constexpr auto InvalidFile = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
constexpr unsigned MaxArchiveSize = 128 * 1024 * 1024;

bool NormalizeName(const char* name, std::string& normalized)
{
    if (!name)
        return false;
    for (char c : std::string_view(name))
    {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if ((c < 'a' || c > 'z') && (c < '0' || c > '9') && c != '_' && c != '-')
            return false;
        normalized.push_back(c);
    }
    return !normalized.empty();
}
}

HRESULT TranslateShaderBytecode(const void* code, size_t size, std::vector<std::uint8_t>& output,
    ShaderAlphaFunc_t alpha, std::uint32_t referenceBits, int contact, bool hdrOutput)
try
{
    if (!code || size < 2 * sizeof(std::uint32_t) || size % sizeof(std::uint32_t) ||
        alpha < SHADER_ALPHAFUNC_NEVER || alpha > SHADER_ALPHAFUNC_ALWAYS)
        return E_INVALIDARG;
    std::vector<std::uint32_t> tokens(size / sizeof(std::uint32_t));
    std::memcpy(tokens.data(), code, size);
    const auto stage = tokens.front() >> 16;
    const auto version = (tokens.front() >> 8) & 0xff;
    if ((stage != 0xfffe && stage != 0xffff) || version < 1 || version > 3 || tokens.back() != 0x0000ffffu)
        return InvalidFile;

    dxup::dx9asm::ShaderBytecode* raw = nullptr;
    dxup::dx9asm::LightFilter filter;
    if (contact > 0) filter = {ContactDepth0, ContactCode0, std::size(ContactCode0), ContactTemps0, unsigned(contact)};
    if (contact < 0) filter = {ContactDepth1, ContactCode1, std::size(ContactCode1), ContactTemps1, unsigned(-contact)};
    dxup::dx9asm::toDXBC(tokens.data(), tokens.size(), &raw,
        {static_cast<D3DCMPFUNC>(D3DCMP_NEVER + alpha), referenceBits, filter, hdrOutput});
    const std::unique_ptr<dxup::dx9asm::ShaderBytecode> translated(raw);
    if (!translated)
        return E_NOTIMPL;
    const auto* bytes = translated->getBytecode();
    output.assign(bytes, bytes + translated->getByteSize());
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

HRESULT SourceShaderLibrary::StoreArchive(const char* name, std::vector<std::uint8_t> file)
try
{
    std::string key;
    if (file.empty() || file.size() > MaxArchiveSize || !NormalizeName(name, key))
        return E_INVALIDARG;
    m_archives.insert_or_assign(key, Archive{std::move(file), {}});
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

HRESULT SourceShaderLibrary::OpenArchive(const std::string& name, Archive& archive)
{
    if (!m_filesystem)
        return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

    for (const char* dir : {"shaders/fxc/", "shaders/vsh/", "shaders/psh/"})
    {
        const auto path = dir + name + ".vcs";
        FileHandle_t file = m_filesystem->Open(path.c_str(), "rb", "GAME");
        if (!file)
            continue;

        struct CloseFile
        {
            IFileSystem* filesystem;
            FileHandle_t file;
            ~CloseFile() { filesystem->Close(file); }
        } close{m_filesystem, file};

        const unsigned size = m_filesystem->Size(file);
        if (!size || size > MaxArchiveSize)
            return InvalidFile;
        archive.file.resize(size);
        if (m_filesystem->Read(archive.file.data(), size, file) != static_cast<int>(size))
            return InvalidFile;
        return S_OK;
    }
    return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}

HRESULT SourceShaderLibrary::Resolve(const char* name, ShaderStage stage, int staticIndex, int dynamicIndex,
    ShaderBytecode& program, ShaderAlphaFunc_t alpha, float reference, bool projected, int contact)
try
{
    program = {};
    std::string key;
    if (staticIndex < 0 || dynamicIndex < 0 || !NormalizeName(name, key) ||
        alpha < SHADER_ALPHAFUNC_NEVER || alpha > SHADER_ALPHAFUNC_ALWAYS ||
        !std::isfinite(reference) || reference < 0 || reference > 1 ||
        (stage != ShaderStage::Pixel && alpha != SHADER_ALPHAFUNC_ALWAYS))
        return E_INVALIDARG;
    auto archive = m_archives.find(key);
    if (archive == m_archives.end())
    {
        Archive loaded;
        const auto result = OpenArchive(key, loaded);
        if (FAILED(result))
            return result;
        archive = m_archives.emplace(key, std::move(loaded)).first;
    }

    auto& shaders = archive->second.programs;
    std::uint32_t referenceBits = 0;
    if (alpha != SHADER_ALPHAFUNC_ALWAYS && reference != 0)
        std::memcpy(&referenceBits, &reference, sizeof(referenceBits));
    const auto index = std::make_tuple(stage, staticIndex, dynamicIndex, alpha, referenceBits, projected, contact);
    const auto expected = stage == ShaderStage::Vertex ? 0xfffeu : 0xffffu;
    auto entry = shaders.find(index);
    if (entry == shaders.end())
    {
        auto& file = archive->second.file;
        std::vector<std::uint32_t> tokens;
        auto result = ReadSourceShader(file.data(), file.size(), staticIndex, dynamicIndex, tokens);
        if (FAILED(result))
            return result;
        if ((tokens.front() >> 16) != expected)
            return InvalidFile;

        if (projected) ProjectProbe(tokens, ProbeBindingFor(key));
        std::vector<std::uint8_t> native;
        result = TranslateShaderBytecode(tokens.data(), tokens.size() * sizeof(tokens[0]), native, alpha, referenceBits, contact,
            stage==ShaderStage::Pixel && (key.find("pbr_")==0 || key.find("lightmappedgeneric")==0 ||
                key.find("vertexlit")==0 || key.find("unlitgeneric")==0 || key.find("flashlight_")==0));
        if (FAILED(result))
            return result;
        entry = shaders.emplace(index, std::move(native)).first;
    }
    program = {entry->second.data(), entry->second.size()};
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}
}
