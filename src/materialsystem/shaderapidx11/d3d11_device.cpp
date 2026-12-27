// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_device.h"
#include "d3d11_failure_log.h"

#include "materialsystem/ishadersystem_declarations.h"

#include <utility>
#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <chrono>

namespace scp::dx11
{
using Microsoft::WRL::ComPtr;

HRESULT Device::Create(HWND window, IDXGIAdapter* selectedAdapter, UINT width, UINT height, UINT buffers)
{
    RECT client{};
    if (!GetClientRect(window, &client) || client.right <= client.left || client.bottom <= client.top)
        return E_INVALIDARG;
    if ((width == 0) != (height == 0) || buffers < 2 || buffers > 3)
        return E_INVALIDARG;
    if (m_swapChain)
        return DXGI_ERROR_INVALID_CALL;

    Device candidate;
    candidate.m_window = window;
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    const auto driverType = selectedAdapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    HRESULT result = D3D11CreateDevice(selectedAdapter, driverType, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
        candidate.m_device.GetAddressOf(), nullptr, candidate.m_context.GetAddressOf());
    if (FAILED(result))
        return result;

    // With queued Source rendering, the loading thread can upload geometry
    // while the render thread submits draws. Protect the immediate context
    // without holding the Source shader mutex across job boundaries.
    ComPtr<ID3D11Multithread> threading;
    if (SUCCEEDED(candidate.m_context.As(&threading)))
        threading->SetMultithreadProtected(TRUE);

    ComPtr<IDXGIDevice> dxgiDevice;
    result = candidate.m_device.As(&dxgiDevice);
    if (FAILED(result))
        return result;

    ComPtr<IDXGIAdapter> adapter;
    result = dxgiDevice->GetAdapter(adapter.GetAddressOf());
    if (FAILED(result))
        return result;

    ComPtr<IDXGIFactory2> factory;
    result = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result))
        return result;

    DXGI_SWAP_CHAIN_DESC1 swapChain{};
    swapChain.Width = width ? width : static_cast<UINT>(client.right - client.left);
    swapChain.Height = height ? height : static_cast<UINT>(client.bottom - client.top);
    swapChain.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChain.SampleDesc.Count = 1;
    swapChain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChain.BufferCount = buffers;
    swapChain.Scaling = DXGI_SCALING_STRETCH;
    swapChain.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    result = factory->CreateSwapChainForHwnd(candidate.m_device.Get(), window, &swapChain,
        nullptr, nullptr, candidate.m_swapChain.GetAddressOf());
    if (FAILED(result))
        return result;

    result = factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    if (FAILED(result))
        return result;

    candidate.m_textures.emplace(candidate.m_device.Get());
    constexpr float mathConstants[] = {0.0f, 1.0f, 2.0f, 0.5f};
    candidate.m_vertexConstants.SetFloat(VERTEX_SHADER_MATH_CONSTANTS0, mathConstants, 1);
    result = candidate.CreateTargets();
    if (SUCCEEDED(result))
        *this = std::move(candidate);
    return result;
}

HRESULT Device::CreateTargets()
{
    ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT result = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(result))
        return result;

    ComPtr<ID3D11RenderTargetView> color;
    result = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, color.GetAddressOf());
    if (FAILED(result))
        return result;

    D3D11_RENDER_TARGET_VIEW_DESC srgbDesc{};
    srgbDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    srgbDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11RenderTargetView> srgb;
    result = m_device->CreateRenderTargetView(backBuffer.Get(), &srgbDesc, srgb.GetAddressOf());
    if (FAILED(result))
        return result;

    D3D11_TEXTURE2D_DESC dimensions{};
    backBuffer->GetDesc(&dimensions);
    ShaderAPITextureHandle_t sceneDepth;
    result = m_textures->CreateDepth(dimensions.Width, dimensions.Height, true, sceneDepth);
    if (FAILED(result))
        return result;

    m_textures->Destroy(m_sceneDepth);
    m_sceneDepth = sceneDepth;
    m_color = std::move(color);
    m_colorSrgb = std::move(srgb);
    m_msActive = false;
    m_sceneFinished = false;
    m_readOnly[0].Reset(); m_readOnly[1].Reset();
    m_requestedSamples = 1;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_hdr={}; m_gloss={};
    // ---> Chest-Software
    m_msColor.Reset();
    m_msSrgb.Reset();
    m_msDepth.Reset(); m_msRead.Reset();
    m_msTexture.Reset();
    m_width = dimensions.Width;
    m_height = dimensions.Height;
    return S_OK;
}

