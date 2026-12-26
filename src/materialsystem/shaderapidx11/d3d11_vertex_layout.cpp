// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_vertex_layout.h"

namespace scp::dx11
{
namespace
{
constexpr UINT Missing = UINT_MAX;
constexpr DXGI_FORMAT FloatFormat[] = {
    DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT,
    DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT
};
}

void VertexLayout::Add(Field field, const char* semantic, UINT semanticIndex, DXGI_FORMAT format, UINT bytes)
{
    m_offsets[field] = m_stride;
    m_elements[m_count++] = {semantic, semanticIndex, format, 0, m_stride, D3D11_INPUT_PER_VERTEX_DATA, 0};
    m_stride += bytes;
}

HRESULT VertexLayout::Create(VertexFormat_t format)
{
    const int flags = VertexFlags(format);
    const int bones = NumBoneWeights(format);
    const int userData = UserDataSize(format);
    const bool compressed = CompressionType(format) == VERTEX_COMPRESSION_ON;
    const bool wrinkle = (flags & VERTEX_WRINKLE) != 0;
    if (bones > 4 || userData > 4 || (wrinkle && !(flags & VERTEX_POSITION)))
        return E_INVALIDARG;
    if ((compressed && (bones > 2 || (userData == 4 && !(flags & VERTEX_NORMAL)))) ||
        ((flags & VERTEX_TANGENT_S) && userData))
        return E_NOTIMPL;
    for (int index = 0; index < VERTEX_MAX_TEXTURE_COORDINATES; ++index)
        if (TexCoordSize(index, format) > 4)
            return E_INVALIDARG;

    VertexLayout candidate;
    candidate.m_offsets.fill(Missing);
    candidate.m_format = format;
    if (flags & VERTEX_POSITION)
    {
        candidate.Add(Position, "POSITION", 0, FloatFormat[wrinkle ? 4 : 3], wrinkle ? 16 : 12);
        if (wrinkle)
            candidate.m_offsets[Wrinkle] = candidate.m_offsets[Position] + 3 * sizeof(float);
    }
    if (bones)
        candidate.Add(BoneWeights, "BLENDWEIGHT", 0, compressed ? DXGI_FORMAT_R16G16_SINT : FloatFormat[bones],
            compressed ? 4 : bones * sizeof(float));
    if (flags & VERTEX_BONE_INDEX)
        // Source vertex shaders unpack D3DCOLORtoUBYTE4(.zyx * 255).
        candidate.Add(BoneIndices, "BLENDINDICES", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 4);
    if (flags & VERTEX_NORMAL)
        candidate.Add(Normal, "NORMAL", 0, compressed ? DXGI_FORMAT_R8G8B8A8_UINT : FloatFormat[3], compressed ? 4 : 12);
    if (flags & VERTEX_COLOR)
        candidate.Add(Color, "COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 4);
    if (flags & VERTEX_SPECULAR)
        candidate.Add(Specular, "COLOR", 1, DXGI_FORMAT_B8G8R8A8_UNORM, 4);

    for (int index = 0; index < VERTEX_MAX_TEXTURE_COORDINATES; ++index)
    {
        const int dimensions = TexCoordSize(index, format);
        if (dimensions)
            candidate.Add(static_cast<Field>(TexCoord + index), "TEXCOORD", index, FloatFormat[dimensions], dimensions * sizeof(float));
    }
    if (flags & VERTEX_TANGENT_S)
        candidate.Add(TangentS, "TANGENT", 0, FloatFormat[3], 12);
    if (flags & VERTEX_TANGENT_T)
        candidate.Add(TangentT, "BINORMAL", 0, FloatFormat[3], 12);
    if (userData && !(compressed && userData == 4))
        candidate.Add(UserData, "TANGENT", 0, FloatFormat[userData], userData * sizeof(float));
    if (!candidate.m_stride)
        return E_INVALIDARG;
    *this = candidate;
    return S_OK;
}

void VertexLayout::Describe(void* data, UINT firstVertex, VertexDesc_t& desc)
{
    desc = {};
    auto* base = static_cast<unsigned char*>(data) + firstVertex * m_stride;
    const auto pointer = [&](Field field, int& stride) {
        if (m_offsets[field] == Missing)
            return reinterpret_cast<unsigned char*>(m_unused.data());
        stride = m_stride;
        return base + m_offsets[field];
    };

    desc.m_pPosition = reinterpret_cast<float*>(pointer(Position, desc.m_VertexSize_Position));
    desc.m_pWrinkle = reinterpret_cast<float*>(pointer(Wrinkle, desc.m_VertexSize_Wrinkle));
    desc.m_pBoneWeight = reinterpret_cast<float*>(pointer(BoneWeights, desc.m_VertexSize_BoneWeight));
    desc.m_pBoneMatrixIndex = reinterpret_cast<decltype(desc.m_pBoneMatrixIndex)>(pointer(BoneIndices, desc.m_VertexSize_BoneMatrixIndex));
    desc.m_pNormal = reinterpret_cast<float*>(pointer(Normal, desc.m_VertexSize_Normal));
    desc.m_pColor = pointer(Color, desc.m_VertexSize_Color);
    desc.m_pSpecular = pointer(Specular, desc.m_VertexSize_Specular);
    for (int index = 0; index < VERTEX_MAX_TEXTURE_COORDINATES; ++index)
        desc.m_pTexCoord[index] = reinterpret_cast<float*>(pointer(static_cast<Field>(TexCoord + index), desc.m_VertexSize_TexCoord[index]));
    desc.m_pTangentS = reinterpret_cast<float*>(pointer(TangentS, desc.m_VertexSize_TangentS));
    desc.m_pTangentT = reinterpret_cast<float*>(pointer(TangentT, desc.m_VertexSize_TangentT));
    desc.m_pUserData = reinterpret_cast<float*>(pointer(UserData, desc.m_VertexSize_UserData));
    desc.m_ActualVertexSize = m_stride;
    desc.m_CompressionType = CompressionType(m_format);
    desc.m_NumBoneWeights = NumBoneWeights(m_format);
    desc.m_nFirstVertex = firstVertex;
    desc.m_nOffset = firstVertex * m_stride;
}
}
