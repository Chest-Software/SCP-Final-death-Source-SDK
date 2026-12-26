// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_textures.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>
#include <vector>

namespace scp::dx11
{
namespace
{
struct Format
{
    DXGI_FORMAT resource;
    DXGI_FORMAT linear;
    DXGI_FORMAT srgb;
    UINT blockSize;
    UINT blockBytes;
};

Format GetFormat(ImageFormat image)
{
    using F = DXGI_FORMAT;
    switch (image)
    {
    case IMAGE_FORMAT_RGB888:
    case IMAGE_FORMAT_RGBA8888:
        return {F::DXGI_FORMAT_R8G8B8A8_TYPELESS, F::DXGI_FORMAT_R8G8B8A8_UNORM, F::DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1, 4};
    case IMAGE_FORMAT_BGRA8888:
        return {F::DXGI_FORMAT_B8G8R8A8_TYPELESS, F::DXGI_FORMAT_B8G8R8A8_UNORM, F::DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 1, 4};
    case IMAGE_FORMAT_BGR888:
    case IMAGE_FORMAT_BGRX8888:
        return {F::DXGI_FORMAT_B8G8R8X8_TYPELESS, F::DXGI_FORMAT_B8G8R8X8_UNORM, F::DXGI_FORMAT_B8G8R8X8_UNORM_SRGB, 1, 4};
    case IMAGE_FORMAT_DXT1:
    case IMAGE_FORMAT_DXT1_ONEBITALPHA:
    case IMAGE_FORMAT_DXT1_RUNTIME:
        return {F::DXGI_FORMAT_BC1_TYPELESS, F::DXGI_FORMAT_BC1_UNORM, F::DXGI_FORMAT_BC1_UNORM_SRGB, 4, 8};
    case IMAGE_FORMAT_DXT3:
        return {F::DXGI_FORMAT_BC2_TYPELESS, F::DXGI_FORMAT_BC2_UNORM, F::DXGI_FORMAT_BC2_UNORM_SRGB, 4, 16};
    case IMAGE_FORMAT_DXT5:
    case IMAGE_FORMAT_DXT5_RUNTIME:
        return {F::DXGI_FORMAT_BC3_TYPELESS, F::DXGI_FORMAT_BC3_UNORM, F::DXGI_FORMAT_BC3_UNORM_SRGB, 4, 16};
    case IMAGE_FORMAT_ATI1N:
        return {F::DXGI_FORMAT_BC4_UNORM, F::DXGI_FORMAT_BC4_UNORM, F::DXGI_FORMAT_UNKNOWN, 4, 8};
    case IMAGE_FORMAT_ATI2N:
        return {F::DXGI_FORMAT_BC5_UNORM, F::DXGI_FORMAT_BC5_UNORM, F::DXGI_FORMAT_UNKNOWN, 4, 16};
    case IMAGE_FORMAT_A8:
        return {F::DXGI_FORMAT_A8_UNORM, F::DXGI_FORMAT_A8_UNORM, F::DXGI_FORMAT_UNKNOWN, 1, 1};
    case IMAGE_FORMAT_UV88:
        return {F::DXGI_FORMAT_R8G8_SNORM, F::DXGI_FORMAT_R8G8_SNORM, F::DXGI_FORMAT_UNKNOWN, 1, 2};
    case IMAGE_FORMAT_RGBA16161616F:
        return {F::DXGI_FORMAT_R16G16B16A16_FLOAT, F::DXGI_FORMAT_R16G16B16A16_FLOAT, F::DXGI_FORMAT_UNKNOWN, 1, 8};
    case IMAGE_FORMAT_RGBA16161616:
        return {F::DXGI_FORMAT_R16G16B16A16_UNORM, F::DXGI_FORMAT_R16G16B16A16_UNORM, F::DXGI_FORMAT_UNKNOWN, 1, 8};
    case IMAGE_FORMAT_R32F:
        return {F::DXGI_FORMAT_R32_FLOAT, F::DXGI_FORMAT_R32_FLOAT, F::DXGI_FORMAT_UNKNOWN, 1, 4};
    case IMAGE_FORMAT_RGBA32323232F:
        return {F::DXGI_FORMAT_R32G32B32A32_FLOAT, F::DXGI_FORMAT_R32G32B32A32_FLOAT, F::DXGI_FORMAT_UNKNOWN, 1, 16};
    default:
        return {};
    }
}

bool ValidDimensions(int width, int height)
{
    return width > 0 && height > 0 && width <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION &&
        height <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
}
}

HRESULT Textures::Create(int width, int height, int levels, ImageFormat image, int flags,
    ShaderAPITextureHandle_t& handle)
{
    handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if (!m_device || !ValidDimensions(width, height) || levels < 1 || levels > D3D11_REQ_MIP_LEVELS)
        return E_INVALIDARG;

    const auto format = GetFormat(image);
    if (format.resource == DXGI_FORMAT_UNKNOWN ||
        (flags & (TEXTURE_CREATE_DEPTHBUFFER | TEXTURE_CREATE_SYSMEM | TEXTURE_CREATE_AUTOMIPMAP)))
        return E_NOTIMPL;

    const bool cube = (flags & TEXTURE_CREATE_CUBEMAP) != 0;
    const bool target = (flags & TEXTURE_CREATE_RENDERTARGET) != 0;
    if (cube && (width != height || target))
        return E_NOTIMPL;

    Texture texture;
    auto& description = texture.description;
    description.Width = width;
    description.Height = height;
    description.MipLevels = levels;
    description.ArraySize = cube ? 6 : 1;
    description.Format = format.resource;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0);
    description.MiscFlags = cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
    texture.uploadFormat = format.linear;
    texture.sourceFormat = image;
    texture.blockSize = format.blockSize;
    texture.blockBytes = format.blockBytes;