HRESULT Device::SetFullscreen(bool enabled, UINT width, UINT height)
{
    FlushPendingDraws();
    InvalidateBindings();
    BOOL active = FALSE;
    auto hr = m_swapChain->GetFullscreenState(&active, nullptr);
    if (FAILED(hr)) return hr;
    if (enabled)
    {
        DXGI_MODE_DESC mode{};
        mode.Width = width;
        mode.Height = height;
        mode.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        mode.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
        hr = m_swapChain->ResizeTarget(&mode);
        if (FAILED(hr)) return hr;
    }
    if ((active != FALSE) == enabled) return S_OK;
    hr = m_swapChain->SetFullscreenState(enabled, nullptr);
    if (FAILED(hr)) return hr;
    m_context->ClearState();
    m_color.Reset();
    m_colorSrgb.Reset();
    return Resize(width, height);
}

bool Device::LostFullscreen() const
{
    BOOL active = FALSE;
    return m_swapChain && m_swapChain->GetFullscreenState(&active, nullptr) == S_OK && !active;
}

HRESULT Device::RestorePresentation(bool fullscreen)
{
    if (!m_swapChain || !m_device) return E_UNEXPECTED;
    const HRESULT removed = m_device->GetDeviceRemovedReason();
    if (FAILED(removed)) return removed;

    // DXGI can leave exclusive mode on focus loss without Source calling SetMode.
    // Re-enter only for the foreground window, never while minimizing.
    if (fullscreen && LostFullscreen())
    {
        const HRESULT mode = m_swapChain->SetFullscreenState(TRUE, nullptr);
        // If exclusive access is temporarily unavailable, refresh the windowed
        // buffers now. The fullscreen check will retry after the switch settles.
        if (mode != S_OK && mode != DXGI_ERROR_NOT_CURRENTLY_AVAILABLE) return mode;
    }
    // A flip-chain transition requires ResizeBuffers even at identical dimensions.
    const HRESULT result = Resize(m_width, m_height, true);
    if (result == S_OK) m_restorePending = false;
    return result;
}

HRESULT Device::Resize(UINT width, UINT height, bool force)
{
    FlushPendingDraws();
    InvalidateBindings();
    if (!m_swapChain)
        return E_UNEXPECTED;
    if (!width || !height)
        return E_INVALIDARG;
    if (!force && m_color && width == m_width && height == m_height)
        return S_OK;

    // Release the swap-chain buffer from every pipeline binding before resizing.
    m_context->ClearState();
    m_color.Reset();
    m_colorSrgb.Reset();
    // Retire deferred releases after all command lists and RTVs have been dropped.
    m_context->Flush();
    const HRESULT resize = m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    const HRESULT targets = CreateTargets();
    if (resize != S_OK) return resize;
    return targets;
}

bool Device::SupportsSamples(int count) const
{
    if (count == 0 || count == 1) return true;
    if (!m_device || (count != 2 && count != 4 && count != 8)) return false;
    for (auto format : { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                         DXGI_FORMAT_D24_UNORM_S8_UINT })
    {
        UINT levels = 0;
        if (FAILED(m_device->CheckMultisampleQualityLevels(format, count, &levels)) || !levels)
            return false;
    }
    UINT flags = 0;
    return SUCCEEDED(m_device->CheckFormatSupport(DXGI_FORMAT_R8G8B8A8_UNORM, &flags))
        && (flags & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE);
}

