// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_material_pipeline.h"
#ifndef SCP_NATIVE_MATERIALS
#include "probe_shader.h"
#endif
#include "SkyVS.inc"
#include "SkyPS.inc"
#ifdef SCP_NATIVE_MATERIALS
#include "world_vs.inc"
#include "world_ps.inc"
#include "ui_vs.inc"
#include "ui_color_vs.inc"
#include "ui_ps.inc"
#include "shadow_ps.inc"
#include "model_vs.inc"
#include "model_packed_vs.inc"
#include "model_skin_vs.inc"
#include "model_packed_skin_vs.inc"
#include "model_baked_vs.inc"
#include "model_packed_baked_vs.inc"
#include "model_skin_baked_vs.inc"
#include "model_packed_skin_baked_vs.inc"
#include "model_ps.inc"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <utility>

namespace scp::dx11
{
bool DynamicPassState::operator<(const DynamicPassState& other) const
{
    const auto key = [](const DynamicPassState& s) {
        return std::tie(s.stencil, s.stencilRead, s.stencilWrite, s.stencilFail, s.depthFail, s.stencilPass,
            s.stencilCompare, s.depthOverride, s.alphaWrite, s.colorWrite, s.depthEquals, s.frontCCW,
            s.scissor, s.alphaToCoverage, s.ldrSky, s.bias, s.slopeBias);
    };
    return key(*this) < key(other);
}

void DynamicPassState::Apply(MaterialPass& pass) const
{
    if (depthOverride != -1)
        pass.depth.DepthEnable = depthOverride;
    if (depthEquals)
        pass.depth.DepthFunc = D3D11_COMPARISON_EQUAL;
    if (stencil)
    {
        pass.depth.StencilEnable = TRUE;
        pass.depth.StencilReadMask = stencilRead;
        pass.depth.StencilWriteMask = stencilWrite;
        pass.depth.FrontFace = pass.depth.BackFace = {stencilFail, depthFail, stencilPass, stencilCompare};
    }
    auto& mask = pass.blend.RenderTarget[0].RenderTargetWriteMask;
    if (alphaWrite != -1)
        mask = alphaWrite ? mask | D3D11_COLOR_WRITE_ENABLE_ALPHA : mask & ~D3D11_COLOR_WRITE_ENABLE_ALPHA;
    if (colorWrite != -1)
    {
        const UINT8 rgb = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        mask = colorWrite ? mask | rgb : mask & ~rgb;
    }
    pass.blend.AlphaToCoverageEnable = pass.blend.AlphaToCoverageEnable || alphaToCoverage;
    pass.rasterizer.FrontCounterClockwise = frontCCW;
    pass.rasterizer.ScissorEnable = scissor;
    if (pass.polygonOffset == SHADER_POLYOFFSET_DECAL || pass.polygonOffset == SHADER_POLYOFFSET_SHADOW_BIAS)
    {
        pass.rasterizer.DepthBias = pass.polygonOffset == SHADER_POLYOFFSET_DECAL ? -1 :
            static_cast<INT>(std::lround(std::clamp(bias, -1.0f, 1.0f) * (1 << 24)));
        pass.rasterizer.SlopeScaledDepthBias = pass.polygonOffset == SHADER_POLYOFFSET_DECAL ? -1.0f : slopeBias;
        pass.polygonOffset = SHADER_POLYOFFSET_DISABLE;
    }
}

void MaterialPipeline::SetFilesystem(IFileSystem* filesystem)
{
    ClearSnapshots();
#ifndef SCP_NATIVE_MATERIALS
    m_shaders = SourceShaderLibrary(filesystem);
#endif
}

// Source uses signed 16-bit snapshot IDs across level transitions. Share
// identical immutable passes, ignoring padding in the D3D11 descriptors.
bool MaterialPipeline::SnapshotLess::operator()(const MaterialPass& a, const MaterialPass& b) const
{
    const auto state = [](const MaterialPass& p) {
        const auto& d = p.depth;
        const auto& r = p.rasterizer;
        return std::tie(p.vertexShader, p.pixelShader, p.vertexCombo, p.pixelCombo,
            p.vertexFlags, p.textureCoordinates, p.userDataSize, p.textureDimensions,
            p.textures, p.srgbTextures, p.shadowTextures, p.alphaFunction, p.polygonOffset,
            p.fog, p.morphFormat, p.srgbWrite, p.alphaTest, p.separateAlpha, p.vertexBlend,
            p.noFogGammaCorrection, p.fixedFunction,
            p.blend.AlphaToCoverageEnable, p.blend.IndependentBlendEnable,
            d.DepthEnable, d.DepthWriteMask, d.DepthFunc, d.StencilEnable, d.StencilReadMask, d.StencilWriteMask,
            d.FrontFace.StencilFailOp, d.FrontFace.StencilDepthFailOp, d.FrontFace.StencilPassOp, d.FrontFace.StencilFunc,
            d.BackFace.StencilFailOp, d.BackFace.StencilDepthFailOp, d.BackFace.StencilPassOp, d.BackFace.StencilFunc,
            r.FillMode, r.CullMode, r.FrontCounterClockwise, r.DepthBias, r.DepthClipEnable,
            r.ScissorEnable, r.MultisampleEnable, r.AntialiasedLineEnable);
    };
    if (state(a) != state(b)) return state(a) < state(b);
    // Bitwise float keys also give NaNs a consistent ordering.
    const float lhs[] = {a.alphaReference, a.rasterizer.DepthBiasClamp, a.rasterizer.SlopeScaledDepthBias};
    const float rhs[] = {b.alphaReference, b.rasterizer.DepthBiasClamp, b.rasterizer.SlopeScaledDepthBias};
    if (int cmp = std::memcmp(lhs, rhs, sizeof(lhs))) return cmp < 0;
    const auto blend = [](const D3D11_RENDER_TARGET_BLEND_DESC& t) {
        return std::tie(t.BlendEnable, t.SrcBlend, t.DestBlend, t.BlendOp,
            t.SrcBlendAlpha, t.DestBlendAlpha, t.BlendOpAlpha, t.RenderTargetWriteMask);
    };
    for (size_t i = 0; i < ARRAYSIZE(a.blend.RenderTarget); ++i)
    {
        auto x = blend(a.blend.RenderTarget[i]), y = blend(b.blend.RenderTarget[i]);
        if (x != y) return x < y;
    }
    return false;
}

void MaterialPipeline::ClearSnapshots()
{
    m_queue.Invalidate();
    m_passes.clear();
    m_snapshots.clear();
    m_uniqueSnapshots.clear();
}

const MaterialPass* MaterialPipeline::GetSnapshot(StateSnapshot_t id) const
{
    return id >= 0 && static_cast<size_t>(id) < m_snapshots.size() ? m_snapshots[id] : nullptr;
}

HRESULT MaterialPipeline::TakeSnapshot(const MaterialPass& material, StateSnapshot_t& id)
try
{
    id = -1;
    // Depth/stencil-only Source passes may intentionally omit a pixel shader.
    if (material.vertexShader.empty())
        return E_INVALIDARG;

    auto it = m_uniqueSnapshots.lower_bound(material);
    if (it != m_uniqueSnapshots.end() && !SnapshotLess{}(material, it->first))
    {
        id = it->second;
        return S_OK;
    }
    if (m_snapshots.size() > static_cast<size_t>(std::numeric_limits<StateSnapshot_t>::max()))
        return E_OUTOFMEMORY;
    // Allocate the index before insertion so a failed allocation leaves no orphan ID.
    if (m_snapshots.size() == m_snapshots.capacity())
        m_snapshots.reserve(std::max<size_t>(64, 2 * m_snapshots.size()));
    it = m_uniqueSnapshots.emplace_hint(it, material, static_cast<StateSnapshot_t>(m_snapshots.size()));
    m_snapshots.push_back(&it->first);
    id = it->second;
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

HRESULT MaterialPipeline::RenderPass(StateSnapshot_t id, int vertexCombo, int pixelCombo, const VertexLayout& layout,
    const IndexedMesh& mesh, const MaterialTextures& textures, ShaderAPITextureHandle_t colorTarget,
    ShaderAPITextureHandle_t depthTarget)
{
    return RenderWithState(id, vertexCombo, pixelCombo, layout, mesh, textures, colorTarget, depthTarget, {}, 0);
}

HRESULT MaterialPipeline::RenderWithState(StateSnapshot_t id, int vertexCombo, int pixelCombo, const VertexLayout& layout,
    const IndexedMesh& mesh, const MaterialTextures& textures, ShaderAPITextureHandle_t colorTarget,
    ShaderAPITextureHandle_t depthTarget, const DynamicPassState& state, UINT stencilReference, int contact)
try
{
    auto* hardware = m_device.GetDevice();
    auto* textureLibrary = m_device.GetTextures();
    if (!hardware || !textureLibrary)
        return E_UNEXPECTED;
    if (id < 0 || static_cast<size_t>(id) >= m_snapshots.size() || mesh.vertexStride != layout.Stride())
        return E_INVALIDARG;

    const auto& material = *m_snapshots[id];
#ifdef SCP_NATIVE_MATERIALS
    constexpr const ProbeBox* box = nullptr;
    contact = 0; // No injected shader specializations in the native passes.
#else
    const auto binding = ProbeBindingFor(material.pixelShader);
    const ProbeBox* box = binding.slot >= 0 && material.textures[binding.slot]
        ? textureLibrary->Probe(textures[binding.slot]) : nullptr;
    // c253..255 are outside the PS 3.0 application range. The draw queue snapshots them with b0.
    if (box) m_device.GetShaderConstants(true).SetFloat(253, box->data(), 3);
#endif
    const auto key = std::make_tuple(id, vertexCombo, pixelCombo, layout.Format(), mesh.color != nullptr, box != nullptr, contact, state);
    auto pass = m_passes.find(key);
    if (pass == m_passes.end())
    {
        DrawPass compiled;
        auto effective = material;
        state.Apply(effective);
        auto count = layout.ElementCount();
        const auto* elements = layout.Elements();
        std::array<D3D11_INPUT_ELEMENT_DESC, D3D11_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT> streams{};
        if (mesh.color)
        {
            if (count >= streams.size())
                return E_INVALIDARG;
            std::copy_n(elements, count, streams.begin());
            UINT i = 0;
            while (i < count && (streams[i].SemanticIndex != 1 || std::strcmp(streams[i].SemanticName, "COLOR")))
                ++i;
            streams[i] = {"COLOR", 1, DXGI_FORMAT_B8G8R8A8_UNORM, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
            count = std::max(count, i + 1);
            elements = streams.data();
        }
        HRESULT result;
        bool textured = state.ldrSky;
#ifdef SCP_NATIVE_MATERIALS
        textured |= material.vertexShader == "scp_textured_vs" && material.pixelShader == "scp_textured_ps";
        if (material.vertexShader == "scp_world_vs" && material.pixelShader == "scp_world_ps")
            result = compiled.Create(hardware, effective, {world_vs, sizeof(world_vs)},
                {world_ps, sizeof(world_ps)}, elements, count);
        else if (material.vertexShader == "scp_ui_vs" && material.pixelShader == "scp_shadow_ps")
            result = compiled.Create(hardware, effective, {ui_color_vs, sizeof(ui_color_vs)},
                {shadow_ps, sizeof(shadow_ps)}, elements, count);
        else if (material.vertexShader == "scp_model_vs" && material.pixelShader == "scp_model_ps" &&
                 (VertexFlags(layout.Format()) & VERTEX_NORMAL))
        {
            const bool packed = CompressionType(layout.Format()) == VERTEX_COMPRESSION_ON;
            // Native RenderPass supplies combo 1 only when the draw has a
            // Source bone palette plus the usual explicit weight/index stream.
            ShaderBytecode vertex;
            if (mesh.color && vertexCombo == 1)
                vertex = packed ? ShaderBytecode{model_packed_skin_baked_vs, sizeof(model_packed_skin_baked_vs)}
                                : ShaderBytecode{model_skin_baked_vs, sizeof(model_skin_baked_vs)};
            else if (mesh.color)
                vertex = packed ? ShaderBytecode{model_packed_baked_vs, sizeof(model_packed_baked_vs)}
                                : ShaderBytecode{model_baked_vs, sizeof(model_baked_vs)};
            else if (vertexCombo == 1)
                vertex = packed ? ShaderBytecode{model_packed_skin_vs, sizeof(model_packed_skin_vs)}
                                : ShaderBytecode{model_skin_vs, sizeof(model_skin_vs)};
            else
                vertex = packed ? ShaderBytecode{model_packed_vs, sizeof(model_packed_vs)}
                                : ShaderBytecode{model_vs, sizeof(model_vs)};
            result = compiled.Create(hardware, effective, vertex, {model_ps, sizeof(model_ps)}, elements, count);
        }
        else if ((material.vertexShader == "scp_ui_vs" && material.pixelShader == "scp_ui_ps") ||
                 (material.vertexShader == "scp_model_vs" && material.pixelShader == "scp_model_ps"))
        {
            const bool hasColor = (VertexFlags(layout.Format()) & VERTEX_COLOR) != 0;
            const ShaderBytecode vertex = hasColor ? ShaderBytecode{ui_color_vs, sizeof(ui_color_vs)}
                : ShaderBytecode{ui_vs, sizeof(ui_vs)};
            result = compiled.Create(hardware, effective, vertex, {ui_ps, sizeof(ui_ps)}, elements, count);
        }
        else
#endif
        if (textured)
            result = compiled.Create(hardware, effective, {SkyVS, sizeof(SkyVS)}, {SkyPS, sizeof(SkyPS)}, elements, count);
#ifdef SCP_NATIVE_MATERIALS
        else
            return E_NOTIMPL;
#else
        else
            result = compiled.CreateFromSource(hardware, effective, m_shaders, vertexCombo, pixelCombo, elements, count, box != nullptr, contact);
        if (contact && std::getenv("SCP_DX11_PROBE_TRACE"))
            std::fprintf(stderr,"Contact %s tc%d result %08lx\n",material.pixelShader.c_str(),contact,result);
        // Cache a stock pass for unsupported combinations. Never retry a
        // failed specialization on every draw of the same material.
        if (FAILED(result) && (contact || box))
            result = compiled.CreateFromSource(hardware, effective, m_shaders, vertexCombo, pixelCombo, elements, count);
        else compiled.contactActive = contact != 0;
#endif
        if (FAILED(result))
            return result;
        pass = m_passes.emplace(key, std::move(compiled)).first;
    }

    // Count logical submissions before command list caching and worker fan-out.
    auto &counts=m_device.stats;
    if(counts.enabled) {
        ++counts.draws;
        counts.switches+=(counts.color!=colorTarget)+(counts.depth!=depthTarget);
        counts.color=colorTarget; counts.depth=depthTarget;
        for(size_t i=0;i<textures.size();++i) {
            auto next=material.textures[i]?textures[i]:INVALID_SHADERAPI_TEXTURE_HANDLE;
            counts.switches+=counts.slots[i]!=next;
            counts.slots[i]=next;
        }
    }
    if (!pass->second.contactActive) contact = 0;
    const bool eligible = mesh.staticVertices && !mesh.color && !mesh.flex &&
        colorTarget == SHADER_RENDERTARGET_BACKBUFFER && depthTarget == SHADER_RENDERTARGET_DEPTHBUFFER &&
        !state.ldrSky && !state.stencil && !state.scissor && !state.depthEquals && state.depthOverride == -1 &&
        material.depth.DepthEnable && material.depth.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL &&
        !material.blend.RenderTarget[0].BlendEnable && !material.alphaTest && !material.pixelShader.empty();
    if (!contact && m_queue.Enabled(m_device))
        return m_queue.Draw(m_device, pass->second, mesh, material, textures, colorTarget, depthTarget,
            state.ldrSky, stencilReference, eligible);

    auto* context = m_device.GetContext();
    auto result = m_device.SetRenderTarget(colorTarget, depthTarget, state.ldrSky || material.srgbWrite);
    if (FAILED(result))
        return result;
    static const bool traceSamplers = std::getenv("SCP_DX11_STARTUP_TRACE") != nullptr;
    for (size_t slot = 0; slot < textures.size(); ++slot)
    {
        const auto handle = material.textures[slot] ? textures[slot] : INVALID_SHADERAPI_TEXTURE_HANDLE;
        result = textureLibrary->BindPixelTexture(context, static_cast<Sampler_t>(slot),
            handle, (state.ldrSky && slot == 0) || material.srgbTextures[slot], material.shadowTextures[slot]);
        if (traceSamplers && material.textures[slot])
            std::fprintf(stderr, "Sampler %zu: %lld (0x%08lx)\n", slot, static_cast<long long>(handle), result);
        if (FAILED(result))
            return result;
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    context->PSSetConstantBuffers(3,1,m_device.lightGrid.GetAddressOf());
    // ---> Chest-Software
    result = m_device.GetShaderConstants(false).Bind(context, false);
    if (SUCCEEDED(result))
        result = m_device.GetShaderConstants(true).Bind(context, true);
    if (FAILED(result))
        return result;
    if (!contact) return pass->second.DrawIndexed(context, mesh, stencilReference);

    // Additive lighting does not write depth. The depth plane may be sampled
    // while the read-only DSV still performs the normal hardware depth test.
    auto* target = material.srgbWrite ? m_device.SceneSRGB() : m_device.GetBackBufferView();
    auto* srv = m_device.GetSceneDepth();
    context->OMSetRenderTargets(1, &target, m_device.ReadOnlyDepth());
    context->PSSetShaderResources(16, 1, &srv);
    result = pass->second.DrawIndexed(context, mesh, stencilReference);
    srv = nullptr;
    context->PSSetShaderResources(16, 1, &srv);
    m_device.SetRenderTarget(colorTarget, depthTarget, material.srgbWrite);
    return result;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}
}