    HRESULT result = m_device->CreateTexture2D(&description, nullptr, texture.resource.GetAddressOf());
    if (FAILED(result))
        return result;

    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format.linear;
    view.ViewDimension = cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
    if (cube)
        view.TextureCube.MipLevels = levels;
    else
        view.Texture2D.MipLevels = levels;
    result = m_device->CreateShaderResourceView(texture.resource.Get(), &view, texture.linear.GetAddressOf());
    if (FAILED(result))
        return result;

    if (format.srgb != DXGI_FORMAT_UNKNOWN)
    {
        view.Format = format.srgb;
        result = m_device->CreateShaderResourceView(texture.resource.Get(), &view, texture.srgb.GetAddressOf());
        if (FAILED(result))
            return result;
    }

    if (target)
    {
        D3D11_RENDER_TARGET_VIEW_DESC color{};
        color.Format = format.linear;
        color.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        result = m_device->CreateRenderTargetView(texture.resource.Get(), &color, texture.colorTarget.GetAddressOf());
        if (FAILED(result))
            return result;
        if (format.srgb != DXGI_FORMAT_UNKNOWN)
        {
            color.Format = format.srgb;
            result = m_device->CreateRenderTargetView(texture.resource.Get(), &color, texture.srgbTarget.GetAddressOf());
            if (FAILED(result))
                return result;
        }
    }

    return Insert(std::move(texture), handle);
}

HRESULT Textures::CreateDepth(int width, int height, bool shaderReadable, ShaderAPITextureHandle_t& handle)
{
    handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if (!m_device || !ValidDimensions(width, height))
        return E_INVALIDARG;

    Texture texture;
    texture.sourceFormat = shaderReadable ? IMAGE_FORMAT_NV_INTZ : IMAGE_FORMAT_NV_DST24;
    auto& description = texture.description;
    description.Width = width;
    description.Height = height;
    description.MipLevels = description.ArraySize = description.SampleDesc.Count = 1;
    description.Format = shaderReadable ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_D24_UNORM_S8_UINT;
    description.BindFlags = D3D11_BIND_DEPTH_STENCIL | (shaderReadable ? D3D11_BIND_SHADER_RESOURCE : 0);
    HRESULT result = m_device->CreateTexture2D(&description, nullptr, texture.resource.GetAddressOf());
    if (FAILED(result))
        return result;

    D3D11_DEPTH_STENCIL_VIEW_DESC depth{};
    depth.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    result = m_device->CreateDepthStencilView(texture.resource.Get(), &depth, texture.depthTarget.GetAddressOf());
    if (FAILED(result))
        return result;

    if (shaderReadable)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        result = m_device->CreateShaderResourceView(texture.resource.Get(), &view, texture.linear.GetAddressOf());
        if (FAILED(result))
            return result;
    }
    return Insert(std::move(texture), handle);
}

