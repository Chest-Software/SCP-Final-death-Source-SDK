// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <windows.h>

namespace scp::dx11
{
// staticIndex is the flattened static index passed to IShaderShadow, not the on-disk record ID.
HRESULT ReadSourceShader(const void* data, size_t size, int staticIndex, int dynamicIndex,
    std::vector<std::uint32_t>& program);
}
