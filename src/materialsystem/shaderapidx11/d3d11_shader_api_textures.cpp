// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"
#include "d3d11_failure_log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pixelwriter.h"
#include "filesystem.h"
#include <cmath>
#include <sstream>
#include <locale>
#include "vtf/vtf.h"

namespace scp::dx11
{
namespace
{
// GAME-relative sidecars also work in the BSP pak. Never derive paths from unchecked names.
bool ReadProbe(IFileSystem* files, const char* name, ProbeBox& box)
{
    if (!files || !name || !*name || std::strlen(name) > 200) return false;
    std::string key(name);
    std::replace(key.begin(), key.end(), '\\', '/');
    if (key.front() == '/' || key.find("..") != std::string::npos ||
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./- ") != std::string::npos)
        return false;
    if (std::getenv("SCP_DX11_PROBE_TRACE")) std::fprintf(stderr, "Cube %s\n", name);
    auto file = files->Open(("cfg/probes/" + key + ".box").c_str(), "rb", "GAME");
    if (!file) return false;
    char data[512];
    const unsigned size = files->Size(file);
    const bool ok = size && size <= sizeof(data) && files->Read(data, size, file) == int(size);
    files->Close(file);
    if (!ok) return false;
    std::istringstream input(std::string(data, size));
    input.imbue(std::locale::classic());
    for (int base : {0, 4, 8})
        for (int i = 0; i < 3; ++i)
            if (!(input >> box[base+i]) || !std::isfinite(box[base+i]) || std::abs(box[base+i]) > 131072)
                return false;
    for (int i = 0; i < 3; ++i)
        if (!(box[i] + 0.01f < box[8+i] && box[8+i] < box[4+i] - 0.01f)) return false;
    box[3] = 1e-8f;
    box[7] = 1e15f;
    return (input >> std::ws).eof();
}

bool Inside(const Rect_t& area, UINT width, UINT height)
{
    return area.x >= 0 && area.y >= 0 && area.width > 0 && area.height > 0 &&
        static_cast<UINT>(area.x) < width && static_cast<UINT>(area.y) < height &&
        static_cast<UINT>(area.width) <= width - area.x && static_cast<UINT>(area.height) <= height - area.y;
}

DXGI_FORMAT FormatFamily(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_TYPELESS;
    default: return format;
    }
}

ImageFormat CopyImageFormat(DXGI_FORMAT format)
{
    switch (FormatFamily(format))
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: return IMAGE_FORMAT_RGBA8888;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: return IMAGE_FORMAT_BGRA8888;
    case DXGI_FORMAT_B8G8R8X8_TYPELESS: return IMAGE_FORMAT_BGRX8888;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return IMAGE_FORMAT_RGBA16161616F;
    case DXGI_FORMAT_R16G16B16A16_UNORM: return IMAGE_FORMAT_RGBA16161616;
    case DXGI_FORMAT_R32_FLOAT: return IMAGE_FORMAT_R32F;
    default: return IMAGE_FORMAT_UNKNOWN;
    }
}

struct RGBOrder { int red; int green; int blue; int alpha; int pixelBytes; };
RGBOrder ChannelOrder(ImageFormat format)
{
    switch (format)
    {
    case IMAGE_FORMAT_RGBA8888: return {0, 1, 2, 3, 4};
    case IMAGE_FORMAT_ABGR8888: return {3, 2, 1, 0, 4};
    case IMAGE_FORMAT_ARGB8888: return {1, 2, 3, 0, 4};
    case IMAGE_FORMAT_BGRA8888: return {2, 1, 0, 3, 4};
    case IMAGE_FORMAT_BGRX8888: return {2, 1, 0, -1, 4};
    case IMAGE_FORMAT_RGB888: return {0, 1, 2, -1, 3};
    case IMAGE_FORMAT_BGR888: return {2, 1, 0, -1, 3};
    default: return {};
    }
}

bool ConvertRGB(const unsigned char* input, ImageFormat src, int srcPitch,
    unsigned char* output, ImageFormat dst, int dstPitch, int width, int height)
{
    const auto from = ChannelOrder(src);
    const auto to = ChannelOrder(dst);
    if (!from.pixelBytes || !to.pixelBytes)
        return false;
    for (int y = 0; y < height; ++y)
    {
        const auto* source = input + y * size_t(srcPitch);
        auto* dest = output + y * size_t(dstPitch);
        for (int x = 0; x < width; ++x, source += from.pixelBytes, dest += to.pixelBytes)
        {
            dest[to.red] = source[from.red];
            dest[to.green] = source[from.green];
            dest[to.blue] = source[from.blue];
            if (to.pixelBytes == 4)
                dest[to.alpha < 0 ? 3 : to.alpha] = from.alpha < 0 ? 255 : source[from.alpha];
        }
    }
    return true;
}
}

