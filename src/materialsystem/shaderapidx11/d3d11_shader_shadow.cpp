// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_shadow.h"

#include <algorithm>

namespace scp::dx11
{
namespace
{
template <typename T, size_t N>
T Lookup(const T (&table)[N], int index, T fallback)
{
    return index >= 0 && static_cast<size_t>(index) < N ? table[index] : fallback;
}

D3D11_BLEND ToBlend(ShaderBlendFactor_t value)
{
    static constexpr D3D11_BLEND factors[] = {
        D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_DEST_COLOR,
        D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA, D3D11_BLEND_SRC_ALPHA_SAT,
        D3D11_BLEND_SRC_COLOR, D3D11_BLEND_INV_SRC_COLOR
    };
    return Lookup(factors, value, D3D11_BLEND_ONE);
}

D3D11_BLEND ToAlphaBlend(D3D11_BLEND value)
{
    switch (value)
    {
    case D3D11_BLEND_SRC_COLOR: return D3D11_BLEND_SRC_ALPHA;
    case D3D11_BLEND_INV_SRC_COLOR: return D3D11_BLEND_INV_SRC_ALPHA;
    case D3D11_BLEND_DEST_COLOR: return D3D11_BLEND_DEST_ALPHA;
    case D3D11_BLEND_INV_DEST_COLOR: return D3D11_BLEND_INV_DEST_ALPHA;
    case D3D11_BLEND_SRC_ALPHA_SAT: return D3D11_BLEND_ONE;
    default: return value;
    }
}

D3D11_BLEND_OP ToBlendOp(ShaderBlendOp_t value)
{
    static constexpr D3D11_BLEND_OP operations[] = {
        D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_SUBTRACT, D3D11_BLEND_OP_REV_SUBTRACT,
        D3D11_BLEND_OP_MIN, D3D11_BLEND_OP_MAX
    };
    return Lookup(operations, value, D3D11_BLEND_OP_ADD);
}

void SetSamplerFlag(std::array<bool, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT>& flags, Sampler_t sampler, bool enabled)
{
    const auto index = static_cast<size_t>(sampler);
    if (index < flags.size())
        flags[index] = enabled;
}
}

void ShaderShadow::SetDefaultState()
{
    m_pass = {};
    m_sourceAlpha = D3D11_BLEND_ONE;
    m_destinationAlpha = D3D11_BLEND_ZERO;
    m_alphaOp = D3D11_BLEND_OP_ADD;

    auto& target = Target();
    target.SrcBlend = D3D11_BLEND_ONE;
    target.DestBlend = D3D11_BLEND_ZERO;
    target.BlendOp = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    UpdateAlphaBlend();

    auto& depth = m_pass.depth;
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    depth.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    depth.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    depth.FrontFace = depth.BackFace = {
        D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS
    };

    m_pass.rasterizer.FillMode = D3D11_FILL_SOLID;
    m_pass.rasterizer.CullMode = D3D11_CULL_BACK;
    m_pass.rasterizer.DepthClipEnable = TRUE;
#ifdef SCP_NATIVE_MATERIALS
    m_pass.rasterizer.MultisampleEnable = TRUE;
#endif
}

void ShaderShadow::DepthFunc(ShaderDepthFunc_t value)
{
    static constexpr D3D11_COMPARISON_FUNC functions[] = {
        D3D11_COMPARISON_NEVER, D3D11_COMPARISON_LESS, D3D11_COMPARISON_EQUAL, D3D11_COMPARISON_LESS_EQUAL,
        D3D11_COMPARISON_GREATER, D3D11_COMPARISON_NOT_EQUAL, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_ALWAYS
    };
    m_pass.depth.DepthFunc = Lookup(functions, value, D3D11_COMPARISON_LESS_EQUAL);
}

void ShaderShadow::EnableDepthWrites(bool enabled)
{
    m_pass.depth.DepthWriteMask = enabled ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
}

void ShaderShadow::EnableColorWrites(bool enabled)
{
    constexpr UINT8 color = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    auto& mask = Target().RenderTargetWriteMask;
    mask = enabled ? mask | color : mask & ~color;
}

void ShaderShadow::EnableAlphaWrites(bool enabled)
{
    constexpr UINT8 alpha = D3D11_COLOR_WRITE_ENABLE_ALPHA;
    auto& mask = Target().RenderTargetWriteMask;
    mask = enabled ? mask | alpha : mask & ~alpha;
}

void ShaderShadow::BlendFunc(ShaderBlendFactor_t source, ShaderBlendFactor_t destination)
{
    Target().SrcBlend = ToBlend(source);
    Target().DestBlend = ToBlend(destination);
    UpdateAlphaBlend();
}

void ShaderShadow::AlphaFunc(ShaderAlphaFunc_t function, float reference)
{
    m_pass.alphaFunction = function;
    m_pass.alphaReference = std::clamp(reference, 0.0f, 1.0f);
}

void ShaderShadow::PolyMode(ShaderPolyModeFace_t face, ShaderPolyMode_t mode)
{
    // D3D11 has one polygon fill mode for both faces and no point polygon mode.
    m_pass.fixedFunction |= face != SHADER_POLYMODEFACE_FRONT_AND_BACK || mode == SHADER_POLYMODE_POINT;
    m_pass.rasterizer.FillMode = mode == SHADER_POLYMODE_LINE ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
}

void ShaderShadow::EnableCulling(bool enabled)
{
    m_pass.rasterizer.CullMode = enabled ? D3D11_CULL_BACK : D3D11_CULL_NONE;
}

void ShaderShadow::VertexShaderVertexFormat(unsigned int flags, int count, int* dimensions, int userData)
{
    m_pass.vertexFlags = flags;
    m_pass.textureCoordinates = std::clamp(count, 0, static_cast<int>(m_pass.textureDimensions.size()));
    m_pass.userDataSize = userData;
    m_pass.textureDimensions.fill(0);
    for (int i = 0; i < m_pass.textureCoordinates; ++i)
        m_pass.textureDimensions[i] = dimensions ? dimensions[i] : 2;
}

void ShaderShadow::SetVertexShader(const char* name, int combo)
{
    m_pass.vertexShader = name ? name : "";
    m_pass.vertexCombo = combo;
}

void ShaderShadow::SetPixelShader(const char* name, int combo)
{
    m_pass.pixelShader = name ? name : "";
    m_pass.pixelCombo = combo;
}

void ShaderShadow::EnableSRGBRead(Sampler_t sampler, bool enabled)
{
    SetSamplerFlag(m_pass.srgbTextures, sampler, enabled);
}

void ShaderShadow::EnableTexture(Sampler_t sampler, bool enabled)
{
    SetSamplerFlag(m_pass.textures, sampler, enabled);
}

void ShaderShadow::SetShadowDepthFiltering(Sampler_t sampler)
{
    SetSamplerFlag(m_pass.shadowTextures, sampler, true);
}

void ShaderShadow::EnableBlendingSeparateAlpha(bool enabled)
{
    m_pass.separateAlpha = enabled;
    UpdateAlphaBlend();
}

void ShaderShadow::BlendFuncSeparateAlpha(ShaderBlendFactor_t source, ShaderBlendFactor_t destination)
{
    m_sourceAlpha = ToAlphaBlend(ToBlend(source));
    m_destinationAlpha = ToAlphaBlend(ToBlend(destination));
    UpdateAlphaBlend();
}

void ShaderShadow::BlendOp(ShaderBlendOp_t op)
{
    Target().BlendOp = ToBlendOp(op);
    UpdateAlphaBlend();
}

void ShaderShadow::BlendOpSeparateAlpha(ShaderBlendOp_t op)
{
    m_alphaOp = ToBlendOp(op);
    UpdateAlphaBlend();
}

void ShaderShadow::UpdateAlphaBlend()
{
    auto& target = Target();
    target.SrcBlendAlpha = m_pass.separateAlpha ? m_sourceAlpha : ToAlphaBlend(target.SrcBlend);
    target.DestBlendAlpha = m_pass.separateAlpha ? m_destinationAlpha : ToAlphaBlend(target.DestBlend);
    target.BlendOpAlpha = m_pass.separateAlpha ? m_alphaOp : target.BlendOp;
}
}
