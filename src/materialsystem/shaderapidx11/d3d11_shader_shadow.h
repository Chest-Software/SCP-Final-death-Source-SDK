// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <string>

#include <d3d11.h>
#include "shaderapi/ishadershadow.h"

namespace scp::dx11
{
struct MaterialPass
{
    D3D11_BLEND_DESC blend{};
    D3D11_DEPTH_STENCIL_DESC depth{};
    D3D11_RASTERIZER_DESC rasterizer{};
    std::string vertexShader;
    std::string pixelShader;
    int vertexCombo = 0;
    int pixelCombo = 0;
    unsigned int vertexFlags = 0;
    int textureCoordinates = 0;
    int userDataSize = 0;
    std::array<int, 8> textureDimensions{};
    std::array<bool, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> textures{};
    std::array<bool, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> srgbTextures{};
    std::array<bool, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> shadowTextures{};
    ShaderAlphaFunc_t alphaFunction = SHADER_ALPHAFUNC_ALWAYS;
    float alphaReference = 0.0f;
    PolygonOffsetMode_t polygonOffset = SHADER_POLYOFFSET_DISABLE;
    ShaderFogMode_t fog = SHADER_FOGMODE_DISABLED;
    MorphFormat_t morphFormat = 0;
    bool srgbWrite = false;
    bool alphaTest = false;
    bool separateAlpha = false;
    bool vertexBlend = false;
    bool noFogGammaCorrection = false;
    bool fixedFunction = false;
};

class ShaderShadow final : public IShaderShadow
{
public:
    ShaderShadow() { SetDefaultState(); }
    const MaterialPass& GetPass() const { return m_pass; }

    void SetDefaultState() override;
    void DepthFunc(ShaderDepthFunc_t function) override;
    void EnableDepthWrites(bool enabled) override;
    void EnableDepthTest(bool enabled) override { m_pass.depth.DepthEnable = enabled; }
    void EnablePolyOffset(PolygonOffsetMode_t mode) override { m_pass.polygonOffset = mode; }

    // The Source interface retains these slots. Stencil is driven by the dynamic API.
    void EnableStencil(bool) override {}
    void StencilFunc(ShaderStencilFunc_t) override {}
    void StencilPassOp(ShaderStencilOp_t) override {}
    void StencilFailOp(ShaderStencilOp_t) override {}
    void StencilDepthFailOp(ShaderStencilOp_t) override {}
    void StencilReference(int) override {}
    void StencilMask(int) override {}
    void StencilWriteMask(int) override {}

    void EnableColorWrites(bool enabled) override;
    void EnableAlphaWrites(bool enabled) override;
    void EnableBlending(bool enabled) override { Target().BlendEnable = enabled; }
    void BlendFunc(ShaderBlendFactor_t source, ShaderBlendFactor_t destination) override;
    void EnableAlphaTest(bool enabled) override { m_pass.alphaTest = enabled; }
    void AlphaFunc(ShaderAlphaFunc_t function, float reference) override;
    void PolyMode(ShaderPolyModeFace_t face, ShaderPolyMode_t mode) override;
    void EnableCulling(bool enabled) override;
    void EnableConstantColor(bool enabled) override { m_pass.fixedFunction |= enabled; }

    void VertexShaderVertexFormat(unsigned int flags, int count, int* dimensions, int userData) override;
    void SetVertexShader(const char* name, int combo) override;
    void SetPixelShader(const char* name, int combo) override;

    void EnableLighting(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void EnableSpecular(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void EnableSRGBWrite(bool enabled) override { m_pass.srgbWrite = enabled; }
    void EnableSRGBRead(Sampler_t sampler, bool enabled) override;
    void EnableVertexBlend(bool enabled) override { m_pass.vertexBlend = enabled; }
    void OverbrightValue(TextureStage_t, float value) override { m_pass.fixedFunction |= value != 1.0f; }
    void EnableTexture(Sampler_t sampler, bool enabled) override;
    void EnableTexGen(TextureStage_t, bool enabled) override { m_pass.fixedFunction |= enabled; }
    void TexGen(TextureStage_t, ShaderTexGenParam_t) override { m_pass.fixedFunction = true; }
    void EnableCustomPixelPipe(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void CustomTextureStages(int count) override { m_pass.fixedFunction |= count != 0; }
    void CustomTextureOperation(TextureStage_t, ShaderTexChannel_t, ShaderTexOp_t op, ShaderTexArg_t, ShaderTexArg_t) override
    {
        m_pass.fixedFunction |= op != SHADER_TEXOP_DISABLE;
    }
    void DrawFlags(unsigned int flags) override { m_pass.vertexFlags = flags; }
    void EnableAlphaPipe(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void EnableConstantAlpha(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void EnableVertexAlpha(bool enabled) override { m_pass.fixedFunction |= enabled; }
    void EnableTextureAlpha(TextureStage_t, bool enabled) override { m_pass.fixedFunction |= enabled; }

    void EnableBlendingSeparateAlpha(bool enabled) override;
    void BlendFuncSeparateAlpha(ShaderBlendFactor_t source, ShaderBlendFactor_t destination) override;
    void FogMode(ShaderFogMode_t mode) override { m_pass.fog = mode; }
    void SetDiffuseMaterialSource(ShaderMaterialSource_t source) override
    {
        m_pass.fixedFunction |= source != SHADER_MATERIALSOURCE_MATERIAL;
    }
    void SetMorphFormat(MorphFormat_t flags) override { m_pass.morphFormat = flags; }
    void DisableFogGammaCorrection(bool disabled) override { m_pass.noFogGammaCorrection = disabled; }
    void EnableAlphaToCoverage(bool enabled) override { m_pass.blend.AlphaToCoverageEnable = enabled; }
    void SetShadowDepthFiltering(Sampler_t sampler) override;
    void BlendOp(ShaderBlendOp_t op) override;
    void BlendOpSeparateAlpha(ShaderBlendOp_t op) override;

private:
    D3D11_RENDER_TARGET_BLEND_DESC& Target() { return m_pass.blend.RenderTarget[0]; }
    void UpdateAlphaBlend();

    MaterialPass m_pass;
    D3D11_BLEND m_sourceAlpha = D3D11_BLEND_ONE;
    D3D11_BLEND m_destinationAlpha = D3D11_BLEND_ZERO;
    D3D11_BLEND_OP m_alphaOp = D3D11_BLEND_OP_ADD;
};
}