ImageFormat ShaderAPI::GetNearestSupportedFormat(ImageFormat format, bool) const
{
    UINT stride, rows;
    if (Textures::UploadLayout(format, 1, 1, stride, rows))
        return format;
    switch (format)
    {
    case IMAGE_FORMAT_NV_DST16:
    case IMAGE_FORMAT_NV_DST24:
    case IMAGE_FORMAT_NV_INTZ:
    case IMAGE_FORMAT_NV_RAWZ:
    case IMAGE_FORMAT_ATI_DST16:
    case IMAGE_FORMAT_ATI_DST24:
        return IMAGE_FORMAT_NV_INTZ;
    default:
        return IMAGE_FORMAT_RGBA8888;
    }
}

ImageFormat ShaderAPI::GetNearestRenderTargetFormat(ImageFormat format) const
{
    switch (format)
    {
    case IMAGE_FORMAT_RGBA8888:
    case IMAGE_FORMAT_BGRA8888:
    case IMAGE_FORMAT_BGRX8888:
    case IMAGE_FORMAT_RGBA16161616F:
    case IMAGE_FORMAT_RGBA16161616:
    case IMAGE_FORMAT_R32F:
    case IMAGE_FORMAT_RGBA32323232F:
        return format;
    default:
        return IMAGE_FORMAT_RGBA8888;
    }
}

ImageFormat ShaderAPI::GetNullTextureFormat() { return IMAGE_FORMAT_NV_NULL; }

ShaderAPITextureHandle_t ShaderAPI::CreateTexture(int width, int height, int depth, ImageFormat format,
    int levels, int copies, int flags, const char* name, const char*)
{
    auto* textures = m_device.GetTextures();
    if (!textures || width <= 0 || height <= 0 || depth != 1 || copies < 1 || levels < 0)
        return INVALID_SHADERAPI_TEXTURE_HANDLE;
    ShaderAPITextureHandle_t handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if (flags & TEXTURE_CREATE_DEPTHBUFFER)
    {
        Check(textures->CreateDepth(width, height, true, handle), "CreateTexture depth");
        textures->SetName(handle, name);
        return handle;
    }
    if (levels == 0)
    {
        UINT largest = std::max(width, height);
        do { ++levels; } while (largest >>= 1);
    }
    // Source copies the swap chain into these textures. Keep the same DXGI
    // family even when legacy material code requests BGRX or BGRA.
    if ((flags & TEXTURE_CREATE_RENDERTARGET) && name && !_strnicmp(name, "_rt_FullFrameFB", 15) &&
        (format == IMAGE_FORMAT_BGRX8888 || format == IMAGE_FORMAT_BGRA8888))
        format = IMAGE_FORMAT_RGBA8888;
    const auto native = flags & TEXTURE_CREATE_RENDERTARGET ? GetNearestRenderTargetFormat(format) :
        GetNearestSupportedFormat(format, true);
    Check(textures->Create(width, height, levels, native, flags, handle), "CreateTexture");
    if (std::getenv("SCP_DX11_STARTUP_TRACE"))
        std::fprintf(stderr, "Create texture %lld, %dx%d, levels %d, copies %d, flags %x\n", static_cast<long long>(handle), width, height, levels, copies, flags);
    if (handle != INVALID_SHADERAPI_TEXTURE_HANDLE)
    {
        TextureSampling sampling;
        textures->SetName(handle, name);
        ProbeBox box{};
        if ((flags & TEXTURE_CREATE_CUBEMAP) && ReadProbe(m_probeFiles, name, box))
            textures->SetProbe(handle, box);
        sampling.anisotropy = m_anisotropy;
        m_sampling.try_emplace(handle, sampling);
    }
    return handle;
}

