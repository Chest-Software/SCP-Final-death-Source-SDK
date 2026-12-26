// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_draw_pass.h"
#ifndef SCP_NATIVE_MATERIALS
#include "source_shader_library.h"
#endif

#include <utility>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <array>

namespace scp::dx11
{
#ifndef SCP_NATIVE_MATERIALS
void PostTrace(const char*,UINT,double);
HRESULT DrawPass::CreateFromSource(ID3D11Device* device, const MaterialPass& material, SourceShaderLibrary& library,
    int vertexDynamic, int pixelDynamic, const D3D11_INPUT_ELEMENT_DESC* layout, UINT layoutSize, bool projected, int contact)
{
    ShaderBytecode vertex{}, pixel{};
    if (std::getenv("SCP_DX11_STARTUP_TRACE"))
        std::fprintf(stderr, "Create pass %s %d+%d, %s %d+%d\n", material.vertexShader.c_str(),
            material.vertexCombo, vertexDynamic, material.pixelShader.c_str(), material.pixelCombo, pixelDynamic);
    auto result = library.Resolve(material.vertexShader.c_str(), ShaderStage::Vertex, material.vertexCombo, vertexDynamic, vertex);
    if (SUCCEEDED(result) && !material.pixelShader.empty())
    {
        const auto alpha = material.alphaTest ? material.alphaFunction : SHADER_ALPHAFUNC_ALWAYS;
        result = library.Resolve(material.pixelShader.c_str(), ShaderStage::Pixel, material.pixelCombo, pixelDynamic, pixel,
            alpha, material.alphaReference, projected, contact);
    }
    if (std::getenv("SCP_DX11_PROBE_TRACE") && material.pixelShader.find("pbr_") == 0)
        std::fprintf(stderr, "PBR %s %d+%d resolve %08lx bytes %zu\n",
            material.pixelShader.c_str(),material.pixelCombo,pixelDynamic,result,pixel.size);
    if (FAILED(result))
        return result;
    auto translated = material;
    translated.alphaTest = false; // The translated pixel shader now owns the alpha comparison.
    result=Create(device, translated, vertex, pixel, layout, layoutSize);
    if (material.pixelShader.find("pbr_")==0 || contact) {

        PostTrace(contact?"contact":material.pixelShader.c_str(),material.pixelCombo+pixelDynamic,double(result));
    }
    return result;
}

#endif

HRESULT DrawPass::Create(ID3D11Device* device, const MaterialPass& material,
    ShaderBytecode vertex, ShaderBytecode pixel,
    const D3D11_INPUT_ELEMENT_DESC* layout, UINT layoutSize)
{
    if (!device || !vertex.bytes || !vertex.size || ((pixel.bytes == nullptr) != (pixel.size == 0)) || !layout || !layoutSize)
        return E_INVALIDARG;
    if (material.fixedFunction || material.alphaTest || material.polygonOffset != SHADER_POLYOFFSET_DISABLE)
        return E_NOTIMPL;

    DrawPass candidate;
    HRESULT result = device->CreateVertexShader(vertex.bytes, vertex.size, nullptr, candidate.m_vertex.GetAddressOf());
    if (FAILED(result))
        return result;
    if (pixel.bytes && pixel.size)
    {
        result = device->CreatePixelShader(pixel.bytes, pixel.size, nullptr, candidate.m_pixel.GetAddressOf());
        if (FAILED(result))
            return result;
    }
    // Generic Source shaders can require flex deltas even for rigid geometry.
    // A null input stream supplies zeroes and must not inherit the previous mesh.
    std::array<D3D11_INPUT_ELEMENT_DESC, D3D11_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT> inputs{};
    if (layoutSize > inputs.size() - 2)
        return E_INVALIDARG;
    std::copy_n(layout, layoutSize, inputs.begin());
    inputs[layoutSize++] = {"POSITION", 1, DXGI_FORMAT_R32G32B32_FLOAT, 2, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    inputs[layoutSize++] = {"NORMAL", 1, DXGI_FORMAT_R32G32B32_FLOAT, 2, 12, D3D11_INPUT_PER_VERTEX_DATA, 0};
    result = device->CreateInputLayout(inputs.data(), layoutSize, vertex.bytes, vertex.size, candidate.m_layout.GetAddressOf());
    if (FAILED(result))
        return result;

    result = device->CreateBlendState(&material.blend, candidate.m_blend.GetAddressOf());
    if (FAILED(result))
        return result;
    result = device->CreateDepthStencilState(&material.depth, candidate.m_depth.GetAddressOf());
    if (FAILED(result))
        return result;
    result = device->CreateRasterizerState(&material.rasterizer, candidate.m_rasterizer.GetAddressOf());
    if (FAILED(result))
        return result;

    *this = std::move(candidate);
    return S_OK;
}

HRESULT DrawPass::DrawIndexed(ID3D11DeviceContext* context, const IndexedMesh& mesh, UINT stencilReference) const
{
    if (!m_vertex)
        return E_UNEXPECTED;
    if (!context || !mesh.vertices || !mesh.vertexStride || !mesh.indices ||
        (mesh.indexFormat != DXGI_FORMAT_R16_UINT && mesh.indexFormat != DXGI_FORMAT_R32_UINT) ||
        mesh.topology == D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)
        return E_INVALIDARG;
    if (!mesh.indexCount)
        return S_OK;

    context->IASetInputLayout(m_layout.Get());
    context->IASetVertexBuffers(0, 1, &mesh.vertices, &mesh.vertexStride, &mesh.vertexOffset);
    context->IASetVertexBuffers(1, 1, &mesh.color, &mesh.colorStride, &mesh.colorOffset);
    context->IASetVertexBuffers(2, 1, &mesh.flex, &mesh.flexStride, &mesh.flexOffset);
    context->IASetIndexBuffer(mesh.indices, mesh.indexFormat, 0);
    context->IASetPrimitiveTopology(mesh.topology);
    context->RSSetState(m_rasterizer.Get());
    context->OMSetBlendState(m_blend.Get(), nullptr, 0xffffffff);
    context->OMSetDepthStencilState(m_depth.Get(), stencilReference);
    context->VSSetShader(m_vertex.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    context->PSSetShader(m_pixel.Get(), nullptr, 0);
    context->DrawIndexed(mesh.indexCount, mesh.startIndex, mesh.baseVertex);
    return S_OK;
}
}
