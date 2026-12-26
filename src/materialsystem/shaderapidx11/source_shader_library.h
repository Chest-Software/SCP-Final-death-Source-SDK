// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "d3d11_draw_pass.h"

class IFileSystem;

namespace scp::dx11
{
enum class ShaderStage { Vertex, Pixel };

HRESULT TranslateShaderBytecode(const void* code, size_t bytes, std::vector<std::uint8_t>& output,
    ShaderAlphaFunc_t alpha = SHADER_ALPHAFUNC_ALWAYS, std::uint32_t referenceBits = 0, int contact = 0, bool hdrOutput = false);

class SourceShaderLibrary final
{
public:
    explicit SourceShaderLibrary(IFileSystem* filesystem = nullptr) : m_filesystem(filesystem) {}

    HRESULT StoreArchive(const char* name, std::vector<std::uint8_t> file);
    HRESULT Resolve(const char* name, ShaderStage stage, int staticIndex, int dynamicIndex, ShaderBytecode& program,
        ShaderAlphaFunc_t alpha = SHADER_ALPHAFUNC_ALWAYS, float reference = 0, bool projected = false, int contact = 0);
    void Clear() { m_archives.clear(); }

private:
    struct Archive
    {
        std::vector<std::uint8_t> file;
        std::map<std::tuple<ShaderStage, int, int, ShaderAlphaFunc_t, std::uint32_t, bool, int>, std::vector<std::uint8_t>> programs;
    };

    HRESULT OpenArchive(const std::string& name, Archive& archive);

    IFileSystem* m_filesystem;
    std::map<std::string, Archive> m_archives;
};
}