void ShaderAPI::CreateTextures(ShaderAPITextureHandle_t* handles, int count, int width, int height, int depth,
    ImageFormat format, int levels, int copies, int flags, const char* name, const char* group)
{
    if (!handles)
        return;
    for (int i = 0; i < count; ++i)
        handles[i] = CreateTexture(width, height, depth, format, levels, copies, flags, name, group);
}

ShaderAPITextureHandle_t ShaderAPI::CreateDepthTexture(ImageFormat, int width, int height, const char*, bool readable)
{
    ShaderAPITextureHandle_t handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if (auto* textures = m_device.GetTextures())
        Check(textures->CreateDepth(width, height, readable, handle), "CreateDepthTexture");
    return handle;
}

void ShaderAPI::DeleteTexture(ShaderAPITextureHandle_t handle)
{
    if (auto* textures = m_device.GetTextures())
        textures->Destroy(handle);
    m_sampling.erase(handle);
    if (m_modifiedTexture == handle)
        m_modifiedTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if (m_textureWrite.handle == handle)
        m_textureWrite = {};
    for (auto& texture : m_pixelTextures)
        if (texture == handle)
            texture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    for (auto& texture : m_standardTextures)
        if (texture == handle)
            texture = INVALID_SHADERAPI_TEXTURE_HANDLE;
}

bool ShaderAPI::IsTexture(ShaderAPITextureHandle_t handle)
{
    const auto* textures = m_device.GetTextures();
    return textures && textures->Resource(handle);
}
bool ShaderAPI::IsTextureResident(ShaderAPITextureHandle_t handle) { return IsTexture(handle); }
void ShaderAPI::ModifyTexture(ShaderAPITextureHandle_t handle) { m_modifiedTexture = handle; }

void ShaderAPI::UploadTexture(ShaderAPITextureHandle_t handle, int mip, int face, int x, int y, int width, int height,
    ImageFormat format, int stride, const void* data)
{
    auto* textures = m_device.GetTextures();
    if (!textures || !data || mip < 0 || face < 0 || x < 0 || y < 0 || width <= 0 || height <= 0 || stride < 0)
        return;
    const auto destination = textures->SourceFormat(handle);
    UINT rowBytes = 0, rows = 0;
    if (!Textures::UploadLayout(format, width, height, rowBytes, rows))
    {
        const auto order = ChannelOrder(format);
        if (!order.pixelBytes && m_util)
        {
            const auto& info = m_util->ImageFormatInfo(format);
            if (!info.m_IsCompressed && info.m_NumBytes > 0)
                rowBytes = width * info.m_NumBytes;
        }
        else
        {
            rowBytes = width * order.pixelBytes;
        }
        if (!rowBytes)
        {
            Unsupported("TexImage2D, input format");
            return;
        }
        rows = height;
    }
    const UINT pitch = stride ? stride : rowBytes;
    if (pitch < rowBytes || !rows)
        return;
    const size_t size = size_t(rows - 1) * pitch + rowBytes;
    auto result = textures->Upload(m_device.GetContext(), handle, mip, face, x, y, width, height, format, data, size, pitch);
    if (result == E_NOTIMPL && destination != IMAGE_FORMAT_UNKNOWN)
    {
        UINT destPitch = 0, destRows = 0;
        if (Textures::UploadLayout(destination, width, height, destPitch, destRows))
        {
            std::vector<unsigned char> converted(size_t(destPitch) * destRows);
            const bool supported = ConvertRGB(static_cast<const unsigned char*>(data), format, pitch,
                converted.data(), destination, destPitch, width, height);
            if (supported || (m_util && m_util->ConvertImageFormat(
                    const_cast<unsigned char*>(static_cast<const unsigned char*>(data)), format, converted.data(),
                    destination, width, height, pitch, destPitch)))
                result = textures->Upload(m_device.GetContext(), handle, mip, face, x, y, width, height,
                    destination, converted.data(), converted.size(), destPitch);
        }
    }
    if (FAILED(result))
    {
        char operation[192];
        std::snprintf(operation, sizeof(operation), "Texture upload %lld, mip %d, face %d, box (%d,%d) %dx%d, format %d -> %d",
            static_cast<long long>(handle), mip, face, x, y, width, height, format, destination);
        Check(result, operation);
    }
}