// Source can request only the levels down to 32x32 even though the map
// supplies the complete filtered cube. SAMPLE_L then clamps the roughness
// and reflection-footprint LOD to the last resident level. Expand only on
// full VTF uploads, before writing any faces. Keep the handle and sampler.
HRESULT Textures::PrepareProbeMips(ShaderAPITextureHandle_t handle, UINT levels)
{
    auto it = m_textures.find(handle);
    if (it == m_textures.end()) return E_INVALIDARG;
    auto& texture = it->second;
    auto desc = texture.description;
    if (!(desc.MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE) ||
        desc.ArraySize != 6 || levels <= desc.MipLevels ||
        _strnicmp(texture.name.c_str(), "maps/", 5) != 0)
        return S_FALSE;

    desc.MipLevels = levels;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> resource;
    HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, &resource);
    if (FAILED(hr)) return hr;

    auto makeView = [&](ID3D11ShaderResourceView* original, ID3D11ShaderResourceView** result) {
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        original->GetDesc(&view);
        view.TextureCube.MipLevels = levels;
        return m_device->CreateShaderResourceView(resource.Get(), &view, result);
    };
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> linear, srgb;
    hr = makeView(texture.linear.Get(), linear.GetAddressOf());
    if (FAILED(hr)) return hr;
    if (texture.srgb) {
        hr = makeView(texture.srgb.Get(), srgb.GetAddressOf());
        if (FAILED(hr)) return hr;
    }
    texture.resource = std::move(resource);
    texture.linear = std::move(linear);
    texture.srgb = std::move(srgb);
    texture.description = desc;
    return S_OK;
}

HRESULT Textures::Upload(ID3D11DeviceContext* context, ShaderAPITextureHandle_t handle,
    UINT mip, UINT face, UINT x, UINT y, UINT width, UINT height,
    ImageFormat image, const void* pixels, size_t bytes, UINT rowPitch)
