// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <algorithm>
#include <limits>

#include "d3d11_device.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"

namespace scp::dx11
{
class HardwareConfig final : public IMaterialSystemHardwareConfig
{
public:
    explicit HardwareConfig(const Device& device) : m_device(device) {}

    void SetAdapterMemory(SIZE_T bytes)
    {
        m_videoMemory = static_cast<int>(std::min(bytes, static_cast<SIZE_T>(std::numeric_limits<int>::max())));
    }

    bool HasDestAlphaBuffer() const override { return true; }
    bool HasStencilBuffer() const override { return true; }
    int GetFrameBufferColorDepth() const override { return 32; }
    int GetSamplerCount() const override { return D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT; }
    bool HasSetDeviceGammaRamp() const override { return false; }
    bool SupportsCompressedTextures() const override
    {
        return SupportsFormat(DXGI_FORMAT_BC1_UNORM, D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE) &&
            SupportsFormat(DXGI_FORMAT_BC3_UNORM, D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE);
    }
    VertexCompressionType_t SupportsCompressedVertices() const override { return VERTEX_COMPRESSION_NONE; }
    bool SupportsNormalMapCompression() const override
    {
        return SupportsFormat(DXGI_FORMAT_BC5_UNORM, D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE);
    }
    bool SupportsVertexAndPixelShaders() const override { return true; }
    bool SupportsPixelShaders_1_4() const override { return true; }
    // Select unrolled light variants. DXUP cannot translate the vs_2_0 REP loop.
    bool SupportsStaticControlFlow() const override { return false; }
    bool SupportsPixelShaders_2_0() const override { return true; }
    bool SupportsVertexShaders_2_0() const override { return true; }
    int MaximumAnisotropicLevel() const override { return D3D11_REQ_MAXANISOTROPY; }
    int MaxTextureWidth() const override { return D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION; }
    int MaxTextureHeight() const override { return D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION; }
    int TextureMemorySize() const override { return m_videoMemory; }
    bool SupportsOverbright() const override { return true; }
    bool SupportsCubeMaps() const override { return true; }
    bool SupportsMipmappedCubemaps() const override { return true; }
    bool SupportsNonPow2Textures() const override { return true; }
    int GetTextureStageCount() const override { return 0; }
    int NumVertexShaderConstants() const override { return 256; }
    int NumPixelShaderConstants() const override { return 224; }
    int MaxNumLights() const override { return 2; }
    bool SupportsHardwareLighting() const override { return true; }
    int MaxBlendMatrices() const override { return 0; }
    int MaxBlendMatrixIndices() const override { return 0; }
    int MaxTextureAspectRatio() const override { return MaxTextureWidth(); }
    int MaxVertexShaderBlendMatrices() const override { return 53; }
    int MaxUserClipPlanes() const override { return 0; }
    bool UseFastClipping() const override { return false; }
    int GetDXSupportLevel() const override { return 95; }
    const char* GetShaderDLLName() const override { return nullptr; }
    bool ReadPixelsFromFrontBuffer() const override { return false; }
    bool PreferDynamicTextures() const override { return false; }
    bool SupportsHDR() const override { return GetHardwareHDRType() != HDR_TYPE_NONE; }
    bool HasProjectedBumpEnv() const override { return true; }
    bool SupportsSpheremapping() const override { return false; }
    bool NeedsAAClamp() const override { return false; }
    bool NeedsATICentroidHack() const override { return false; }
    bool SupportsColorOnSecondStream() const override { return true; }
    bool SupportsStaticPlusDynamicLighting() const override { return true; }
    bool PreferReducedFillrate() const override { return false; }
    int GetMaxDXSupportLevel() const override { return GetDXSupportLevel(); }
    bool SpecifiesFogColorInLinearSpace() const override { return true; }
    bool SupportsSRGB() const override
    {
        return SupportsFormat(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
            D3D11_FORMAT_SUPPORT_SHADER_SAMPLE | D3D11_FORMAT_SUPPORT_RENDER_TARGET);
    }
    bool FakeSRGBWrite() const override { return false; }
    bool CanDoSRGBReadFromRTs() const override { return SupportsSRGB(); }
    bool SupportsGLMixedSizeTargets() const override { return false; }
    bool IsAAEnabled() const override { return m_device.HasMSAA(); }
    int GetVertexTextureCount() const override { return 0; }
    int GetMaxVertexTextureDimension() const override { return 0; }
    int MaxTextureDepth() const override { return 1; }
    HDRType_t GetHDRType() const override { return m_hdrEnabled ? GetHardwareHDRType() : HDR_TYPE_NONE; }
    HDRType_t GetHardwareHDRType() const override
    {
        // Source integer HDR keeps the main scene on the backbuffer and
        // avoids the untranslated float framebuffer composition pass.
        return SupportsFormat(DXGI_FORMAT_R16G16B16A16_UNORM,
            D3D11_FORMAT_SUPPORT_SHADER_SAMPLE | D3D11_FORMAT_SUPPORT_RENDER_TARGET) ? HDR_TYPE_INTEGER : HDR_TYPE_NONE;
    }
    bool SupportsPixelShaders_2_b() const override { return true; }
    bool SupportsStreamOffset() const override { return m_allowStreamOffset; }
    int StencilBufferBits() const override { return 8; }
    int MaxViewports() const override { return D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE; }
    void OverrideStreamOffsetSupport(bool enabled, bool allow) override { m_allowStreamOffset = !enabled || allow; }
    // The translated shaders use sample (not sample_c). Select the Source
    // variant which compares the sampled depth explicitly (ATI_NOPCF).
    int GetShadowFilterMode() const override { return 1; }
    int NeedsShaderSRGBConversion() const override { return 0; }
    bool UsesSRGBCorrectBlending() const override { return true; }
    bool SupportsShaderModel_3_0() const override { return true; }
    bool HasFastVertexTextures() const override { return false; }
    int MaxHWMorphBatchCount() const override { return 0; }
    bool ActuallySupportsPixelShaders_2_b() const override { return SupportsPixelShaders_2_b(); }
    bool SupportsHDRMode(HDRType_t mode) const override
    {
        if (mode == HDR_TYPE_NONE)
            return true;
        if (mode != HDR_TYPE_INTEGER) return false; const auto format = DXGI_FORMAT_R16G16B16A16_UNORM;
        return SupportsFormat(format, D3D11_FORMAT_SUPPORT_SHADER_SAMPLE | D3D11_FORMAT_SUPPORT_RENDER_TARGET);
    }
    bool GetHDREnabled() const override { return GetHDRType() != HDR_TYPE_NONE; }
    void SetHDREnabled(bool enable) override { m_hdrEnabled = enable; }
    bool SupportsBorderColor() const override { return true; }
    bool SupportsFetch4() const override { return false; }
    bool CanStretchRectFromTextures() const override { return false; }

    // The retail x64 MaterialSystemHardwareConfig012 ABI adds this slot after the SDK interface.
    // It requests a hardware-specific material shader DLL in addition to the standard libraries.
    virtual const char* GetShaderDLLOverride() const { return nullptr; }

private:
    bool SupportsFormat(DXGI_FORMAT format, UINT required) const
    {
        auto* device = m_device.GetDevice();
        if (!device)
            return false;
        UINT support = 0;
        return SUCCEEDED(device->CheckFormatSupport(format, &support)) && (support & required) == required;
    }

    const Device& m_device;
    int m_videoMemory = 0;
    bool m_hdrEnabled = false;
    bool m_allowStreamOffset = true;
};
}