void ShaderAPI::TexImage2D(int level, int face, ImageFormat, int z, int width, int height,
    ImageFormat format, bool tiled, void* data)
{
    TexSubImage2D(level, face, 0, 0, z, width, height, format, 0, tiled, data);
}
void ShaderAPI::TexSubImage2D(int level, int face, int x, int y, int z, int width, int height,
    ImageFormat format, int pitch, bool tiled, void* data)
{
    if (z || tiled)
        Unsupported("TexSubImage2D, volume or tiled textures");
    else
        UploadTexture(m_modifiedTexture, level, face, x, y, width, height, format, pitch, data);
}
void ShaderAPI::TexImageFromVTF(IVTFTexture* vtf, int frame)
{
    if (!vtf || frame < 0 || frame >= vtf->FrameCount())
        return;
    auto* textures = m_device.GetTextures();
    auto* target = textures ? textures->Resource(m_modifiedTexture) : nullptr;
    if (!target)
        return;
    D3D11_TEXTURE2D_DESC desc{};
    target->GetDesc(&desc);
    if (desc.ArraySize == 6 && vtf->FaceCount() >= 6 && vtf->MipCount() > int(desc.MipLevels) &&
        vtf->Width() == int(desc.Width) && vtf->Height() == int(desc.Height) && vtf->Depth() == 1)
    {
        FlushPendingDraws();
        const HRESULT hr = textures->PrepareProbeMips(m_modifiedTexture, UINT(vtf->MipCount()));
        if (hr == S_OK) desc.MipLevels = UINT(vtf->MipCount());
        else if (FAILED(hr)) ReportRendererFailure("PrepareProbeMips", hr);
    }
    // Preserve the Source allocation for ordinary textures and partial uploads.
    const int levels = std::min(vtf->MipCount(), static_cast<int>(desc.MipLevels));
    for (int mip = 0; mip < levels; ++mip)
    {
        int width, height, depth;
        vtf->ComputeMipLevelDimensions(mip, &width, &height, &depth);
        if (depth != 1)
        {
            Unsupported("TexImageFromVTF, volume");
            return;
        }
        const int faces = std::min(vtf->FaceCount(), 6);
        for (int face = 0; face < faces; ++face)
            UploadTexture(m_modifiedTexture, mip, face, 0, 0, width, height, vtf->Format(), 0, vtf->ImageData(frame, face, mip));
    }
}

