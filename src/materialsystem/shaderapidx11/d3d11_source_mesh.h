// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include "d3d11_geometry_buffer.h"

namespace scp::dx11
{
class ShaderAPI;
struct IndexedMesh;

class SourceMesh final : public IMesh
{
public:
    SourceMesh(ShaderAPI& api, VertexFormat_t format, IMaterial* material, bool dynamic);
    void Reuse(VertexFormat_t format, IMaterial* material, SourceMesh* vertices, SourceMesh* indices);

    int VertexCount() const override;
    int IndexCount() const override;
    VertexFormat_t GetVertexFormat() const override { return m_format; }
    MaterialIndexFormat_t IndexFormat() const override { return MATERIAL_INDEX_FORMAT_16BIT; }
    bool IsDynamic() const override { return m_dynamic; }
    void BeginCastBuffer(VertexFormat_t format) override;
    void BeginCastBuffer(MaterialIndexFormat_t format) override;
    void EndCastBuffer() override;
    int GetRoomRemaining() const override;
    bool Lock(int count, bool append, VertexDesc_t& desc) override;
    bool Lock(int count, bool append, IndexDesc_t& desc) override;
    void Unlock(int count, VertexDesc_t& desc) override;
    void Unlock(int count, IndexDesc_t& desc) override;
    void ModifyBegin(bool readOnly, int first, int count, IndexDesc_t& desc) override;
    void ModifyEnd(IndexDesc_t& desc) override;
    void SetPrimitiveType(MaterialPrimitiveType_t type) override;
    void Draw(int first, int count) override;
    void Draw(CPrimList* ranges, int count) override;
    void SetColorMesh(IMesh* mesh, int offset) override;
    void SetFlexMesh(IMesh* mesh, int offset) override;
    void DisableFlexMesh() override;
    void CopyToMeshBuilder(int firstVertex, int vertices, int firstIndex, int indices, int indexOffset, CMeshBuilder& builder) override;
    void Spew(int count, const VertexDesc_t& desc) override;
    void Spew(int count, const IndexDesc_t& desc) override;
    void Spew(int vertices, int indices, const MeshDesc_t& desc) override;
    void ValidateData(int count, const VertexDesc_t& desc) override;
    void ValidateData(int count, const IndexDesc_t& desc) override;
    void ValidateData(int vertices, int indices, const MeshDesc_t& desc) override;
    void LockMesh(int vertices, int indices, MeshDesc_t& desc) override;
    void UnlockMesh(int vertices, int indices, MeshDesc_t& desc) override;
    void ModifyBegin(int firstVertex, int vertices, int firstIndex, int indices, MeshDesc_t& desc) override;
    void ModifyBeginEx(bool readOnly, int firstVertex, int vertices, int firstIndex, int indices, MeshDesc_t& desc) override;
    void ModifyEnd(MeshDesc_t& desc) override;
    void MarkAsDrawn() override {}
    unsigned ComputeMemoryUsed() override;

    void BindBuffers();
    IMaterial* Material() const { return m_material; }
    void BindExtraStreams(IndexedMesh& draw) const;
    // Overrides refer to geometry already written by their owner; the other
    // stream can still be filled independently by the dynamic caller.
    int BatchVertexLimit(int limit) const { return (m_dynamic && !m_vertexOverride) ? limit : VertexCount(); }
    int BatchIndexLimit(int limit) const { return (m_dynamic && !m_indexOverride) ? limit : IndexCount(); }
    bool HasColor() const { return m_color != nullptr; }
private:
    ShaderAPI& m_api;
    VertexFormat_t m_format;
    IMaterial* m_material;
    const bool m_dynamic;
    MaterialPrimitiveType_t m_primitive = MATERIAL_TRIANGLES;
    SourceVertexBuffer m_vertices;
    SourceIndexBuffer m_indices;
    int m_vertexCount = 0, m_indexCount = 0;
    int m_specularLockCount = 0;
    bool m_appendVertices = false, m_appendIndices = false, m_vertexModify = false;
    SourceMesh* m_vertexOverride = nullptr;
    SourceMesh* m_indexOverride = nullptr;
    SourceMesh* m_color = nullptr;
    SourceMesh* m_flex = nullptr;
    UINT m_colorOffset = 0, m_flexOffset = 0;
};
}
