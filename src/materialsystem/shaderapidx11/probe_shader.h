// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include <string_view>

namespace scp::dx11
{
struct ProbeBinding { int slot, worldTexCoord; };
inline ProbeBinding ProbeBindingFor(std::string_view name)
{
    if (name == "lightmappedgeneric_ps20b" || name == "lightmappedgeneric_ps20") return {2,4};
    if (name == "vertexlit_and_unlit_generic_bump_ps30" || name == "vertexlit_and_unlit_generic_bump_ps20b" ||
        name == "vertexlit_and_unlit_generic_bump_ps20") return {1,6};
    if (name == "vertexlit_and_unlit_generic_ps30" || name == "vertexlit_and_unlit_generic_ps20b" ||
        name == "vertexlit_and_unlit_generic_ps20") return {1,7};
    if (name == "pbr_ps30") return {2,3};
    if (name == "pbr_ps20b") return {2,4};
    return {-1,-1};
}
}
