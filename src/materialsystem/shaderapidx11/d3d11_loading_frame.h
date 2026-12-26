// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <mutex>
#include <wrl/client.h>
#include "d3d11_device.h"
#include "shaderapi/IShaderDevice.h"

namespace scp::dx11
{
// Renders Source's non-interactive startup/level-load frame on the same
// swap chain, independently of the 3D and VGUI pipeline.
class LoadingFrame final
{
public:
    void Configure(Device& device, MaterialNonInteractiveMode_t mode, const ShaderNonInteractiveInfo_t* info);
    void Reset();
    bool Draw(Device& device, ULONGLONG milliseconds);
    bool Stretch(Device& device, ID3D11Texture2D* source, const D3D11_BOX& box,
                 ID3D11RenderTargetView* target, const D3D11_VIEWPORT& viewport);

private:
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    struct Pipeline
    {
        Ptr<ID3D11DeviceContext> commands;
        Ptr<ID3D11VertexShader> vertex;
        Ptr<ID3D11PixelShader> pixel;
        Ptr<ID3D11SamplerState> sampler;
        Ptr<ID3D11RasterizerState> raster;
        Ptr<ID3D11BlendState> blend;
        Ptr<ID3D11DepthStencilState> depth;
        Ptr<ID3D11Texture2D> crop;
        Ptr<ID3D11ShaderResourceView> cropView;
        UINT width = 0, height = 0;
        bool Prepare(ID3D11Device* gpu);
    };
    void ClearContent();

    std::mutex m_lock;
    Pipeline m_pipeline;
    Ptr<ID3D11ShaderResourceView> m_backdrop;
    std::array<Ptr<ID3D11ShaderResourceView>, 64> m_pacifiers;
    size_t m_count = 0;
    float m_x = 0.f, m_y = 0.f, m_size = 0.f;
};
}