bool ShaderAPI::TexLock(int level, int face, int x, int y, int width, int height, CPixelWriter& writer)
{
    auto* textures = m_device.GetTextures();
    if (!textures || m_textureWrite.handle || width <= 0 || height <= 0)
        return false;
    const auto format = textures->SourceFormat(m_modifiedTexture);
    switch (format)
    {
    case IMAGE_FORMAT_RGBA8888:
    case IMAGE_FORMAT_BGRA8888:
    case IMAGE_FORMAT_BGRX8888:
    case IMAGE_FORMAT_BGR888:
    case IMAGE_FORMAT_RGBA16161616:
    case IMAGE_FORMAT_RGBA16161616F:
    case IMAGE_FORMAT_R32F:
        break;
    default: return false;
    }
    UINT bytes, rows;
    if (!Textures::UploadLayout(format, width, height, bytes, rows))
        return false;
    m_textureWrite = {std::vector<std::uint8_t>(size_t(bytes) * rows), m_modifiedTexture, format,
        level, face, x, y, width, height, bytes};
    writer.SetPixelMemory(format, m_textureWrite.bytes.data(), bytes);
    return true;
}

void ShaderAPI::TexUnlock()
{
    if (!m_textureWrite.handle)
        return;
    auto write = std::move(m_textureWrite);
    m_textureWrite = {};
    UploadTexture(write.handle, write.mip, write.face, write.x, write.y, write.width, write.height,
        write.format, write.pitch, write.bytes.data());
}

void ShaderAPI::ByCurrentTexture(void (*edit)(TextureSampling&, float), float value)
{
    if (auto* textures = m_device.GetTextures(); textures && textures->Resource(m_modifiedTexture))
    {
        auto& current = m_sampling[m_modifiedTexture];
        auto desired = current;
        edit(desired, value);
        const auto result = textures->SetSampling(m_modifiedTexture, desired);
        if (SUCCEEDED(result))
            current = desired;
        else
            Check(result, "SetTextureSampling");
    }
}
void ShaderAPI::TexMinFilter(ShaderTexFilterMode_t mode)
{
    ByCurrentTexture([](auto& s, float value) { s.min = static_cast<ShaderTexFilterMode_t>(int(value)); }, mode);
}
void ShaderAPI::TexMagFilter(ShaderTexFilterMode_t mode)
{
    ByCurrentTexture([](auto& s, float value) { s.mag = static_cast<ShaderTexFilterMode_t>(int(value)); }, mode);
}
void ShaderAPI::TexWrap(ShaderTexCoordComponent_t axis, ShaderTexWrapMode_t mode)
{
    switch (axis)
    {
    case SHADER_TEXCOORD_S: ByCurrentTexture([](auto& s, float v) { s.u = static_cast<ShaderTexWrapMode_t>(int(v)); }, mode); break;
    case SHADER_TEXCOORD_T: ByCurrentTexture([](auto& s, float v) { s.v = static_cast<ShaderTexWrapMode_t>(int(v)); }, mode); break;
    case SHADER_TEXCOORD_U: ByCurrentTexture([](auto& s, float v) { s.w = static_cast<ShaderTexWrapMode_t>(int(v)); }, mode); break;
    }
}
void ShaderAPI::TexLodBias(float value) { ByCurrentTexture([](auto& s, float v) { s.lodBias = v; }, value); }
void ShaderAPI::TexLodClamp(int level) { ByCurrentTexture([](auto& s, float v) { s.minLod = v; }, std::max(level, 0)); }
void ShaderAPI::TexSetPriority(int priority)
{
    if (auto* textures = m_device.GetTextures())
        if (auto* resource = textures->Resource(m_modifiedTexture))
            resource->SetEvictionPriority(priority > 0 ? DXGI_RESOURCE_PRIORITY_HIGH : DXGI_RESOURCE_PRIORITY_NORMAL);
}
void ShaderAPI::SetAnisotropicLevel(int level)
{
    m_anisotropy = std::clamp(level, 1, D3D11_MAX_MAXANISOTROPY);
    if (auto* textures = m_device.GetTextures())
        for (auto& [handle, sampling] : m_sampling)
        {
            sampling.anisotropy = m_anisotropy;
            Check(textures->SetSampling(handle, sampling), "SetAnisotropicLevel");
        }
    if (m_util)
        m_util->NoteAnisotropicLevel(m_anisotropy);
}

