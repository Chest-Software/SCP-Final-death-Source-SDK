// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include "d3d11_shader_shadow.h"

#include <wrl/client.h>

namespace scp::dx11
{
#ifndef SCP_NATIVE_MATERIALS
class SourceShaderLibrary;
#endif

struct ShaderBytecode
{
    const void* bytes;
    size_t size;
};

struct IndexedMesh
{
    ID3D11Buffer* vertices;
    UINT vertexStride;
    UINT vertexOffset;
    ID3D11Buffer* indices;
    DXGI_FORMAT indexFormat;
    UINT indexCount;
    UINT startIndex;
    INT baseVertex;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    bool staticVertices = false;
    ID3D11Buffer* flex = nullptr;
    UINT flexStride = 0, flexOffset = 0;
    ID3D11Buffer* color = nullptr;
    UINT colorStride = 0, colorOffset = 0;
};

class DrawPass final
{
public:
    HRESULT Create(ID3D11Device* device, const MaterialPass& material,
        ShaderBytecode vertex, ShaderBytecode pixel,
        const D3D11_INPUT_ELEMENT_DESC* layout, UINT layoutSize);
#ifndef SCP_NATIVE_MATERIALS
    HRESULT CreateFromSource(ID3D11Device* device, const MaterialPass& material, SourceShaderLibrary& library,
        int vertexDynamic, int pixelDynamic, const D3D11_INPUT_ELEMENT_DESC* layout, UINT layoutSize, bool projected = false, int contact = 0);
#endif

    bool contactActive = false;
    HRESULT DrawIndexed(ID3D11DeviceContext* context, const IndexedMesh& mesh, UINT stencilReference = 0) const;

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixel;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;
};
}