try
{
    auto* texture = Find(handle);
    if (!context || !texture || !pixels || !width || !height || !texture->blockSize)
        return E_INVALIDARG;
    const auto& desc = texture->description;
    if (mip >= desc.MipLevels || face >= desc.ArraySize)
        return E_INVALIDARG;
    if (GetFormat(image).linear != texture->uploadFormat)
        return E_NOTIMPL;

    const UINT mipWidth = std::max(1u, desc.Width >> mip);
    const UINT mipHeight = std::max(1u, desc.Height >> mip);
    if (x >= mipWidth || y >= mipHeight || width > mipWidth - x || height > mipHeight - y)
        return E_INVALIDARG;

    const UINT block = texture->blockSize;
    if ((x % block) || (y % block) ||
        ((width % block) && (x + width != mipWidth)) ||
        ((height % block) && (y + height != mipHeight)))
        return E_INVALIDARG;

    const UINT rowCount = (height + block - 1) / block;
    const bool packedRgb = image == IMAGE_FORMAT_RGB888 || image == IMAGE_FORMAT_BGR888;
    const UINT rowBytes = packedRgb ? width * 3 : ((width + block - 1) / block) * texture->blockBytes;
    if (!rowPitch)
        rowPitch = rowBytes;
    if (rowPitch < rowBytes || bytes < (static_cast<size_t>(rowCount) - 1) * rowPitch + rowBytes)
        return E_INVALIDARG;

    std::vector<std::uint8_t> rgba;
    if (packedRgb)
    {
        const UINT expandedPitch = width * 4;
        rgba.resize(static_cast<size_t>(expandedPitch) * height);
        const auto* input = static_cast<const std::uint8_t*>(pixels);
        for (UINT row = 0; row < height; ++row)
        {
            const auto* source = input + static_cast<size_t>(row) * rowPitch;
            auto* target = rgba.data() + static_cast<size_t>(row) * expandedPitch;
            for (UINT column = 0; column < width; ++column, source += 3, target += 4)
            {
                std::copy_n(source, 3, target);
                target[3] = 255;
            }
        }
        pixels = rgba.data();
        rowPitch = expandedPitch;
    }

    const D3D11_BOX box{x, y, 0, x + width, y + height, 1};
    const bool fullMip = !x && !y && width == mipWidth && height == mipHeight;
    context->UpdateSubresource(texture->resource.Get(), D3D11CalcSubresource(mip, face, desc.MipLevels),
        fullMip ? nullptr : &box, pixels, rowPitch, 0);
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

HRESULT Textures::SetSampling(ShaderAPITextureHandle_t handle, const TextureSampling& settings)
{
    auto found = m_textures.find(handle);
    return found != m_textures.end() ? SetSampling(found->second, settings) : E_INVALIDARG;
}

HRESULT Textures::SetSampling(Texture& texture, const TextureSampling& settings) const
{
    const auto wrap = [](ShaderTexWrapMode_t mode) {
        switch (mode)
        {
        case SHADER_TEXWRAPMODE_REPEAT: return D3D11_TEXTURE_ADDRESS_WRAP;
        case SHADER_TEXWRAPMODE_BORDER: return D3D11_TEXTURE_ADDRESS_BORDER;
        default: return D3D11_TEXTURE_ADDRESS_CLAMP;
        }
    };
    const auto filter = [](ShaderTexFilterMode_t mode) {
        return mode == SHADER_TEXFILTERMODE_NEAREST || mode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST ||
            mode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR ? D3D11_FILTER_TYPE_POINT : D3D11_FILTER_TYPE_LINEAR;
    };
    if (!std::isfinite(settings.lodBias) || !std::isfinite(settings.minLod) || settings.minLod < 0)
        return E_INVALIDARG;

    const bool usesMipmaps = settings.min >= SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST;
    const bool linearMipmaps = settings.min == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR ||
        settings.min == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;

    D3D11_SAMPLER_DESC desc{};
    desc.AddressU = wrap(settings.u);
    desc.AddressV = wrap(settings.v);
    desc.AddressW = wrap(settings.w);
    desc.MipLODBias = std::clamp(settings.lodBias, -D3D11_MIP_LOD_BIAS_MAX, D3D11_MIP_LOD_BIAS_MAX);
    desc.MaxAnisotropy = std::clamp(settings.anisotropy, 1u, static_cast<UINT>(D3D11_MAX_MAXANISOTROPY));
    desc.MaxLOD = usesMipmaps ? D3D11_FLOAT32_MAX : 0.0f;
    desc.MinLOD = std::min(settings.minLod, desc.MaxLOD);
    const auto min = filter(settings.min);
    const auto mag = filter(settings.mag);
    const auto mip = linearMipmaps ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT;
    const bool anisotropic = settings.min == SHADER_TEXFILTERMODE_ANISOTROPIC && desc.MaxAnisotropy > 1;
    desc.Filter = anisotropic ? D3D11_FILTER_ANISOTROPIC :
        D3D11_ENCODE_BASIC_FILTER(min, mag, mip, D3D11_FILTER_REDUCTION_TYPE_STANDARD);
    desc.ComparisonFunc = D3D11_COMPARISON_NEVER;

    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
    auto result = m_device->CreateSamplerState(&desc, sampler.GetAddressOf());
    if (FAILED(result))
        return result;

    Microsoft::WRL::ComPtr<ID3D11SamplerState> comparison;
    if (texture.depthTarget && texture.linear)
    {
        // Shadow taps compare raw depth in the pixel shader.
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        desc.AddressU = desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        result = m_device->CreateSamplerState(&desc, comparison.GetAddressOf());
        if (FAILED(result))
            return result;
    }

    texture.sampler = std::move(sampler);
    texture.comparisonSampler = std::move(comparison);
    return S_OK;
}

HRESULT Textures::BindPixelTexture(ID3D11DeviceContext* context, Sampler_t sampler,
    ShaderAPITextureHandle_t handle, bool srgb, bool comparison) const
{
    const auto slot = static_cast<UINT>(sampler);
    if (!context || slot >= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT)
        return E_INVALIDARG;

    ID3D11ShaderResourceView* view;
    ID3D11SamplerState* state;
    auto hr = ResolvePixelTexture(handle, srgb, comparison, view, state);
    if (FAILED(hr)) return hr;
    context->PSSetShaderResources(slot, 1, &view);
    context->PSSetSamplers(slot, 1, &state);
    return S_OK;
}

HRESULT Textures::ResolvePixelTexture(ShaderAPITextureHandle_t handle, bool srgb, bool comparison,
    ID3D11ShaderResourceView*& view, ID3D11SamplerState*& state) const
{
    const auto* texture = Find(handle);
    if (!texture && handle != INVALID_SHADERAPI_TEXTURE_HANDLE) return E_INVALIDARG;
    view = texture ? (srgb && texture->srgb ? texture->srgb.Get() : texture->linear.Get()) : nullptr;
    state = texture ? (comparison ? texture->comparisonSampler.Get() : texture->sampler.Get()) : nullptr;
    if (texture && (!view || !state)) return E_INVALIDARG;
    if (texture && !debugRendering) ++texture->binds;
    return S_OK;
}

void Textures::SetName(ShaderAPITextureHandle_t handle, const char* name)
{
    auto it = m_textures.find(handle);
    if (it != m_textures.end() && name)
        it->second.name = name;
}

void Textures::FinishFrame()
{
    ++frame;
    for (auto& entry : m_textures)
        entry.second.lastBinds = std::exchange(entry.second.binds, 0u);
}

int Textures::MemoryUsed(IDebugTextureInfo::TextureMemoryType type) const
{
    if (type <= IDebugTextureInfo::MEMORY_RESERVED_MIN || type >= IDebugTextureInfo::MEMORY_RESERVED_MAX)
        return 0;
    const UINT skip = type == IDebugTextureInfo::MEMORY_ESTIMATE_PICMIP_1 ? 1 :
        type == IDebugTextureInfo::MEMORY_ESTIMATE_PICMIP_2 ? 2 : 0;
    uint64_t bytes = 0;
    for (const auto& entry : m_textures)
    {
        const auto& t = entry.second;
        if (type == IDebugTextureInfo::MEMORY_BOUND_LAST_FRAME && !t.lastBinds)
            continue;
        const auto& d = t.description;
        const UINT block = t.depthTarget ? 1 : t.blockSize;
        const UINT size = t.depthTarget ? 4 : t.blockBytes;
        for (UINT mip = std::min(skip, d.MipLevels - 1); mip < d.MipLevels; ++mip)
        {
            const UINT x = (std::max(1u, d.Width >> mip) + block - 1) / block;
            const UINT y = (std::max(1u, d.Height >> mip) + block - 1) / block;
            bytes += uint64_t(x) * y * size * d.ArraySize;
        }
    }
    return static_cast<int>(std::min<uint64_t>(INT_MAX, bytes));
}

ID3D11ShaderResourceView* Textures::ShaderView(ShaderAPITextureHandle_t handle, bool srgb) const
{
    const auto* texture = Find(handle);
    return texture ? (srgb && texture->srgb ? texture->srgb.Get() : texture->linear.Get()) : nullptr;
}

ID3D11RenderTargetView* Textures::ColorTarget(ShaderAPITextureHandle_t handle, bool srgb) const
{
    const auto* texture = Find(handle);
    return texture ? (srgb && texture->srgbTarget ? texture->srgbTarget.Get() : texture->colorTarget.Get()) : nullptr;
}

ID3D11DepthStencilView* Textures::DepthTarget(ShaderAPITextureHandle_t handle) const
{
    const auto* texture = Find(handle);
    return texture ? texture->depthTarget.Get() : nullptr;
}

ID3D11Texture2D* Textures::Resource(ShaderAPITextureHandle_t handle) const
{
    const auto* texture = Find(handle);
    return texture ? texture->resource.Get() : nullptr;
}

ImageFormat Textures::SourceFormat(ShaderAPITextureHandle_t handle) const
{
    const auto* texture = Find(handle);
    return texture ? texture->sourceFormat : IMAGE_FORMAT_UNKNOWN;
}

bool Textures::UploadLayout(ImageFormat image, UINT width, UINT height, UINT& rowBytes, UINT& rows)
{
    const auto format = GetFormat(image);
    if (!format.blockSize || !ValidDimensions(width, height))
        return false;
    const UINT bytes = image == IMAGE_FORMAT_RGB888 || image == IMAGE_FORMAT_BGR888 ? 3 : format.blockBytes;
    rowBytes = ((width + format.blockSize - 1) / format.blockSize) * bytes;
    rows = (height + format.blockSize - 1) / format.blockSize;
    return true;
}

bool Textures::Destroy(ShaderAPITextureHandle_t handle)
{
    auto it=m_textures.find(handle);
    if(it==m_textures.end()) return false;
    if(it->second.colorTarget) --m_targetCount;
    m_textures.erase(it);
    return true;
}

HRESULT Textures::Insert(Texture&& texture, ShaderAPITextureHandle_t& handle)
{
    if (m_nextId == std::numeric_limits<ShaderAPITextureHandle_t>::max())
        return E_OUTOFMEMORY;
    if (texture.linear)
    {
        TextureSampling defaults;
        if (texture.depthTarget)
            defaults.u = defaults.v = defaults.w = SHADER_TEXWRAPMODE_CLAMP;
        const auto result = SetSampling(texture, defaults);
        if (FAILED(result))
            return result;
    }
    try
    {
        auto result=m_textures.emplace(m_nextId, std::move(texture));
        if(result.second && result.first->second.colorTarget) ++m_targetCount;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    handle = m_nextId++;
    return S_OK;
}

const Textures::Texture* Textures::Find(ShaderAPITextureHandle_t handle) const
{
    const auto it = m_textures.find(handle);
    return it == m_textures.end() ? nullptr : &it->second;
}
}
