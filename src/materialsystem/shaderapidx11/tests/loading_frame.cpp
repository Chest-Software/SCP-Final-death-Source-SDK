// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_loading_frame.h"

#include <array>
#include <cmath>
#include <cstdio>

using namespace scp::dx11;
using Microsoft::WRL::ComPtr;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Loading frame check failed: %s (%d)\n", #x, __LINE__); return false; } } while (0)

namespace
{
constexpr int Width = 128, Height = 80;
using Rgba = std::array<unsigned char, 4>;

bool UploadSolid(Device& device, const Rgba& color, ShaderAPITextureHandle_t& handle)
{
    auto* store = device.GetTextures();
    CHECK(store && SUCCEEDED(store->Create(2, 2, 1, IMAGE_FORMAT_RGBA8888, 0, handle)));
    const std::array<Rgba,4> pixels = {color,color,color,color};
    CHECK(SUCCEEDED(store->Upload(device.GetContext(), handle, 0,0,0,0,2,2,
        IMAGE_FORMAT_RGBA8888,pixels.data(),sizeof(pixels),8)));
    return true;
}

bool ReadColors(Device& device, Rgba& outside, Rgba& inside)
{
    ComPtr<ID3D11Texture2D> back, staging;
    CHECK(SUCCEEDED(device.GetColorResource(SHADER_RENDERTARGET_BACKBUFFER, &back)));
    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&desc, nullptr, &staging)));
    auto* context = device.GetContext();
    context->CopyResource(staging.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE pixels{};
    CHECK(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels)));
    const auto* base = static_cast<const unsigned char*>(pixels.pData);
    const auto sample = [&](UINT x, UINT y, Rgba& out)
    {
        const auto* pixel = base + size_t(y) * pixels.RowPitch + x * 4;
        for (size_t i = 0; i < out.size(); ++i) out[i] = pixel[i];
    };
    sample(30, 30, outside);
    sample(70, 48, inside);
    context->Unmap(staging.Get(), 0);
    return true;
}

bool Near(const Rgba& actual, const Rgba& expected)
{
    for (size_t i = 0; i < actual.size(); ++i)
        if (std::abs(int(actual[i]) - int(expected[i])) > 2) return false;
    return true;
}

bool Test(HWND window)
{
    Device device;
    CHECK(SUCCEEDED(device.Create(window, nullptr, Width, Height)));
    ShaderAPITextureHandle_t bg, a, b;
    const Rgba background{20,40,60,255}, frameA{220,40,20,128}, frameB{10,220,10,255};
    CHECK(UploadSolid(device, background, bg) && UploadSolid(device, frameA, a) && UploadSolid(device, frameB, b));

    LoadingFrame loading;
    CHECK(!loading.Draw(device, 0));
    ShaderNonInteractiveInfo_t info{};
    info.m_hTempFullscreenTexture = bg;
    info.m_nPacifierCount = 2;
    info.m_pPacifierTextures[0] = a;
    info.m_pPacifierTextures[1] = b;
    info.m_flNormalizedX = info.m_flNormalizedY = .5f;
    info.m_flNormalizedSize = .25f;

    auto* ctx = device.GetContext();
    const D3D11_VIEWPORT viewport{7.f, 8.f, 80.f, 48.f, 0.f, 1.f};
    ctx->RSSetViewports(1, &viewport);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    loading.Configure(device, MATERIAL_NON_INTERACTIVE_MODE_STARTUP, &info);
    CHECK(loading.Draw(device, 0));
    UINT viewportCount = 1;
    D3D11_VIEWPORT after{};
    ctx->RSGetViewports(&viewportCount, &after);
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    ctx->IAGetPrimitiveTopology(&topology);
    CHECK(viewportCount == 1 && after.TopLeftX == viewport.TopLeftX && after.TopLeftY == viewport.TopLeftY &&
        after.Width == viewport.Width && after.Height == viewport.Height && topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    Rgba outside{}, inside{};
    CHECK(ReadColors(device, outside, inside));
    CHECK(Near(outside,background) && Near(inside,Rgba{120,40,40,255}));

    CHECK(loading.Draw(device, 120));
    CHECK(ReadColors(device, outside, inside));
    CHECK(Near(outside,background) && Near(inside,frameB));

    // A level-load spinner may be used without a supplied fullscreen image.
    info.m_hTempFullscreenTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    loading.Configure(device, MATERIAL_NON_INTERACTIVE_MODE_LEVEL_LOAD, &info);
    CHECK(loading.Draw(device, 120));
    CHECK(ReadColors(device, outside, inside));
    CHECK(Near(outside,Rgba{0,0,0,255}) && Near(inside,frameB));

    loading.Configure(device, MATERIAL_NON_INTERACTIVE_MODE_NONE, &info);
    CHECK(!loading.Draw(device, 0));
    loading.Reset();
    std::puts("DX11 loading frame: backdrop, animated alpha overlay, and normal pipeline state verified");
    return true;
}
}

int main()
{
    auto window = CreateWindowW(L"STATIC",L"DX11 loading-frame test",WS_POPUP,0,0,Width,Height,
        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!window) return 1;
    const bool success = Test(window);
    DestroyWindow(window);
    return success ? 0 : 1;
}