void Device::BeginScene(int count)
{
    FlushPendingDraws();
    InvalidateBindings();
    if (count != m_requestedSamples)
    {
        m_readOnly[1].Reset();
        m_requestedSamples = count;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_hdr={}; m_gloss={};
        // ---> Chest-Software
        m_msActive = false;
        m_msTexture.Reset();
        m_msColor.Reset();
        m_msSrgb.Reset();
        m_msDepth.Reset(); m_msRead.Reset();
        if (count <= 1 || !SupportsSamples(count)) return BeginRadiance();
        D3D11_TEXTURE2D_DESC t{};
        t.Width = m_width;
        t.Height = m_height;
        t.ArraySize = t.MipLevels = 1;
        t.SampleDesc.Count = count;
        t.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        t.BindFlags = D3D11_BIND_RENDER_TARGET;
        D3D11_RENDER_TARGET_VIEW_DESC v{};
        v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
        v.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        ComPtr<ID3D11Texture2D> color, depth;
        ComPtr<ID3D11RenderTargetView> linear, srgb;
        ComPtr<ID3D11DepthStencilView> dsv;
        HRESULT hr = m_device->CreateTexture2D(&t, nullptr, &color);
        if (SUCCEEDED(hr)) hr = m_device->CreateRenderTargetView(color.Get(), &v, &linear);
        v.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        if (SUCCEEDED(hr)) hr = m_device->CreateRenderTargetView(color.Get(), &v, &srgb);
        t.Format = DXGI_FORMAT_R24G8_TYPELESS;
        t.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        if (SUCCEEDED(hr)) hr = m_device->CreateTexture2D(&t, nullptr, &depth);
        D3D11_DEPTH_STENCIL_VIEW_DESC ds{};
        ds.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        ds.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        if (SUCCEEDED(hr)) hr = m_device->CreateDepthStencilView(depth.Get(), &ds, &dsv);
        D3D11_SHADER_RESOURCE_VIEW_DESC read{};
        read.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        read.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        if (SUCCEEDED(hr)) hr = m_device->CreateShaderResourceView(depth.Get(), &read, &m_msRead);
        if (FAILED(hr))
        {
            OutputDebugStringA("Source DX11: MSAA allocation failed, using 1x.\n");
            return BeginRadiance();
        }
        m_msTexture = std::move(color);
        m_msColor = std::move(linear);
        m_msSrgb = std::move(srgb);
        m_msDepth = std::move(dsv);
    }
    m_msActive = !m_sceneFinished && m_msTexture != nullptr;
    BeginRadiance();
}

