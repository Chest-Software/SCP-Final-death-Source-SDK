// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <memory>
#include "shaderapi/ishaderapi.h"
#include "d3d11_draw_pass.h"

namespace scp::dx11
{
class Device;
void FlushPendingDraws();
void BeforeGeometryWrite(ID3D11Buffer* buffer);

class DrawQueue final
{
public:
    DrawQueue();
    ~DrawQueue();
    void Reset();
    void Invalidate();
    bool Enabled(Device& device);
    HRESULT Draw(Device& device, const DrawPass& pass, const IndexedMesh& mesh, const MaterialPass& material,
        const std::array<ShaderAPITextureHandle_t, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT>& textures,
        ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth, bool sky, UINT reference, bool eligible);
    void Frame(Device& device, bool vsync);
    void Flush();
    void BeforeWrite(ID3D11Buffer* buffer);
private:
    struct Impl;
    std::unique_ptr<Impl> m;
};
}

