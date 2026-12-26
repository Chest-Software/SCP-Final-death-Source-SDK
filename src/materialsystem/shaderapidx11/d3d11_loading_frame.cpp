// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_loading_frame.h"

#include <algorithm>
#include <cmath>
#include <d3dcompiler.h>
#include <utility>

namespace scp::dx11
{
namespace
{
constexpr ULONGLONG TickPerPacifierFrameMs = 120;

constexpr char Shader[] = R"hlsl(
struct LoadingVertex { float4 position : SV_Position; float2 uv : TEXCOORD0; };
LoadingVertex loading_vs(uint vertex : SV_VertexID)
{
    LoadingVertex v;
    v.uv = float2((vertex << 1) & 2, vertex & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}
Texture2D sourceTexture : register(t0);
SamplerState sourceSampler : register(s0);
float4 loading_ps(LoadingVertex v) : SV_Target
{
    return sourceTexture.SampleLevel(sourceSampler, v.uv, 0);
}
)hlsl";

ID3D11ShaderResourceView* View(const Textures& textures, ShaderAPITextureHandle_t handle)
{
    if (handle == INVALID_SHADERAPI_TEXTURE_HANDLE) return nullptr;
    auto* view = textures.ShaderView(handle, false);
    if (!view) return nullptr;
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    view->GetDesc(&desc);
    return desc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D ? view : nullptr;
}
}

bool LoadingFrame::Pipeline::Prepare(ID3D11Device* gpu)
{
    if (commands) return true;
    if (!gpu) return false;
    Pipeline next;
    Ptr<ID3DBlob> vs, ps;
    if (FAILED(D3DCompile(Shader, sizeof(Shader) - 1, "loading_frame", nullptr, nullptr,
                          "loading_vs", "vs_5_0", 0, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(Shader, sizeof(Shader) - 1, "loading_frame", nullptr, nullptr,
                          "loading_ps", "ps_5_0", 0, 0, &ps, nullptr)) ||
        FAILED(gpu->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &next.vertex)) ||
        FAILED(gpu->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &next.pixel)))
        return false;

    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampling.MaxAnisotropy = 1;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    D3D11_BLEND_DESC blendDesc{};
    auto& blend0 = blendDesc.RenderTarget[0];
    blend0.BlendEnable = TRUE;
    blend0.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend0.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend0.BlendOp = D3D11_BLEND_OP_ADD;
    blend0.SrcBlendAlpha = D3D11_BLEND_ONE;
    blend0.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend0.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend0.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    depthDesc.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                           D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS};
    depthDesc.BackFace = depthDesc.FrontFace;
    if (FAILED(gpu->CreateSamplerState(&sampling, &next.sampler)) ||
        FAILED(gpu->CreateRasterizerState(&rasterDesc, &next.raster)) ||
        FAILED(gpu->CreateBlendState(&blendDesc, &next.blend)) ||
        FAILED(gpu->CreateDepthStencilState(&depthDesc, &next.depth)) ||
        FAILED(gpu->CreateDeferredContext(0, &next.commands)))
        return false;
    *this = std::move(next);
    return true;
}

// Reuse the fullscreen triangle and linear clamp sampler for Source StretchRect.
// The flip buffer cannot be sampled directly. Crop first to avoid reading the HUD
// or stale pixels beyond the low-resolution viewport.
bool LoadingFrame::Stretch(Device& device, ID3D11Texture2D* source, const D3D11_BOX& box,
                           ID3D11RenderTargetView* target, const D3D11_VIEWPORT& viewport)
{
    std::scoped_lock lock(m_lock);
    auto* gpu = device.GetDevice();
    auto& p = m_pipeline;
    if (!target || !source || !p.Prepare(gpu)) return false;
    const UINT w = box.right - box.left, h = box.bottom - box.top;
    if (!p.cropView || p.width != w || p.height != h)
    {
        D3D11_TEXTURE2D_DESC t{};
        t.Width = w; t.Height = h;
        t.ArraySize = t.MipLevels = t.SampleDesc.Count = 1;
        t.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        Ptr<ID3D11Texture2D> texture;
        Ptr<ID3D11ShaderResourceView> view;
        if (FAILED(gpu->CreateTexture2D(&t,nullptr,&texture)) ||
            FAILED(gpu->CreateShaderResourceView(texture.Get(),nullptr,&view))) return false;
        p.crop = std::move(texture);
        p.cropView = std::move(view);
        p.width = w; p.height = h;
    }
    auto* c = p.commands.Get();
    c->CopySubresourceRegion(p.crop.Get(),0,0,0,0,source,0,&box);
    c->OMSetRenderTargets(1,&target,nullptr);
    c->OMSetDepthStencilState(p.depth.Get(),0);
    c->RSSetState(p.raster.Get());
    c->RSSetViewports(1,&viewport);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(p.vertex.Get(),nullptr,0);
    c->PSSetShader(p.pixel.Get(),nullptr,0);
    c->PSSetSamplers(0,1,p.sampler.GetAddressOf());
    c->PSSetShaderResources(0,1,p.cropView.GetAddressOf());
    if(device.stats.enabled) ++device.stats.draws;
    c->Draw(3,0);
    Ptr<ID3D11CommandList> list;
    if (FAILED(c->FinishCommandList(FALSE,&list))) return false;
    device.GetContext()->ExecuteCommandList(list.Get(),TRUE);
    return true;
}

