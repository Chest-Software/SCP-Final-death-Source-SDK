// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"

#include <cmath>
#include <d3d11_1.h>

namespace scp::dx11
{
namespace
{
D3D11_STENCIL_OP ToOp(StencilOperation_t op)
{
    return op >= STENCILOPERATION_KEEP && op <= STENCILOPERATION_DECR ?
        static_cast<D3D11_STENCIL_OP>(op) : D3D11_STENCIL_OP_KEEP;
}

Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> Annotation(ID3D11DeviceContext* context)
{
    Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> annotation;
    if (context)
        context->QueryInterface(IID_PPV_ARGS(annotation.GetAddressOf()));
    return annotation;
}
}

void ShaderAPI::SetStencilEnable(bool enabled) { m_dynamicPass.stencil = enabled; }
void ShaderAPI::SetStencilFailOperation(StencilOperation_t op) { m_dynamicPass.stencilFail = ToOp(op); }
void ShaderAPI::SetStencilZFailOperation(StencilOperation_t op) { m_dynamicPass.depthFail = ToOp(op); }
void ShaderAPI::SetStencilPassOperation(StencilOperation_t op) { m_dynamicPass.stencilPass = ToOp(op); }
void ShaderAPI::SetStencilCompareFunction(StencilComparisonFunction_t cmp)
{
    if (cmp >= STENCILCOMPARISONFUNCTION_NEVER && cmp <= STENCILCOMPARISONFUNCTION_ALWAYS)
        m_dynamicPass.stencilCompare = static_cast<D3D11_COMPARISON_FUNC>(cmp);
}
void ShaderAPI::SetStencilReferenceValue(int value) { m_stencilReference = static_cast<UINT8>(value); }
void ShaderAPI::SetStencilTestMask(uint32 value) { m_dynamicPass.stencilRead = static_cast<UINT8>(value); }
void ShaderAPI::SetStencilWriteMask(uint32 value) { m_dynamicPass.stencilWrite = static_cast<UINT8>(value); }

void ShaderAPI::CullMode(MaterialCullMode_t mode) { m_dynamicPass.frontCCW = mode == MATERIAL_CULLMODE_CW; }
void ShaderAPI::ForceDepthFuncEquals(bool enabled) { m_dynamicPass.depthEquals = enabled; }
void ShaderAPI::OverrideDepthEnable(bool override, bool enabled) { m_dynamicPass.depthOverride = override ? enabled : -1; }
void ShaderAPI::OverrideAlphaWriteEnable(bool override, bool enabled) { m_dynamicPass.alphaWrite = override ? enabled : -1; }
void ShaderAPI::OverrideColorWriteEnable(bool override, bool enabled) { m_dynamicPass.colorWrite = override ? enabled : -1; }
void ShaderAPI::EnableAlphaToCoverage() { m_dynamicPass.alphaToCoverage = true; }
void ShaderAPI::DisableAlphaToCoverage() { m_dynamicPass.alphaToCoverage = false; }
void ShaderAPI::SetShadowDepthBiasFactors(float slope, float bias)
{
    if (std::isfinite(bias) && std::isfinite(slope))
    {
        m_dynamicPass.bias = bias;
        m_dynamicPass.slopeBias = slope;
    }
}

void ShaderAPI::SetScissorRect(int left, int top, int right, int bottom, bool enabled)
{
    m_dynamicPass.scissor = enabled && right >= left && bottom >= top;
    if (auto* context = m_device.GetContext(); context && m_dynamicPass.scissor)
    {
        const D3D11_RECT rect{left, top, right, bottom};
        context->RSSetScissorRects(1, &rect);
    }
}

void ShaderAPI::BeginPIXEvent(unsigned long, const char* name)
{
    wchar_t marker[256];
    if (name && MultiByteToWideChar(CP_UTF8, 0, name, -1, marker, ARRAYSIZE(marker)))
        if (auto annotation = Annotation(m_device.GetContext()))
            annotation->BeginEvent(marker);
}
void ShaderAPI::EndPIXEvent()
{
    if (auto annotation = Annotation(m_device.GetContext()))
        annotation->EndEvent();
}
void ShaderAPI::SetPIXMarker(unsigned long, const char* name)
{
    wchar_t marker[256];
    if (name && MultiByteToWideChar(CP_UTF8, 0, name, -1, marker, ARRAYSIZE(marker)))
        if (auto annotation = Annotation(m_device.GetContext()))
            annotation->SetMarker(marker);
}
void ShaderAPI::SyncToken(const char* token) { SetPIXMarker(0, token); }

void ShaderAPI::GetCurrentColorCorrection(ShaderColorCorrectionInfo_t* info)
{
    if (info)
    {
        if (m_util)
            m_util->GetCurrentColorCorrection(info);
        else
            *info = {};
    }
}

void ShaderAPI::EnableBuffer2FramesAhead(bool) {} // This entry point controls the Xbox 360 presentation queue.
void ShaderAPI::InvalidateDelayedShaderConstants() {} // DX11 constant registers are updated before every draw.
void ShaderAPI::MarkUnusedVertexFields(unsigned int, int, bool*) {} // A hint for the legacy input-layout validator.
}
