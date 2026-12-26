// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <unordered_map>
#include <string>
#include <memory>
#include <array>

#include "shaderapi/ishaderapi.h"
#include "materialsystem/idebugtextureinfo.h"

namespace scp::dx11
{
using ProbeBox = std::array<float, 12>;
struct TextureSampling
{
    ShaderTexFilterMode_t min = SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
    ShaderTexFilterMode_t mag = SHADER_TEXFILTERMODE_LINEAR;
    ShaderTexWrapMode_t u = SHADER_TEXWRAPMODE_REPEAT;
    ShaderTexWrapMode_t v = SHADER_TEXWRAPMODE_REPEAT;
    ShaderTexWrapMode_t w = SHADER_TEXWRAPMODE_REPEAT;
    UINT anisotropy = 1;
    float minLod = 0.0f;
    float lodBias = 0.0f;
};

class Textures final
{
public:
    explicit Textures(ID3D11Device* device) : m_device(device) {}

    HRESULT Create(int width, int height, int levels, ImageFormat format, int flags,
        ShaderAPITextureHandle_t& handle);
    HRESULT CreateDepth(int width, int height, bool shaderReadable, ShaderAPITextureHandle_t& handle);
    bool Destroy(ShaderAPITextureHandle_t handle);

    HRESULT PrepareProbeMips(ShaderAPITextureHandle_t handle, UINT levels);
    HRESULT Upload(ID3D11DeviceContext* context, ShaderAPITextureHandle_t handle,
        UINT mip, UINT face, UINT x, UINT y, UINT width, UINT height,
        ImageFormat format, const void* pixels, size_t bytes, UINT rowPitch);
    HRESULT SetSampling(ShaderAPITextureHandle_t handle, const TextureSampling& settings);
    HRESULT ResolvePixelTexture(ShaderAPITextureHandle_t handle, bool srgb, bool comparison,
        ID3D11ShaderResourceView*& view, ID3D11SamplerState*& state) const;
    HRESULT BindPixelTexture(ID3D11DeviceContext* context, Sampler_t sampler,
        ShaderAPITextureHandle_t handle, bool srgb, bool comparison = false) const;

    ID3D11ShaderResourceView* ShaderView(ShaderAPITextureHandle_t handle, bool srgb) const;
    ID3D11RenderTargetView* ColorTarget(ShaderAPITextureHandle_t handle, bool srgb) const;
    ID3D11DepthStencilView* DepthTarget(ShaderAPITextureHandle_t handle) const;
    ID3D11Texture2D* Resource(ShaderAPITextureHandle_t handle) const;
    ImageFormat SourceFormat(ShaderAPITextureHandle_t handle) const;
    const ProbeBox* Probe(ShaderAPITextureHandle_t handle) const
    {
        const auto* t = Find(handle);
        return t ? t->probe.get() : nullptr;
    }
    void SetProbe(ShaderAPITextureHandle_t handle, const ProbeBox& box)
    {
        auto it = m_textures.find(handle);
        if (it != m_textures.end()) it->second.probe = std::make_unique<ProbeBox>(box);
    }
    void SetName(ShaderAPITextureHandle_t handle, const char* name);
    void FinishFrame();
    int MemoryUsed(IDebugTextureInfo::TextureMemoryType type) const;
    bool debugRendering = false;
    unsigned frame = 0;
    template<class Visitor>
    void VisitTextures(Visitor visit) const
    {
        for (const auto& entry : m_textures)
        {
            const auto& t = entry.second;
            visit(t.name.c_str(), t.description.Width, t.description.Height, t.sourceFormat, t.lastBinds);
        }
    }
    UINT TargetCount() const {
        return m_targetCount;
    }
    static bool UploadLayout(ImageFormat format, UINT width, UINT height, UINT& rowBytes, UINT& rows);

private:
    struct Texture
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> resource;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> linear;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srgb;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> colorTarget;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> srgbTarget;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthTarget;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> comparisonSampler;
        D3D11_TEXTURE2D_DESC description{};
        DXGI_FORMAT uploadFormat = DXGI_FORMAT_UNKNOWN;
        ImageFormat sourceFormat = IMAGE_FORMAT_UNKNOWN;
        UINT blockSize = 0;
        UINT blockBytes = 0;
        std::string name;
        std::unique_ptr<ProbeBox> probe;
        mutable unsigned binds = 0;
        unsigned lastBinds = 0;
    };

    HRESULT Insert(Texture&& texture, ShaderAPITextureHandle_t& handle);
    HRESULT SetSampling(Texture& texture, const TextureSampling& settings) const;
    const Texture* Find(ShaderAPITextureHandle_t handle) const;

    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    std::unordered_map<ShaderAPITextureHandle_t, Texture> m_textures;
    UINT m_targetCount=0;
    ShaderAPITextureHandle_t m_nextId = 1;
};
}