void Device::BeginRadiance()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const bool wantGloss=m_requestGloss;
    m_requestGloss=false;
    if(!wantGloss) m_gloss={};
    if(!m_bloomRequested) { m_hdr={}; m_gloss={}; return; }
    // ---> Chest-Software
    m_bloomRequested=false;
    UINT samples=m_msActive?m_requestedSamples:1;
    if(m_hdr.samples!=samples) {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_hdr={}; m_gloss={};
        // ---> Chest-Software
        if(samples>1) {
            UINT levels=0, support=0;
            constexpr auto fmt=DXGI_FORMAT_R11G11B10_FLOAT;
            if(FAILED(m_device->CheckMultisampleQualityLevels(fmt,samples,&levels)) || !levels ||
               FAILED(m_device->CheckFormatSupport(fmt,&support)) ||
               !(support&D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE)) {
                // Keep the SDR path and avoid retrying unsupported MSAA every frame.
                m_hdr.samples=samples;
                return;
            }
        }
        Radiance r;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=m_width; t.Height=m_height; t.MipLevels=t.ArraySize=1;
        t.Format=DXGI_FORMAT_R11G11B10_FLOAT;
        t.SampleDesc.Count=samples;
        t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(m_device->CreateTexture2D(&t,nullptr,&r.scene)) ||
           FAILED(m_device->CreateRenderTargetView(r.scene.Get(),nullptr,&r.target))) return;
        if(samples>1) {
            t.SampleDesc.Count=1;
            if(FAILED(m_device->CreateTexture2D(&t,nullptr,&r.resolved))) return;
        }
        if(FAILED(m_device->CreateShaderResourceView(samples>1?r.resolved.Get():r.scene.Get(),nullptr,&r.view))) return;
        r.samples=samples;
        m_hdr=std::move(r);
    }
    if(!m_hdr.target) return;
    m_hdr.resolvedFinal=false;
    const float black[4]{};
    m_context->ClearRenderTargetView(m_hdr.target.Get(),black);
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // One byte per sample. Keep the normal HDR path if this optional
    // surface cannot be allocated or resolved at the requested AA level.
    if(wantGloss && m_gloss.samples!=samples) {
        m_gloss={};
        m_gloss.samples=samples;
    // ---> Chest-Software
        D3D11_TEXTURE2D_DESC t{};
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_hdr.scene->GetDesc(&t);
        t.Format=DXGI_FORMAT_R8_UNORM;
        // ---> Chest-Software
        UINT levels=0, support=0;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(samples>1 && (FAILED(m_device->CheckMultisampleQualityLevels(t.Format,samples,&levels)) ||
           !levels || FAILED(m_device->CheckFormatSupport(t.Format,&support)) ||
           !(support&D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE))) return;
        Radiance g;
        g.samples=samples;
        if(FAILED(m_device->CreateTexture2D(&t,nullptr,&g.scene)) ||
           FAILED(m_device->CreateRenderTargetView(g.scene.Get(),nullptr,&g.target))) return;
        // ---> Chest-Software
        if(samples>1) {
            t.SampleDesc.Count=1;
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(FAILED(m_device->CreateTexture2D(&t,nullptr,&g.resolved))) return;
        }
        if(FAILED(m_device->CreateShaderResourceView(samples>1?g.resolved.Get():g.scene.Get(),nullptr,&g.view))) return;
        m_gloss=std::move(g);
    }
    if(m_gloss.target) {
        m_gloss.resolvedFinal=false;
        m_context->ClearRenderTargetView(m_gloss.target.Get(),black);
    }
}

ID3D11ShaderResourceView* Device::GlossSource()
{
    m_requestGloss=true;
    if(m_gloss.resolved && !m_gloss.resolvedFinal) {
        m_context->ResolveSubresource(m_gloss.resolved.Get(),0,m_gloss.scene.Get(),0,DXGI_FORMAT_R8_UNORM);
        m_gloss.resolvedFinal=!m_msActive;
    }
    return m_gloss.view.Get();
            // ---> Chest-Software
}

ID3D11ShaderResourceView* Device::BloomSource()
{
    m_bloomRequested=true;
    if(m_hdr.resolved && !m_hdr.resolvedFinal) {
        m_context->ResolveSubresource(m_hdr.resolved.Get(),0,m_hdr.scene.Get(),0,DXGI_FORMAT_R11G11B10_FLOAT);
        // No more MSAA writes after ResolveScene(true) until BeginRadiance.
        m_hdr.resolvedFinal=!m_msActive;
    }
    return m_hdr.view.Get();
}

