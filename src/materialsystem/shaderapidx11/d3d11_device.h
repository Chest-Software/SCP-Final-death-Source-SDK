// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <optional>

#include "d3d11_shader_constants.h"
#include "d3d11_textures.h"

namespace scp::dx11
{
class DrawQueue;
void FlushPendingDraws();
class Device final
{
public:
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Stable for the lifetime of the device. Queued draws are flushed
    // before each per-view upload, including overlay render views.
    Microsoft::WRL::ComPtr<ID3D11Buffer> lightGrid;
    // ---> Chest-Software
    Device() = default;
    ~Device() { if (m_swapChain) m_swapChain->SetFullscreenState(FALSE, nullptr); }
    HRESULT SetFullscreen(bool enabled, UINT width, UINT height);
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = default;
    Device& operator=(Device&&) = default;

    HRESULT Create(HWND window, IDXGIAdapter* adapter = nullptr, UINT width = 0, UINT height = 0, UINT buffers = 2);
    HRESULT Resize(UINT width, UINT height, bool force = false);
    bool CanInterpolate() const {
        return m_window && !IsIconic(GetAncestor(m_window,GA_ROOT)) &&
            m_swapChain && m_device;
    }
    bool NeedsRestore() const { return m_restorePending; }
    void RequestRestore() { m_restorePending = true; }
    bool LostFullscreen() const;
    HRESULT RestorePresentation(bool fullscreen);
    HRESULT BeginFrame(const float clearColor[4]);
    HRESULT Present(bool vsync);
    void Pace(bool on);
    void ReportHDR() const;
    UINT SceneTargets() const {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        return (m_color?1u:0u)+(m_msColor?1u:0u)+(m_hdr.target?1u:0u)+(m_gloss.target?1u:0u)+(m_textures?m_textures->TargetCount():0);
        // ---> Chest-Software
    }
    void Memory(float &used,float &budget) const;
    struct FrameCounts {
        bool enabled=false,vsync=false;
        UINT draws=0,switches=0;
        ShaderAPITextureHandle_t slots[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT]{};
        ShaderAPITextureHandle_t color=INVALID_SHADERAPI_TEXTURE_HANDLE,depth=INVALID_SHADERAPI_TEXTURE_HANDLE;
        double present=0;
    } stats;
    bool DisplayCount(UINT &value) const {
        DXGI_FRAME_STATISTICS stats{};
        if(!m_swapChain || m_swapChain->GetFrameStatistics(&stats)!=S_OK) return false;
        value=stats.PresentCount;
        return true;
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ID3D11ShaderResourceView* GlossSource();
    // ---> Chest-Software
    bool HasMSAA() const { return m_msTexture != nullptr; }
    bool SupportsSamples(int count) const;
    void BeginScene(int count);
    void ResolveScene(bool finish = false) const;
    HRESULT SetRenderTarget(ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth, bool srgb);
    HRESULT GetColorResource(ShaderAPITextureHandle_t handle, ID3D11Texture2D** resource, bool deferResolve = false) const;

    ID3D11Device* GetDevice() const { return m_device.Get(); }
    ID3D11RenderTargetView* GetBackBufferView() const { return m_msActive ? m_msColor.Get() : m_color.Get(); }
    ID3D11DeviceContext* GetContext() const { FlushPendingDraws(); InvalidateBindings(); return m_context.Get(); }
    UINT Width() const { return m_width; }
    UINT Height() const { return m_height; }
    ID3D11ShaderResourceView* GetSceneDepth() const;
    ID3D11DepthStencilView* ReadOnlyDepth();
    ID3D11ShaderResourceView* BloomSource();
    UINT SceneSamples() const { return m_msActive?m_requestedSamples:1; }
    bool SceneMS() const { return m_msActive; }
    ID3D11RenderTargetView* SceneSRGB() const { return m_msActive ? m_msSrgb.Get() : m_colorSrgb.Get(); }
    Textures* GetTextures() { return m_textures ? &*m_textures : nullptr; }
    const Textures* GetTextures() const { return m_textures ? &*m_textures : nullptr; }
    ShaderConstants& GetShaderConstants(bool pixel) { return pixel ? m_pixelConstants : m_vertexConstants; }

private:
    friend class DrawQueue;
    // Texture uploads may run on a different Source thread from rendering.
    void InvalidateBindings() const { InterlockedIncrement64(&m_bindingEpoch); }
    UINT64 BindingEpoch() const { return static_cast<UINT64>(ReadAcquire64(&m_bindingEpoch)); }
    alignas(8) mutable volatile LONG64 m_bindingEpoch = 0;
    HRESULT CreateTargets();

    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_swapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_color;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_colorSrgb;
    std::optional<Textures> m_textures;
    ShaderAPITextureHandle_t m_sceneDepth = INVALID_SHADERAPI_TEXTURE_HANDLE;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_readOnly[2];
    ShaderConstants m_vertexConstants;
    ShaderConstants m_pixelConstants;
    // The flip chain stays single-sampled. Only the main scene uses MSAA.
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_msTexture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_msColor, m_msSrgb;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_msDepth;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_msRead;
    struct Radiance {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> scene,resolved;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        UINT samples=0;
        bool resolvedFinal=false;
    } m_hdr;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    Radiance m_gloss;
    bool m_requestGloss=false;
    // ---> Chest-Software
    bool m_bloomRequested=false;
    void BeginRadiance();
    int m_requestedSamples = 1;
    mutable bool m_msActive = false;
    mutable bool m_sceneFinished = false;
    HWND m_window = nullptr;
    UINT m_oldLatency=0;
    bool m_restorePending = false;
    UINT m_width = 0;
    UINT m_height = 0;
};
}
