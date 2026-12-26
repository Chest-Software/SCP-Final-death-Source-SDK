// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <map>
#include <tuple>
#include <vector>

#include "d3d11_device.h"
#include "d3d11_draw_queue.h"
#include "d3d11_draw_pass.h"
#include "d3d11_vertex_layout.h"
#ifndef SCP_NATIVE_MATERIALS
#include "source_shader_library.h"
#endif

class IFileSystem;

namespace scp::dx11
{
inline constexpr char NativeMaterialPipelineVersion[] = "SCPD3D11MaterialPipeline001";
using MaterialTextures = std::array<ShaderAPITextureHandle_t, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT>;

struct DynamicPassState
{
    bool stencil = false;
    UINT8 stencilRead = D3D11_DEFAULT_STENCIL_READ_MASK;
    UINT8 stencilWrite = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    D3D11_STENCIL_OP stencilFail = D3D11_STENCIL_OP_KEEP;
    D3D11_STENCIL_OP depthFail = D3D11_STENCIL_OP_KEEP;
    D3D11_STENCIL_OP stencilPass = D3D11_STENCIL_OP_KEEP;
    D3D11_COMPARISON_FUNC stencilCompare = D3D11_COMPARISON_ALWAYS;
    int depthOverride = -1, alphaWrite = -1, colorWrite = -1;
    bool depthEquals = false, frontCCW = false, scissor = false, alphaToCoverage = false;
    bool ldrSky = false;
    float bias = 0.0f, slopeBias = 0.0f;

    bool operator<(const DynamicPassState& other) const;
    void Apply(MaterialPass& pass) const;
};

class INativeMaterialPipeline
{
public:
    virtual HRESULT TakeSnapshot(const MaterialPass& material, StateSnapshot_t& id) = 0;
    virtual HRESULT RenderPass(StateSnapshot_t id, int vertexCombo, int pixelCombo, const VertexLayout& layout,
        const IndexedMesh& mesh, const MaterialTextures& textures, ShaderAPITextureHandle_t colorTarget,
        ShaderAPITextureHandle_t depthTarget) = 0;
};

class MaterialPipeline final : public INativeMaterialPipeline
{
public:
    explicit MaterialPipeline(Device& device) : m_device(device) {}
    void SetFilesystem(IFileSystem* filesystem);
    void ReleaseDevice() { m_queue.Reset(); m_passes.clear(); }
    void Frame(bool vsync) { m_queue.Frame(m_device, vsync); }
    void InvalidateLists() { m_queue.Invalidate(); }
    void ClearSnapshots();
    const MaterialPass* GetSnapshot(StateSnapshot_t id) const;

    HRESULT TakeSnapshot(const MaterialPass& material, StateSnapshot_t& id) override;
    HRESULT RenderPass(StateSnapshot_t id, int vertexCombo, int pixelCombo, const VertexLayout& layout,
        const IndexedMesh& mesh, const MaterialTextures& textures, ShaderAPITextureHandle_t colorTarget,
        ShaderAPITextureHandle_t depthTarget) override;
    HRESULT RenderWithState(StateSnapshot_t id, int vertexCombo, int pixelCombo, const VertexLayout& layout,
        const IndexedMesh& mesh, const MaterialTextures& textures, ShaderAPITextureHandle_t colorTarget,
        ShaderAPITextureHandle_t depthTarget, const DynamicPassState& state, UINT stencilReference, int contact = 0);

private:
    Device& m_device;
#ifndef SCP_NATIVE_MATERIALS
    SourceShaderLibrary m_shaders;
#endif
    struct SnapshotLess
    {
        bool operator()(const MaterialPass& a, const MaterialPass& b) const;
    };
    // Map nodes keep the pass address stable as more materials are loaded.
    std::map<MaterialPass, StateSnapshot_t, SnapshotLess> m_uniqueSnapshots;
    std::vector<const MaterialPass*> m_snapshots;
    std::map<std::tuple<StateSnapshot_t, int, int, VertexFormat_t, bool, bool, int, DynamicPassState>, DrawPass> m_passes;
    DrawQueue m_queue;
};
}