void Device::ResolveScene(bool finish) const
{
    if (!m_msActive) return;
    FlushPendingDraws();
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return;
    m_context->ResolveSubresource(back.Get(), 0, m_msTexture.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    if (finish)
    {
        m_msActive = false;
        InvalidateBindings();
        m_sceneFinished = true;
        ComPtr<ID3D11RenderTargetView> bound;
        m_context->OMGetRenderTargets(1, &bound, nullptr);
        if (bound.Get() == m_msColor.Get() || bound.Get() == m_msSrgb.Get())
        {
            auto* view = bound.Get() == m_msColor.Get() ? m_color.Get() : m_colorSrgb.Get();
            m_context->OMSetRenderTargets(1, &view, nullptr);
        }
    }
}

HRESULT Device::BeginFrame(const float clearColor[4])
{
    if (!clearColor)
        return E_POINTER;
    const auto result = SetRenderTarget(SHADER_RENDERTARGET_BACKBUFFER, SHADER_RENDERTARGET_DEPTHBUFFER, false);
    if (FAILED(result))
        return result;

    const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(m_width),
        static_cast<float>(m_height), 0.0f, 1.0f};
    m_context->RSSetViewports(1, &viewport);
    m_context->ClearRenderTargetView(m_color.Get(), clearColor);
    m_context->ClearDepthStencilView(m_textures->DepthTarget(m_sceneDepth), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    return S_OK;
}

HRESULT Device::SetRenderTarget(ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth, bool srgb)
{
    FlushPendingDraws();
    InvalidateBindings();
    if (!m_context || !m_textures)
        return E_UNEXPECTED;
    auto* colorView = color == SHADER_RENDERTARGET_BACKBUFFER ?
        (srgb ? m_colorSrgb.Get() : m_color.Get()) : m_textures->ColorTarget(color, srgb);
    auto* depthView = m_textures->DepthTarget(depth == SHADER_RENDERTARGET_DEPTHBUFFER ? m_sceneDepth : depth);
    if (m_msActive && color == SHADER_RENDERTARGET_BACKBUFFER)
    {
        if (depth == SHADER_RENDERTARGET_DEPTHBUFFER || depth == SHADER_RENDERTARGET_NONE)
        {
            colorView = srgb ? m_msSrgb.Get() : m_msColor.Get();
            if (depthView) depthView = m_msDepth.Get();
        }
        else ResolveScene(true);
    }
    if ((!colorView && color != SHADER_RENDERTARGET_NONE) ||
        (!depthView && depth != SHADER_RENDERTARGET_NONE))
        return E_INVALIDARG;

    if(srgb && color==SHADER_RENDERTARGET_BACKBUFFER && depth==SHADER_RENDERTARGET_DEPTHBUFFER &&
       m_hdr.target && (m_hdr.samples>1)==m_msActive) {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        ID3D11RenderTargetView *targets[]={colorView,m_hdr.target.Get(),m_gloss.target.Get()};
        m_context->OMSetRenderTargets(m_gloss.target?3:2,targets,depthView);
        // ---> Chest-Software
    } else m_context->OMSetRenderTargets(colorView ? 1 : 0, colorView ? &colorView : nullptr, depthView);
    return S_OK;
}

HRESULT Device::GetColorResource(ShaderAPITextureHandle_t handle, ID3D11Texture2D** resource, bool deferResolve) const
{
    if (!resource)
        return E_POINTER;
    *resource = nullptr;
    if (!m_swapChain || !m_textures)
        return E_UNEXPECTED;
    if (handle == SHADER_RENDERTARGET_BACKBUFFER)
    {
        if (!deferResolve) ResolveScene();
        return m_swapChain->GetBuffer(0, IID_PPV_ARGS(resource));
    }
    auto* texture = m_textures->Resource(handle);
    if (!texture)
        return E_INVALIDARG;
    texture->AddRef();
    *resource = texture;
    return S_OK;
}
ID3D11DepthStencilView* Device::ReadOnlyDepth()
{
    auto& view = m_readOnly[m_msActive ? 1 : 0];
    if (!view && GetSceneDepth())
    {
        auto* src = m_msActive ? m_msDepth.Get() : m_textures->DepthTarget(m_sceneDepth);
        if (!src) return nullptr;
        D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
        src->GetDesc(&desc);
        desc.Flags |= D3D11_DSV_READ_ONLY_DEPTH;
        ComPtr<ID3D11Resource> texture;
        src->GetResource(&texture);
        if (FAILED(m_device->CreateDepthStencilView(texture.Get(), &desc, &view))) return nullptr;
    }
    return view.Get();
}

ID3D11ShaderResourceView* Device::GetSceneDepth() const
{
    if (m_msActive) return m_msRead.Get();
    return m_textures ? m_textures->ShaderView(m_sceneDepth, false) : nullptr;
}

void Device::Pace(bool on)
{
    if(!m_device || on==(m_oldLatency!=0)) return;
    ComPtr<IDXGIDevice1> dxgi;
    if(FAILED(m_device.As(&dxgi))) return;
    UINT current=0;
    if(on && FAILED(dxgi->GetMaximumFrameLatency(&current))) return;
    if(SUCCEEDED(dxgi->SetMaximumFrameLatency(on?1:m_oldLatency)))
        m_oldLatency=on?current:0;
}

void Device::Memory(float &used,float &budget) const {
    used=budget=-1;
    ComPtr<IDXGIDevice> gpu;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter3> adapter3;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if(m_device && SUCCEEDED(m_device.As(&gpu)) && SUCCEEDED(gpu->GetAdapter(&adapter)) &&
       SUCCEEDED(adapter.As(&adapter3)) &&
       SUCCEEDED(adapter3->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info))) {
        used=float(info.CurrentUsage/1048576.0);
        budget=float(info.Budget/1048576.0);
    }
}
void Device::ReportHDR() const
{
    ComPtr<IDXGIOutput> out;
    ComPtr<IDXGIOutput6> monitor;
    DXGI_OUTPUT_DESC1 desc{};
    if(!m_swapChain || FAILED(m_swapChain->GetContainingOutput(&out)) ||
       FAILED(out.As(&monitor)) || FAILED(monitor->GetDesc1(&desc))) {
        Msg("DX11: output HDR state unavailable\n");
        return;
    }
    Msg("DX11: desktop PQ2020=%d bpc=%u peak=%.1f full=%.1f min=%.4f nits, swap chain SDR\n",
        desc.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020,desc.BitsPerColor,
        desc.MaxLuminance,desc.MaxFullFrameLuminance,desc.MinLuminance);
}

