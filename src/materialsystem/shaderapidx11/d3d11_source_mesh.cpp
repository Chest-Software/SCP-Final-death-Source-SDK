// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_source_mesh.h"
#include "d3d11_shader_api.h"
#include "d3d11_failure_log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace scp::dx11
{
static bool StartupTraceEnabled()
{
    static const bool enabled = std::getenv("SCP_DX11_STARTUP_TRACE") != nullptr;
    return enabled;
}

SourceMesh::SourceMesh(ShaderAPI& api, VertexFormat_t format, IMaterial* material, bool dynamic)
    : m_api(api), m_format(format), m_material(material), m_dynamic(dynamic)
{
}

void SourceMesh::Reuse(VertexFormat_t format, IMaterial* material, SourceMesh* vertices, SourceMesh* indices)
{
    m_format = format;
    m_material = material;
    m_vertexOverride = vertices;
    m_indexOverride = indices;
    m_color = m_flex = nullptr;
    m_vertexCount = m_indexCount = 0;
}

int SourceMesh::VertexCount() const { return m_vertexOverride ? m_vertexOverride->m_vertexCount : m_vertexCount; }
int SourceMesh::IndexCount() const { return m_indexOverride ? m_indexOverride->m_indexCount : m_indexCount; }
int SourceMesh::GetRoomRemaining() const
{
    return std::min(m_vertices.GetRoomRemaining(), m_indices.GetRoomRemaining());
}

void SourceMesh::BeginCastBuffer(VertexFormat_t format)
{
    if (m_dynamic)
        m_format = format;
}
void SourceMesh::BeginCastBuffer(MaterialIndexFormat_t format)
{
    if (m_dynamic && format == IndexFormat())
        m_indices.BeginCastBuffer(format);
}
void SourceMesh::EndCastBuffer() {}

bool SourceMesh::Lock(int count, bool append, VertexDesc_t& desc)
{
    desc = {};
    if (m_vertexOverride || count <= 0 || count > 65535)
        return false;
    if (m_vertices.GetVertexFormat() != m_format || count > m_vertices.VertexCount())
    {
        if (append)
            return false;
        const auto hr = m_vertices.Create(m_api.NativeDevice(), m_format, m_dynamic ? std::max(8192, count) : count, m_dynamic);
        if (FAILED(hr))
        {
            char detail[112];
            std::snprintf(detail,sizeof(detail),"format=%llx count=%d dynamic=%d",
                static_cast<unsigned long long>(m_format),count,m_dynamic);
            ReportRendererFailure("SourceMesh vertex creation",hr,detail);
            return false;
        }
    }
    if (!m_vertices.Lock(count, append, desc))
        return false;
    m_appendVertices = append;
    m_specularLockCount = !m_dynamic && !append && m_format == VERTEX_SPECULAR ? count : 0;
    return true;
}

bool SourceMesh::Lock(int count, bool append, IndexDesc_t& desc)
{
    desc = {};
    if (m_indexOverride || count <= 0)
        return false;
    if (count > m_indices.IndexCount())
    {
        if (append)
            return false;
        const auto hr=m_indices.Create(m_api.NativeDevice(), IndexFormat(),
            m_dynamic ? std::max(static_cast<int>(INDEX_BUFFER_SIZE), count) : count, m_dynamic);
        if (FAILED(hr))
        {
            ReportRendererFailure("SourceMesh index creation",hr);
            return false;
        }
    }
    m_appendIndices = append;
    return m_indices.Lock(count, append, desc);
}

void SourceMesh::Unlock(int count, VertexDesc_t& desc)
{
    if (desc.m_pPosition && count >= 0)
    {
        // The studio VHV loader copies straight into a static COLOR1-only
        // stream without advancing its mesh builder, so the unlock count
        // is zero even for a filled buffer. Use the actual locked span,
        // never the allocation capacity or the main vertex mesh size.
        if (!count && m_specularLockCount)
            count = m_specularLockCount;
        m_specularLockCount = 0;
        m_vertices.Unlock(count, desc);
        m_vertexCount = (m_appendVertices ? m_vertexCount : 0) + count;
    }
}
void SourceMesh::Unlock(int count, IndexDesc_t& desc)
{
    if (desc.m_pIndices && count >= 0)
    {
        m_indices.Unlock(count, desc);
        m_indexCount = (m_appendIndices ? m_indexCount : 0) + count;
    }
}
void SourceMesh::ModifyBegin(bool readOnly, int first, int count, IndexDesc_t& desc)
{
    m_indices.ModifyBegin(readOnly, first, count, desc);
}
void SourceMesh::ModifyEnd(IndexDesc_t& desc) { m_indices.ModifyEnd(desc); }

void SourceMesh::LockMesh(int vertices, int indices, MeshDesc_t& desc)
{
    if (StartupTraceEnabled())
        std::fprintf(stderr, "LockMesh: %d %d\n", vertices, indices);
    desc = {};
    // The override's contents belong to its owner. An omitted index stream
    // (including the public -1 sentinel) likewise does not participate.
    const bool wantsVertex = vertices > 0 && !m_vertexOverride;
    const bool wantsIndex = indices > 0 && !m_indexOverride;
    if ((wantsVertex && m_vertices.Locked()) || (wantsIndex && m_indices.Locked()))
    {
        ReportRendererFailure("SourceMesh::LockMesh", DXGI_ERROR_INVALID_CALL, "requested stream already locked");
        return;
    }
    if (wantsVertex && !Lock(vertices, false, static_cast<VertexDesc_t&>(desc)))
    {
        ReportRendererFailure("SourceMesh::LockMesh vertices", E_FAIL, "vertex acquisition failed");
        return;
    }
    if (wantsIndex && !Lock(indices, false, static_cast<IndexDesc_t&>(desc)))
    {
        if (wantsVertex)
        {
            m_specularLockCount = 0;
            m_vertices.Unlock(0,static_cast<VertexDesc_t&>(desc));
        }
        desc = {};
        ReportRendererFailure("SourceMesh::LockMesh indices", E_FAIL, "index acquisition failed; no vertex lock retained");
    }
}
void SourceMesh::UnlockMesh(int vertices, int indices, MeshDesc_t& desc)
{
    Unlock(vertices, static_cast<VertexDesc_t&>(desc));
    Unlock(indices, static_cast<IndexDesc_t&>(desc));
}
void SourceMesh::ModifyBegin(int firstVertex, int vertices, int firstIndex, int indices, MeshDesc_t& desc)
{
    ModifyBeginEx(false, firstVertex, vertices, firstIndex, indices, desc);
}
void SourceMesh::ModifyBeginEx(bool readOnly, int firstVertex, int vertices, int firstIndex, int indices, MeshDesc_t& desc)
{
    desc = {};
    if (vertices > 0)
        m_vertexModify = m_vertices.Modify(firstVertex, vertices, readOnly, desc);
    if (indices > 0)
        ModifyBegin(readOnly, firstIndex, indices, static_cast<IndexDesc_t&>(desc));
}
void SourceMesh::ModifyEnd(MeshDesc_t& desc)
{
    if (m_vertexModify)
    {
        m_vertices.EndModify();
        // Source reserves a static color mesh with UnlockMesh(0, ...),
        // then fills subranges with ModifyBegin. Follow the buffer's
        // committed end, including any earlier writes beyond this range.
        m_vertexCount = m_vertices.VertexCount() - m_vertices.GetRoomRemaining();
        m_vertexModify = false;
    }
    if (desc.m_pIndices)
        ModifyEnd(static_cast<IndexDesc_t&>(desc));
}

void SourceMesh::SetPrimitiveType(MaterialPrimitiveType_t type)
{
    if (!m_api.Util() || m_api.Util()->OnSetPrimitiveType(this, type))
        m_primitive = type;
}
void SourceMesh::Draw(int first, int count)
{
    const bool drawNow = !m_api.Util() || m_api.Util()->OnDrawMesh(this, first, count);
    if (StartupTraceEnabled())
        std::fprintf(stderr, "Mesh::Draw: %d %d, vertices %d, indices %d, utility %p, callback %d\n",
            first, count, VertexCount(), IndexCount(), static_cast<void*>(m_api.Util()), drawNow);
    if (!drawNow)
        return;
    m_api.DrawMesh(*this, m_primitive, first < 0 ? 0 : first, count == 0 ? IndexCount() : count);
}
void SourceMesh::Draw(CPrimList* ranges, int count)
{
    if (m_api.Util() && !m_api.Util()->OnDrawMesh(this, ranges, count))
        return;
    for (int i = 0; ranges && i < count; ++i)
        m_api.DrawMesh(*this, m_primitive, ranges[i].m_FirstIndex, ranges[i].m_NumIndices);
}

void SourceMesh::SetColorMesh(IMesh* mesh, int offset)
{
    if (!m_api.Util() || m_api.Util()->OnSetColorMesh(this, mesh, offset))
    {
        m_color = offset >= 0 ? dynamic_cast<SourceMesh*>(mesh) : nullptr;
        m_colorOffset = m_color ? offset : 0;
    }
}
void SourceMesh::SetFlexMesh(IMesh* mesh, int offset)
{
    if (!m_api.Util() || m_api.Util()->OnSetFlexMesh(this, mesh, offset))
    {
        m_flex = offset >= 0 ? dynamic_cast<SourceMesh*>(mesh) : nullptr;
        m_flexOffset = m_flex ? offset : 0;
    }
}
void SourceMesh::DisableFlexMesh() { SetFlexMesh(nullptr, 0); }

void SourceMesh::CopyToMeshBuilder(int firstVertex, int vertices, int firstIndex, int indices, int indexOffset, CMeshBuilder& builder)
{
    const auto stride = m_vertices.Layout().Stride();
    if (stride != static_cast<UINT>(builder.VertexSize()))
        return;
    VertexDesc_t vertex{};
    if (vertices > 0 && m_vertices.Modify(firstVertex, vertices, true, vertex))
    {
        const auto* position = reinterpret_cast<const unsigned char*>(vertex.m_pPosition);
        auto* output = static_cast<unsigned char*>(builder.BaseVertexData());
        if (position && output && vertex.m_VertexSize_Position)
        {
            std::memcpy(output + size_t(builder.GetCurrentVertex()) * stride, position, size_t(vertices) * stride);
            builder.AdvanceVertices(vertices);
        }
        m_vertices.EndModify();
    }
    IndexDesc_t index{};
    if (indices > 0)
    {
        m_indices.ModifyBegin(true, firstIndex, indices, index);
        if (index.m_pIndices)
        {
            for (int i = 0; i < indices; ++i)
                builder.FastIndex(static_cast<unsigned short>(index.m_pIndices[i] + indexOffset));
            m_indices.ModifyEnd(index);
        }
    }
}

void SourceMesh::Spew(int count, const VertexDesc_t& desc) { m_vertices.Spew(count, desc); }
void SourceMesh::Spew(int count, const IndexDesc_t& desc) { m_indices.Spew(count, desc); }
void SourceMesh::Spew(int vertices, int indices, const MeshDesc_t& desc)
{
    Spew(vertices, static_cast<const VertexDesc_t&>(desc));
    Spew(indices, static_cast<const IndexDesc_t&>(desc));
}
void SourceMesh::ValidateData(int count, const VertexDesc_t& desc) { m_vertices.ValidateData(count, desc); }
void SourceMesh::ValidateData(int count, const IndexDesc_t& desc) { m_indices.ValidateData(count, desc); }
void SourceMesh::ValidateData(int vertices, int indices, const MeshDesc_t& desc)
{
    ValidateData(vertices, static_cast<const VertexDesc_t&>(desc));
    ValidateData(indices, static_cast<const IndexDesc_t&>(desc));
}

unsigned SourceMesh::ComputeMemoryUsed()
{
    return m_vertices.VertexCount() * m_vertices.Layout().Stride() + m_indices.IndexCount() * sizeof(unsigned short);
}

void SourceMesh::BindExtraStreams(IndexedMesh& draw) const
{
    if (m_flex)
    {
        draw.flex = m_flex->m_vertices.NativeBuffer();
        draw.flexStride = m_flex->m_vertices.Layout().Stride();
        draw.flexOffset = m_flexOffset;
    }
    if (m_color)
    {
        const auto* stream = m_color->m_vertexOverride ? m_color->m_vertexOverride : m_color;
        const auto& vertices = stream->m_vertices;
        const auto& layout = vertices.Layout();
        const auto* begin = layout.Elements();
        const auto* end = begin + layout.ElementCount();
        // D3D9 supplied COLOR1 from a second buffer, sometimes from a larger
        // interleaved or pooled color mesh. Keep its explicit byte offset and
        // account for the field's location within that source stream.
        const auto* color = std::find_if(begin, end, [](const auto& field) {
            return field.SemanticIndex == 0 && !std::strcmp(field.SemanticName,"COLOR");
        });
        if (color == end)
            color = std::find_if(begin, end, [](const auto& field) {
                return field.SemanticIndex == 1 && !std::strcmp(field.SemanticName,"COLOR");
            });
        if (color != end && color->Format == DXGI_FORMAT_B8G8R8A8_UNORM && vertices.NativeBuffer())
        {
            const UINT stride = layout.Stride();
            const auto used = static_cast<std::uint64_t>(stream->VertexCount()) * stride;
            const auto offset = static_cast<std::uint64_t>(m_colorOffset) + color->AlignedByteOffset;
            if (stride >= 4 && color->AlignedByteOffset <= stride - 4 && offset <= UINT_MAX && offset + 4 <= used)
            {
                draw.color = vertices.NativeBuffer();
                draw.colorStride = stride;
                draw.colorOffset = static_cast<UINT>(offset);
            }
        }
        if (!draw.color && vertices.NativeBuffer())
            ReportRendererFailure("SourceMesh::BindExtraStreams", E_INVALIDARG, "no compatible baked COLOR field");
    }
}

void SourceMesh::BindBuffers()
{
    auto& vertices = m_vertexOverride ? m_vertexOverride->m_vertices : m_vertices;
    auto& indices = m_indexOverride ? m_indexOverride->m_indices : m_indices;
    m_api.BindVertexBuffer(0, &vertices, 0, 0, VertexCount(), vertices.GetVertexFormat(), 1);
    m_api.BindIndexBuffer(&indices, 0);
}
}