void ShaderAPI::BindTexture(Sampler_t sampler, ShaderAPITextureHandle_t handle)
{
    const auto slot = static_cast<size_t>(sampler);
    if (slot < m_pixelTextures.size())
        m_pixelTextures[slot] = handle;
}
void ShaderAPI::SetStandardTextureHandle(StandardTextureId_t id, ShaderAPITextureHandle_t handle)
{
    if (static_cast<size_t>(id) < m_standardTextures.size())
        m_standardTextures[id] = handle;
}
void ShaderAPI::BindStandardTexture(Sampler_t sampler, StandardTextureId_t id)
{
    const auto handle = static_cast<size_t>(id) < m_standardTextures.size() ? m_standardTextures[id] : 0;
    if (handle)
        BindTexture(sampler, handle);
    else if (m_util)
        m_util->BindStandardTexture(sampler, id);
}
void ShaderAPI::GetStandardTextureDimensions(int* width, int* height, StandardTextureId_t id)
{
    D3D11_TEXTURE2D_DESC desc{};
    const auto* textures = m_device.GetTextures();
    if (textures && static_cast<size_t>(id) < m_standardTextures.size())
        if (auto* texture = textures->Resource(m_standardTextures[id]))
            texture->GetDesc(&desc);
    if (desc.Width == 0 && m_util)
    {
        m_util->GetStandardTextureDimensions(width, height, id);
        return;
    }
    if (width) *width = desc.Width;
    if (height) *height = desc.Height;
}
void ShaderAPI::SetFullScreenTextureHandle(ShaderAPITextureHandle_t handle)
{
    SetStandardTextureHandle(TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0, handle);
}
ITexture* ShaderAPI::GetRenderTargetEx(int slot) { return m_util ? m_util->GetRenderTargetEx(slot) : nullptr; }