HRESULT Device::Present(bool vsync)
{
    FlushPendingDraws();
    InvalidateBindings();
    if (!m_color || !m_swapChain || !m_context)
        return E_UNEXPECTED;

    if (m_window && IsIconic(m_window))
    {
        m_sceneFinished = false;
        RequestRestore();
        return DXGI_STATUS_OCCLUDED;
    }
    ResolveScene();
    // FLIP_DISCARD unbinds the back buffer on successful presentation.
    // Loading/UI paths can draw again without a new Source BeginFrame.
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
    m_context->OMGetRenderTargets(1, color.GetAddressOf(), depth.GetAddressOf());
    m_sceneFinished = false;
    using Clock=std::chrono::steady_clock;
    const auto start=stats.enabled?Clock::now():Clock::time_point{};
    const HRESULT hr = m_swapChain->Present(vsync ? 1 : 0, 0);
    if(stats.enabled) {
        stats.present=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        stats.vsync=vsync;
    }
    if (hr == DXGI_STATUS_MODE_CHANGED || hr == DXGI_STATUS_MODE_CHANGE_IN_PROGRESS ||
        hr == DXGI_ERROR_INVALID_CALL || hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE ||
        hr == DXGI_STATUS_OCCLUDED)
        RequestRestore();
    if (FAILED(hr)) ReportRendererFailure("IDXGISwapChain::Present", hr);
    if (hr == S_OK && color && (color.Get() == m_color.Get() || color.Get() == m_colorSrgb.Get()))
        m_context->OMSetRenderTargets(1, color.GetAddressOf(), depth.Get());
    return hr;
}
}
