// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"

namespace scp::dx11
{
// These ABI slots remain callable during integration tests. GPU operations report missing support.
void ShaderAPI::SetTextureTransformDimension( TextureStage_t textureStage, int dimension, bool projected )
{
    Unsupported("SetTextureTransformDimension");
}

void ShaderAPI::DisableTextureTransform( TextureStage_t textureStage )
{
    Unsupported("DisableTextureTransform");
}

void ShaderAPI::SetBumpEnvMatrix( TextureStage_t textureStage, float m00, float m01, float m10, float m11 )
{
    Unsupported("SetBumpEnvMatrix");
}

CMeshBuilder* ShaderAPI::GetVertexModifyBuilder()
{
    // Regular indexed draws have no temporary vertices to modify.
    return nullptr;
}

void ShaderAPI::ClearStencilBufferRectangle( int xmin, int ymin, int xmax, int ymax,int value)
{
    Unsupported("ClearStencilBufferRectangle");
}

void ShaderAPI::BindStandardVertexTexture( VertexTextureSampler_t sampler, StandardTextureId_t id )
{
    Unsupported("BindStandardVertexTexture");
}

void ShaderAPI::PushDeformation( DeformationBase_t const *Deformation )
{
    Unsupported("PushDeformation");
}

void ShaderAPI::PopDeformation( )
{
    Unsupported("PopDeformation");
}

int ShaderAPI::GetNumActiveDeformations() const
{
    return 0;
}

int ShaderAPI::GetPackedDeformationInformation( int nMaskOfUnderstoodDeformations, float *pConstantValuesOut, int nBufferSize, int nMaximumDeformations, int *pNumDefsOut ) const
{
    if (pNumDefsOut)
        *pNumDefsOut = 0;
    return 0;
}

void ShaderAPI::ShadeMode( ShaderShadeMode_t mode )
{
    if (mode == SHADER_FLAT)
        Unsupported("ShadeMode, flat shading");
}

void ShaderAPI::SetHeightClipZ( float z )
{
    Unsupported("SetHeightClipZ");
}

void ShaderAPI::SetHeightClipMode( enum MaterialHeightClipMode_t heightClipMode )
{
    Unsupported("SetHeightClipMode");
}

void ShaderAPI::SetClipPlane( int index, const float *pPlane )
{
    Unsupported("SetClipPlane");
}

void ShaderAPI::EnableClipPlane( int index, bool bEnable )
{
    Unsupported("EnableClipPlane");
}

int ShaderAPI::SelectionMode( bool selectionMode )
{
    return 0;
}

void ShaderAPI::SelectionBuffer( unsigned int* pBuffer, int size )
{
    Unsupported("SelectionBuffer");
}

void ShaderAPI::ClearSelectionNames( )
{
    Unsupported("ClearSelectionNames");
}

void ShaderAPI::LoadSelectionName( int name )
{
    Unsupported("LoadSelectionName");
}

void ShaderAPI::PushSelectionName( int name )
{
    Unsupported("PushSelectionName");
}

void ShaderAPI::PopSelectionName()
{
    Unsupported("PopSelectionName");
}

void ShaderAPI::ClearVertexAndPixelShaderRefCounts()
{
    Unsupported("ClearVertexAndPixelShaderRefCounts");
}

void ShaderAPI::EnableUserClipTransformOverride( bool bEnable )
{
    Unsupported("EnableUserClipTransformOverride");
}

void ShaderAPI::UserClipTransform( const VMatrix &worldToView )
{
    Unsupported("UserClipTransform");
}

void ShaderAPI::SetFastClipPlane( const float *pPlane )
{
    Unsupported("SetFastClipPlane");
}

void ShaderAPI::EnableFastClip( bool bEnable )
{
    Unsupported("EnableFastClip");
}

IMesh *ShaderAPI::GetFlexMesh()
{
    if (!m_flexMesh)
        m_flexMesh = std::make_unique<SourceMesh>(*this, VERTEX_POSITION | VERTEX_NORMAL, nullptr, true);
    return m_flexMesh.get();
}

void ShaderAPI::PerformFullScreenStencilOperation()
{
    Unsupported("PerformFullScreenStencilOperation");
}

void ShaderAPI::SetLinearToGammaConversionTextures( ShaderAPITextureHandle_t hSRGBWriteEnabledTexture, ShaderAPITextureHandle_t hIdentityTexture )
{
    Unsupported("SetLinearToGammaConversionTextures");
}

void ShaderAPI::BindVertexTexture( VertexTextureSampler_t nSampler, ShaderAPITextureHandle_t textureHandle )
{
    Unsupported("BindVertexTexture");
}

void ShaderAPI::EnableHWMorphing( bool bEnable )
{
    Unsupported("EnableHWMorphing");
}

void ShaderAPI::SetFlexWeights( int nFirstWeight, int nCount, const MorphWeight_t* pWeights )
{
    Unsupported("SetFlexWeights");
}

float ShaderAPI::Knob( char *knobname, float *setvalue)
{
    return setvalue ? *setvalue : 0.0f;
}

void ShaderAPI::LockRect( void** pOutBits, int* pOutPitch, ShaderAPITextureHandle_t texHandle, int mipmap, int x, int y, int w, int h, bool bWrite, bool bRead )
{
    if (pOutBits)
        *pOutBits = nullptr;
    if (pOutPitch)
        *pOutPitch = 0;
}

void ShaderAPI::UnlockRect( ShaderAPITextureHandle_t texHandle, int mipmap )
{
    Unsupported("UnlockRect");
}
}