void ShaderAPI::CopyRenderTargetToScratchTexture(ShaderAPITextureHandle_t source, ShaderAPITextureHandle_t target,
    Rect_t* sourceRect, Rect_t* targetRect)
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> input, output;
    if (FAILED(m_device.GetColorResource(source, input.GetAddressOf())) ||
        FAILED(m_device.GetColorResource(target, output.GetAddressOf(), true)) || input.Get() == output.Get())
        return;
    D3D11_TEXTURE2D_DESC src{}, dst{};
    input->GetDesc(&src);
    output->GetDesc(&dst);
    const Rect_t from = sourceRect ? *sourceRect : Rect_t{0, 0, int(src.Width), int(src.Height)};
    const Rect_t to = targetRect ? *targetRect : Rect_t{0, 0, int(dst.Width), int(dst.Height)};
    if (source == SHADER_RENDERTARGET_BACKBUFFER && Inside(from,src.Width,src.Height) &&
        Inside(to,dst.Width,dst.Height) && (from.width != to.width || from.height != to.height ||
        FormatFamily(src.Format) != FormatFamily(dst.Format)))
    {
        static unsigned trace = 0;
        if (std::getenv("SCP_DX11_VIDEO_TRACE") && trace++ < 10)
            std::fprintf(stderr,"stretch %dx%d -> %dx%d\n",from.width,from.height,to.width,to.height);
        const D3D11_BOX box{UINT(from.x), UINT(from.y), 0, UINT(from.x+from.width), UINT(from.y+from.height), 1};
        const D3D11_VIEWPORT viewport{float(to.x),float(to.y),float(to.width),float(to.height),0.f,1.f};
        if (m_presentation.ScreenPass().Stretch(m_device,input.Get(),box,
                m_device.GetTextures()->ColorTarget(target,false),viewport)) return;
    }
    if (!Inside(from, src.Width, src.Height) || !Inside(to, dst.Width, dst.Height) ||
        FormatFamily(src.Format) != FormatFamily(dst.Format) ||
        src.SampleDesc.Count != dst.SampleDesc.Count || from.width != to.width || from.height != to.height)
    {
        static unsigned diagnostics = 0;
        if (std::getenv("SCP_DX11_VIDEO_TRACE") && diagnostics++ < 10)
            std::fprintf(stderr, "copy %u %dx%d /%ux%u to %u %dx%d /%ux%u\n",
                src.Format, from.width, from.height, src.Width, src.Height,
                dst.Format, to.width, to.height, dst.Width, dst.Height);
        Unsupported("CopyRenderTargetToScratchTexture, copy requires matching formats and extents");
        return;
    }
    const D3D11_BOX region{UINT(from.x), UINT(from.y), 0, UINT(from.x + from.width), UINT(from.y + from.height), 1};
    if (target == SHADER_RENDERTARGET_BACKBUFFER) m_device.ResolveScene(true);
    m_device.GetContext()->CopySubresourceRegion(output.Get(), 0, to.x, to.y, 0, input.Get(), 0, &region);
}
void ShaderAPI::CopyRenderTargetToTexture(ShaderAPITextureHandle_t target)
{
    CopyRenderTargetToScratchTexture(m_colorTarget, target, nullptr, nullptr);
}
void ShaderAPI::CopyRenderTargetToTextureEx(ShaderAPITextureHandle_t target, int slot, Rect_t* from, Rect_t* to)
{
    if (slot == 0)
    {
        if (from && m_colorTarget == SHADER_RENDERTARGET_BACKBUFFER && !from->x && !from->y)
        {
            m_sceneWidth = from->width;
            m_sceneHeight = from->height;
        }
        CopyRenderTargetToScratchTexture(m_colorTarget, target, from, to);
    }
    else
        Unsupported("CopyRenderTargetToTextureEx, MRT");
}
void ShaderAPI::CopyTextureToRenderTargetEx(int slot, ShaderAPITextureHandle_t source, Rect_t* from, Rect_t* to)
{
    if (slot == 0)
        CopyRenderTargetToScratchTexture(source, m_colorTarget, from, to);
    else
        Unsupported("CopyTextureToRenderTargetEx, MRT");
}
void ShaderAPI::CopyTextureToTexture(ShaderAPITextureHandle_t source, ShaderAPITextureHandle_t target)
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> input, output;
    if (FAILED(m_device.GetColorResource(source, input.GetAddressOf())) ||
        FAILED(m_device.GetColorResource(target, output.GetAddressOf(), true)) || input.Get() == output.Get())
        return;
    D3D11_TEXTURE2D_DESC src{}, dst{};
    input->GetDesc(&src);
    output->GetDesc(&dst);
    if (src.Width == dst.Width && src.Height == dst.Height && src.MipLevels == dst.MipLevels &&
        src.ArraySize == dst.ArraySize && src.SampleDesc.Count == dst.SampleDesc.Count &&
        FormatFamily(src.Format) == FormatFamily(dst.Format))
    {
        if (target == SHADER_RENDERTARGET_BACKBUFFER) m_device.ResolveScene(true);
        m_device.GetContext()->CopyResource(output.Get(), input.Get());
    }
    else
        Unsupported("CopyTextureToTexture, incompatible resources");
}

void ShaderAPI::ReadPixels(int x, int y, int width, int height, unsigned char* data, ImageFormat format)
{
    const auto layout = ChannelOrder(format);
    UINT pitch, rows;
    if (layout.pixelBytes)
        pitch = width > 0 ? width * layout.pixelBytes : 0;
    else if (!Textures::UploadLayout(format, width, height, pitch, rows))
        return;
    Rect_t src{x, y, width, height};
    Rect_t dst{0, 0, width, height};
    ReadPixels(&src, &dst, data, format, pitch);
}

