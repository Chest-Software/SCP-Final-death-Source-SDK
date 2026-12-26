// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <d3d11.h>

#include "materialsystem/imesh.h"

namespace scp::dx11
{
class VertexLayout final
{
public:
    HRESULT Create(VertexFormat_t format);
    void Describe(void* data, UINT firstVertex, VertexDesc_t& desc);

    const D3D11_INPUT_ELEMENT_DESC* Elements() const { return m_elements.data(); }
    UINT ElementCount() const { return m_count; }
    UINT Stride() const { return m_stride; }
    VertexFormat_t Format() const { return m_format; }

private:
    enum Field
    {
        Position, Wrinkle, BoneWeights, BoneIndices, Normal, Color, Specular,
        TexCoord, TangentS = TexCoord + VERTEX_MAX_TEXTURE_COORDINATES, TangentT, UserData, FieldCount
    };

    void Add(Field field, const char* semantic, UINT semanticIndex, DXGI_FORMAT format, UINT bytes);

    std::array<D3D11_INPUT_ELEMENT_DESC, FieldCount> m_elements{};
    std::array<UINT, FieldCount> m_offsets{};
    std::array<float, 4> m_unused{};
    VertexFormat_t m_format = VERTEX_FORMAT_UNKNOWN;
    UINT m_stride = 0;
    UINT m_count = 0;
};
}