void LoadingFrame::ClearContent()
{
    m_backdrop.Reset();
    for (auto& frame : m_pacifiers) frame.Reset();
    m_count = 0;
    m_x = m_y = m_size = 0.f;
}

void LoadingFrame::Configure(Device& device, MaterialNonInteractiveMode_t mode,
                             const ShaderNonInteractiveInfo_t* info)
{
    std::scoped_lock lock(m_lock);
    ClearContent();
    const auto* store = device.GetTextures();
    if (!store || !info ||
        (mode != MATERIAL_NON_INTERACTIVE_MODE_STARTUP && mode != MATERIAL_NON_INTERACTIVE_MODE_LEVEL_LOAD))
        return;

    m_backdrop = View(*store, info->m_hTempFullscreenTexture);
    if (!std::isfinite(info->m_flNormalizedX) || !std::isfinite(info->m_flNormalizedY) ||
        !std::isfinite(info->m_flNormalizedSize) || info->m_flNormalizedSize <= 0.f)
        return;

    m_x = std::clamp(info->m_flNormalizedX, 0.f, 1.f);
    m_y = std::clamp(info->m_flNormalizedY, 0.f, 1.f);
    m_size = std::min(info->m_flNormalizedSize, 1.f);
    const int count = std::clamp(info->m_nPacifierCount, 0, int(m_pacifiers.size()));
    for (int i = 0; i < count; ++i)
        if (auto* view = View(*store, info->m_pPacifierTextures[i]))
            m_pacifiers[m_count++] = view;
}

void LoadingFrame::Reset()
{
    std::scoped_lock lock(m_lock);
    ClearContent();
    m_pipeline = {};
}

bool LoadingFrame::Draw(Device& device, ULONGLONG milliseconds)
{
    std::scoped_lock lock(m_lock);
    auto* target = device.GetBackBufferView();
    if (!target || (!m_backdrop && !m_count) || !device.Width() || !device.Height() ||
        !m_pipeline.Prepare(device.GetDevice()))
        return false;

    auto* commands = m_pipeline.commands.Get();
    commands->OMSetRenderTargets(1, &target, nullptr);
    commands->OMSetDepthStencilState(m_pipeline.depth.Get(), 0);
    commands->RSSetState(m_pipeline.raster.Get());
    commands->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commands->VSSetShader(m_pipeline.vertex.Get(), nullptr, 0);
    commands->PSSetShader(m_pipeline.pixel.Get(), nullptr, 0);
    commands->PSSetSamplers(0, 1, m_pipeline.sampler.GetAddressOf());

    const auto draw = [&](ID3D11ShaderResourceView* view, const D3D11_VIEWPORT& area, ID3D11BlendState* blend)
    {
        commands->OMSetBlendState(blend, nullptr, UINT_MAX);
        commands->RSSetViewports(1, &area);
        commands->PSSetShaderResources(0, 1, &view);
        if(device.stats.enabled) ++device.stats.draws;
        commands->Draw(3, 0);
    };
    const float w = float(device.Width()), h = float(device.Height());
    if (m_backdrop)
        draw(m_backdrop.Get(), {0.f, 0.f, w, h, 0.f, 1.f}, nullptr);
    else
    {
        constexpr float background[4] = {0.f, 0.f, 0.f, 1.f};
        commands->ClearRenderTargetView(target, background);
    }
    if (m_count)
    {
        const float x = w * m_x, y = h * m_y;
        const float size = std::min({std::min(w, h) * m_size, w-x, h-y});
        if (size >= 1.f)
        {
            const auto idx = (milliseconds / TickPerPacifierFrameMs) % m_count;
            draw(m_pacifiers[idx].Get(), {x, y, size, size, 0.f, 1.f}, m_pipeline.blend.Get());
        }
    }

    Ptr<ID3D11CommandList> list;
    if (FAILED(commands->FinishCommandList(FALSE, &list))) return false;
    // The following normal render keeps its previous viewport, shaders,
    // target and depth state. Device also invalidates cached bindings.
    device.GetContext()->ExecuteCommandList(list.Get(), TRUE);
    return true;
}
}
