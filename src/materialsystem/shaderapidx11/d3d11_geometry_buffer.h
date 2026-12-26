// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <cstdint>
#include <vector>
#include <wrl/client.h>

#include "d3d11_vertex_layout.h"

namespace scp::dx11
{
class GeometryBuffer final
{
public:
    GeometryBuffer() = default;
    ~GeometryBuffer();
    GeometryBuffer(const GeometryBuffer&) = delete;
    GeometryBuffer& operator=(const GeometryBuffer&) = delete;

    HRESULT Create(ID3D11Device* device, UINT bind, UINT bytes, bool dynamic);
    HRESULT Lock(UINT bytes, UINT alignment, bool append, void*& data, UINT& offset);
    HRESULT Unlock(UINT written);
    HRESULT Modify(UINT offset, UINT bytes, bool readOnly, void*& data);
    HRESULT EndModify();

    ID3D11Buffer* NativeBuffer() const { return m_buffer.Get(); }
    UINT Capacity() const { return m_capacity; }
    UINT Available() const { return m_capacity - m_cursor; }
    UINT Available(UINT alignment) const;
    bool Dynamic() const { return m_dynamic; }
    bool Locked() const { return m_lockMode != LockMode::None; }

private:
    enum class LockMode { None, Write, Modify, ReadOnly };
    void Upload(UINT offset, UINT bytes);
    void CheckShadow(const char* operation, UINT written = 0) const;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_buffer;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    std::vector<std::uint8_t> m_shadow;
    std::vector<std::uint8_t> m_guardedDynamicWrite;
    bool m_guardedLock = false;
    UINT m_capacity = 0;
    UINT m_bind = 0;
    UINT m_cursor = 0;
    UINT m_lockOffset = 0;
    UINT m_lockSize = 0;
    LockMode m_lockMode = LockMode::None;
    bool m_dynamic = false;
};

class SourceVertexBuffer final : public IVertexBuffer
{
public:
    HRESULT Create(ID3D11Device* device, VertexFormat_t format, int count, bool dynamic);
    int VertexCount() const override;
    VertexFormat_t GetVertexFormat() const override { return m_layout.Format(); }
    bool IsDynamic() const override { return m_buffer.Dynamic(); }
    void BeginCastBuffer(VertexFormat_t format) override;
    void EndCastBuffer() override;
    int GetRoomRemaining() const override;
    bool Lock(int count, bool append, VertexDesc_t& desc) override;
    void Unlock(int written, VertexDesc_t& desc) override;
    void Spew(int count, const VertexDesc_t& desc) override;
    void ValidateData(int count, const VertexDesc_t& desc) override;

    ID3D11Buffer* NativeBuffer() const { return m_buffer.NativeBuffer(); }
    const VertexLayout& Layout() const { return m_layout; }
    bool Locked() const { return m_buffer.Locked(); }
    bool Modify(int first, int count, bool readOnly, VertexDesc_t& desc);
    void EndModify();

private:
    GeometryBuffer m_buffer;
    VertexLayout m_layout;
    VertexFormat_t m_baseFormat = VERTEX_FORMAT_UNKNOWN;
    bool m_castValid = true;
};

class SourceIndexBuffer final : public IIndexBuffer
{
public:
    HRESULT Create(ID3D11Device* device, MaterialIndexFormat_t format, int count, bool dynamic);
    int IndexCount() const override;
    MaterialIndexFormat_t IndexFormat() const override { return m_format; }
    bool IsDynamic() const override { return m_buffer.Dynamic(); }
    void BeginCastBuffer(MaterialIndexFormat_t format) override;
    void EndCastBuffer() override;
    int GetRoomRemaining() const override;
    bool Lock(int count, bool append, IndexDesc_t& desc) override;
    void Unlock(int written, IndexDesc_t& desc) override;
    void ModifyBegin(bool readOnly, int first, int count, IndexDesc_t& desc) override;
    void ModifyEnd(IndexDesc_t& desc) override;
    void Spew(int count, const IndexDesc_t& desc) override;
    void ValidateData(int count, const IndexDesc_t& desc) override;

    ID3D11Buffer* NativeBuffer() const { return m_buffer.NativeBuffer(); }
    DXGI_FORMAT NativeFormat() const { return m_stride == 4 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT; }
    bool Locked() const { return m_buffer.Locked(); }

private:
    void Describe(void* data, UINT offset, IndexDesc_t& desc) const;

    GeometryBuffer m_buffer;
    MaterialIndexFormat_t m_baseFormat = MATERIAL_INDEX_FORMAT_UNKNOWN;
    MaterialIndexFormat_t m_format = MATERIAL_INDEX_FORMAT_UNKNOWN;
    UINT m_stride = 0;
};
}