void ShaderAPI::ReadPixels(Rect_t* from, Rect_t* to, unsigned char* data, ImageFormat format, int stride)
{
    if (!data || stride < 0) return;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> input;
    if (FAILED(m_device.GetColorResource(m_colorTarget, input.GetAddressOf())))
        return;
    D3D11_TEXTURE2D_DESC desc{};
    input->GetDesc(&desc);
    Rect_t full{0,0,int(desc.Width),int(desc.Height)};
    if (!from) from=&full;
    Rect_t packed{0,0,from->width,from->height};
    if (!to) to=&packed;
    if (!Inside(*to,D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION,D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) ||
        !Inside(*from, desc.Width, desc.Height) || desc.SampleDesc.Count != 1)
        return;
    const auto sourceFormat = CopyImageFormat(desc.Format);
    if (sourceFormat == IMAGE_FORMAT_UNKNOWN) return;
    UINT rowBytes, rows;
    const auto RGB = ChannelOrder(format);
    if (RGB.pixelBytes)
    {
        rowBytes = from->width * RGB.pixelBytes;
        rows = from->height;
    }
    else if (!Textures::UploadLayout(format, from->width, from->height, rowBytes, rows) || rows != from->height)
    {
        return;
    }
    const UINT outBpp = rowBytes / from->width;
    if (!outBpp || rowBytes != outBpp * from->width) return;
    const UINT minPitch = (to->x + to->width) * outBpp;
    if (!stride) stride = int(minPitch);
    if (static_cast<UINT>(stride) < minPitch) return;
    const bool scale = from->width!=to->width || from->height!=to->height;
    // Stage once. If sizes differ, resample one source-format scanline at
    // a time rather than allocating another full-res screenshot.
    const auto srcRGB=ChannelOrder(sourceFormat);
    UINT srcBpp=srcRGB.pixelBytes, srcRows=0;
    if (scale && !srcBpp && (!Textures::UploadLayout(sourceFormat,1,1,srcBpp,srcRows) || srcRows!=1)) return;
    std::vector<unsigned char> scanline(scale ? size_t(to->width)*srcBpp : 0);
    desc.Width = from->width;
    desc.Height = from->height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    if (FAILED(m_device.GetDevice()->CreateTexture2D(&desc, nullptr, staging.GetAddressOf())))
        return;
    const D3D11_BOX region{UINT(from->x), UINT(from->y), 0, UINT(from->x + from->width), UINT(from->y + from->height), 1};
    auto* context = m_device.GetContext();
    context->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, input.Get(), 0, &region);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
        return;
    auto* destination = data + size_t(to->y) * stride + size_t(to->x) * (rowBytes / from->width);
    auto* source = static_cast<unsigned char*>(mapped.pData);
    if (scale)
    {
        for (int y=0;y<to->height;++y)
        {
            const int sy=int((2LL*y+1)*from->height/(2LL*to->height));
            const auto* row=source+size_t(sy)*mapped.RowPitch;
            for (int x=0;x<to->width;++x)
            {
                const int sx=int((2LL*x+1)*from->width/(2LL*to->width));
                std::memcpy(scanline.data()+size_t(x)*srcBpp,row+size_t(sx)*srcBpp,srcBpp);
            }
            auto* dst=destination+size_t(y)*stride;
            const int srcStride=int(scanline.size());
            if (sourceFormat==format) std::memcpy(dst,scanline.data(),scanline.size());
            else if (!ConvertRGB(scanline.data(),sourceFormat,srcStride,dst,format,stride,to->width,1) &&
                     (!m_util || !m_util->ConvertImageFormat(scanline.data(),sourceFormat,dst,format,to->width,1,srcStride,stride)))
                break;
        }
    }
    else if (sourceFormat == format)
    {
        for (UINT y = 0; y < rows; ++y)
            std::memcpy(destination + y * size_t(stride), source + y * size_t(mapped.RowPitch), rowBytes);
    }
    else if (!ConvertRGB(source, sourceFormat, mapped.RowPitch, destination, format, stride, from->width, from->height))
    {
        if (!m_util || !m_util->ConvertImageFormat(source, sourceFormat, destination, format, from->width,
                from->height, mapped.RowPitch, stride))
            Unsupported("ReadPixels, destination format");
    }
    context->Unmap(staging.Get(), 0);
}
}
