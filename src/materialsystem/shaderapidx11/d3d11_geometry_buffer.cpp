// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_geometry_buffer.h"
#include "d3d11_draw_queue.h"
#include "d3d11_failure_log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <utility>

namespace scp::dx11
{
namespace
{
constexpr size_t ShadowGuard = 64;
constexpr std::uint8_t ShadowGuardValue = 0xD5;
bool GuardGeometry()
{
    static const bool enabled = std::getenv("SCP_DX11_NATIVE_GUARD") != nullptr;
    return enabled;
}

UINT ByteCount(int count, UINT stride)
{
    return count > 0 && stride && static_cast<UINT>(count) <= UINT_MAX / stride ? count * stride : 0;
}

UINT IndexStride(MaterialIndexFormat_t format)
{
    switch (format)
    {
    case MATERIAL_INDEX_FORMAT_16BIT: return 2;
    case MATERIAL_INDEX_FORMAT_32BIT: return 4;
    default: return 0;
    }
}
}

GeometryBuffer::~GeometryBuffer()
{
    CheckShadow("destroy");
    if (m_dynamic && Locked() && !m_guardedLock)
        m_context->Unmap(m_buffer.Get(), 0);
}

HRESULT GeometryBuffer::Create(ID3D11Device* device, UINT bind, UINT bytes, bool dynamic)
try
{
    if (!device || !bytes || (bind != D3D11_BIND_VERTEX_BUFFER && bind != D3D11_BIND_INDEX_BUFFER))
        return E_INVALIDARG;
    if (Locked())
        return DXGI_ERROR_INVALID_CALL;

    std::vector<std::uint8_t> shadow;
    if (!dynamic)
    {
        const auto guard = GuardGeometry() ? ShadowGuard : 0;
        shadow.resize(size_t(bytes) + guard);
        std::fill(shadow.begin() + bytes, shadow.end(), ShadowGuardValue);
    }

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = bind;
    desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    const auto result = device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf());
    if (FAILED(result))
        return result;
    device->GetImmediateContext(m_context.ReleaseAndGetAddressOf());
    m_buffer = std::move(buffer);
    CheckShadow("replace");
    m_shadow = std::move(shadow);
    m_capacity = bytes;
    m_bind = bind;
    m_cursor = 0;
    m_dynamic = dynamic;
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

void GeometryBuffer::CheckShadow(const char* operation, UINT written) const
{
    if (!GuardGeometry() || m_dynamic || m_shadow.size() <= m_capacity) return;
    auto first = m_shadow.begin() + m_capacity;
    auto mismatch = std::find_if(first, m_shadow.end(), [](auto byte) { return byte != ShadowGuardValue; });
    if (mismatch != m_shadow.end())
    {
        std::fprintf(stderr,
            "DX11 static geometry guard %s, bind %u capacity %u offset %u lock size %u committed %u guard byte %zu thread %lu\n",
            operation, m_bind, m_capacity, m_lockOffset, m_lockSize, written,
            static_cast<size_t>(mismatch - first), GetCurrentThreadId());
        std::fflush(stderr);
        std::abort();
    }
}

HRESULT GeometryBuffer::Lock(UINT bytes, UINT alignment, bool append, void*& data, UINT& offset)
{
    CheckShadow("lock");
    data = nullptr;
    offset = 0;
    if (!m_buffer || Locked() || !alignment || !bytes || bytes > m_capacity)
        return E_INVALIDARG;

    if (append)
    {
        const UINT padding = (alignment - m_cursor % alignment) % alignment;
        if (padding > Available() || bytes > Available() - padding)
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        offset = m_cursor + padding;
    }

    m_guardedLock = m_dynamic && GuardGeometry();
    if (m_guardedLock)
    {
        // Give the caller the same writable span as the driver mapping, but
        // detect writes outside this lock before they can touch mapped VRAM.
        // Keep the pointer 64-byte aligned relative to the allocation.
        try
        {
            m_guardedDynamicWrite.resize(size_t(bytes) + 2 * ShadowGuard);
        }
        catch (const std::bad_alloc&)
        {
            m_guardedLock = false;
            return E_OUTOFMEMORY;
        }
        auto* const begin = m_guardedDynamicWrite.data() + ShadowGuard;
        std::fill_n(begin - ShadowGuard, ShadowGuard, ShadowGuardValue);
        std::fill_n(begin + bytes, ShadowGuard, ShadowGuardValue);
        data = begin;
    }
    else if (m_dynamic)
    {
        BeforeGeometryWrite(m_buffer.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const auto mode = offset ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
        const auto result = m_context->Map(m_buffer.Get(), 0, mode, 0, &mapped);
        if (FAILED(result))
            return result;
        data = static_cast<std::uint8_t*>(mapped.pData) + offset;
    }
    else
    {
        data = m_shadow.data() + offset;
    }

    m_lockMode = LockMode::Write;
    m_lockOffset = offset;
    m_lockSize = bytes;
    return S_OK;
}

HRESULT GeometryBuffer::Unlock(UINT written)
{
    CheckShadow("unlock", written);
    if (m_lockMode != LockMode::Write)
        return DXGI_ERROR_INVALID_CALL;

    const bool valid = written <= m_lockSize;
    HRESULT status = valid ? S_OK : E_INVALIDARG;
    if (m_guardedLock)
    {
        const auto* const data = m_guardedDynamicWrite.data() + ShadowGuard;
        const auto guardDiffers = [](const std::uint8_t* guard)
        {
            return std::any_of(guard, guard + ShadowGuard, [](auto byte) { return byte != ShadowGuardValue; });
        };
        if (guardDiffers(data - ShadowGuard) || guardDiffers(data + m_lockSize))
        {
            std::fprintf(stderr,
                "DX11 dynamic geometry guard, bind %u capacity %u offset %u lock size %u committed %u thread %lu\n",
                m_bind, m_capacity, m_lockOffset, m_lockSize, written, GetCurrentThreadId());
            std::fflush(stderr);
            std::abort();
        }
        if (valid && written)
        {
            BeforeGeometryWrite(m_buffer.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const auto mode = m_lockOffset ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
            status = m_context->Map(m_buffer.Get(), 0, mode, 0, &mapped);
            if (SUCCEEDED(status))
            {
                std::copy_n(data, written, static_cast<std::uint8_t*>(mapped.pData) + m_lockOffset);
                m_context->Unmap(m_buffer.Get(), 0);
            }
        }
        m_guardedLock = false;
    }
    else if (m_dynamic)
        m_context->Unmap(m_buffer.Get(), 0);
    else if (valid && written)
        Upload(m_lockOffset, written);
    m_cursor = m_lockOffset + (SUCCEEDED(status) ? written : 0);
    m_lockMode = LockMode::None;
    return status;
}

UINT GeometryBuffer::Available(UINT alignment) const
{
    if (!alignment)
        return 0;
    const UINT padding = (alignment - m_cursor % alignment) % alignment;
    return padding <= Available() ? Available() - padding : 0;
}

HRESULT GeometryBuffer::Modify(UINT offset, UINT bytes, bool readOnly, void*& data)
{
    CheckShadow("modify");
    data = nullptr;
    // Source can reserve a static color mesh with an empty unlock, then
    // fill its ranges via ModifyBegin. Only reads require initialized data.
    const UINT limit = readOnly ? m_cursor : m_capacity;
    if (!m_buffer || m_dynamic || Locked() || !bytes || offset > limit || bytes > limit - offset)
        return E_INVALIDARG;
    m_lockOffset = offset;
    m_lockSize = bytes;
    m_lockMode = readOnly ? LockMode::ReadOnly : LockMode::Modify;
    data = m_shadow.data() + offset;
    return S_OK;
}

HRESULT GeometryBuffer::EndModify()
{
    CheckShadow("end modify");
    if (m_lockMode != LockMode::Modify && m_lockMode != LockMode::ReadOnly)
        return DXGI_ERROR_INVALID_CALL;
    if (m_lockMode == LockMode::Modify)
    {
        Upload(m_lockOffset, m_lockSize);
        m_cursor = std::max(m_cursor, m_lockOffset + m_lockSize);
    }
    m_lockMode = LockMode::None;
    return S_OK;
}

void GeometryBuffer::Upload(UINT offset, UINT bytes)
{
    BeforeGeometryWrite(m_buffer.Get());
    const D3D11_BOX region{offset, 0, 0, offset + bytes, 1, 1};
    m_context->UpdateSubresource(m_buffer.Get(), 0, &region, m_shadow.data() + offset, 0, 0);
}

HRESULT SourceVertexBuffer::Create(ID3D11Device* device, VertexFormat_t format, int count, bool dynamic)
{
    VertexLayout layout;
    auto result = layout.Create(format);
    if (FAILED(result))
        return result;
    result = m_buffer.Create(device, D3D11_BIND_VERTEX_BUFFER, ByteCount(count, layout.Stride()), dynamic);
    if (SUCCEEDED(result))
    {
        m_layout = layout;
        m_baseFormat = format;
        m_castValid = true;
    }
    return result;
}

int SourceVertexBuffer::VertexCount() const
{
    return m_layout.Stride() ? m_buffer.Capacity() / m_layout.Stride() : 0;
}

void SourceVertexBuffer::BeginCastBuffer(VertexFormat_t format)
{
    if (IsDynamic() && !m_buffer.Locked())
        m_castValid = SUCCEEDED(m_layout.Create(format));
}

void SourceVertexBuffer::EndCastBuffer()
{
    BeginCastBuffer(m_baseFormat);
}

int SourceVertexBuffer::GetRoomRemaining() const
{
    const UINT stride = m_layout.Stride();
    return m_castValid && stride ? m_buffer.Available(stride) / stride : 0;
}

bool SourceVertexBuffer::Lock(int count, bool append, VertexDesc_t& desc)
{
    desc = {};
    void* data;
    UINT offset;
    const UINT stride = m_layout.Stride();
    if (!m_castValid)
    {
        ReportRendererFailure("SourceVertexBuffer::Lock", E_INVALIDARG, "unsupported vertex format cast");
        return false;
    }
    const auto hr=m_buffer.Lock(ByteCount(count, stride), stride, append, data, offset);
    if (FAILED(hr))
    {
        ReportRendererFailure("SourceVertexBuffer::Lock", hr);
        return false;
    }
    m_layout.Describe(data, 0, desc);
    desc.m_nOffset = offset;
    desc.m_nFirstVertex = offset / stride;
    return true;
}

void SourceVertexBuffer::Unlock(int written, VertexDesc_t& desc)
{
    const UINT bytes = ByteCount(written, m_layout.Stride());
    m_buffer.Unlock(written != 0 && !bytes ? UINT_MAX : bytes);
}

bool SourceVertexBuffer::Modify(int first, int count, bool readOnly, VertexDesc_t& desc)
{
    desc = {};
    if (first < 0 || first >= VertexCount())
        return false;
    const UINT stride = m_layout.Stride();
    const UINT offset = first * stride;
    void* data = nullptr;
    if (FAILED(m_buffer.Modify(offset, ByteCount(count, stride), readOnly, data)))
        return false;
    m_layout.Describe(data, 0, desc);
    desc.m_nOffset = offset;
    desc.m_nFirstVertex = first;
    return true;
}

void SourceVertexBuffer::EndModify()
{
    m_buffer.EndModify();
}

void SourceVertexBuffer::Spew(int count, const VertexDesc_t& desc)
{
    char message[128];
    std::snprintf(message, sizeof(message), "Source vertex buffer: %d vertices at byte %u, stride %d\n",
        count, desc.m_nOffset, desc.m_ActualVertexSize);
    OutputDebugStringA(message);
}

void SourceVertexBuffer::ValidateData(int count, const VertexDesc_t& desc)
{
    const bool valid = desc.m_nOffset <= m_buffer.Capacity() && count >= 0 && desc.m_ActualVertexSize > 0 &&
        static_cast<UINT>(count) <= (m_buffer.Capacity() - desc.m_nOffset) / desc.m_ActualVertexSize;
    if (!valid)
        OutputDebugStringA("Source vertex buffer range is out of bounds.\n");
}

HRESULT SourceIndexBuffer::Create(ID3D11Device* device, MaterialIndexFormat_t format, int count, bool dynamic)
{
    const UINT stride = IndexStride(format);
    const auto result = m_buffer.Create(device, D3D11_BIND_INDEX_BUFFER, ByteCount(count, stride), dynamic);
    if (SUCCEEDED(result))
    {
        m_baseFormat = m_format = format;
        m_stride = stride;
    }
    return result;
}

int SourceIndexBuffer::IndexCount() const
{
    return m_stride ? m_buffer.Capacity() / m_stride : 0;
}

void SourceIndexBuffer::BeginCastBuffer(MaterialIndexFormat_t format)
{
    if (IsDynamic() && !m_buffer.Locked())
    {
        m_format = format;
        m_stride = IndexStride(format);
    }
}

void SourceIndexBuffer::EndCastBuffer()
{
    BeginCastBuffer(m_baseFormat);
}

int SourceIndexBuffer::GetRoomRemaining() const
{
    return m_stride ? m_buffer.Available(m_stride) / m_stride : 0;
}

void SourceIndexBuffer::Describe(void* data, UINT offset, IndexDesc_t& desc) const
{
    desc.m_pIndices = static_cast<unsigned short*>(data);
    desc.m_nOffset = offset;
    desc.m_nFirstIndex = offset / m_stride;
    desc.m_nIndexSize = m_stride / sizeof(unsigned short);
}

bool SourceIndexBuffer::Lock(int count, bool append, IndexDesc_t& desc)
{
    desc = {};
    void* data;
    UINT offset;
    const auto hr=m_buffer.Lock(ByteCount(count, m_stride), m_stride, append, data, offset);
    if (FAILED(hr))
    {
        ReportRendererFailure("SourceIndexBuffer::Lock", hr);
        return false;
    }
    Describe(data, offset, desc);
    return true;
}

void SourceIndexBuffer::Unlock(int written, IndexDesc_t& desc)
{
    const UINT bytes = ByteCount(written, m_stride);
    m_buffer.Unlock(written != 0 && !bytes ? UINT_MAX : bytes);
}

void SourceIndexBuffer::ModifyBegin(bool readOnly, int first, int count, IndexDesc_t& desc)
{
    desc = {};
    const UINT offset = first == 0 ? 0 : ByteCount(first, m_stride);
    void* data;
    if ((first == 0 || offset) && SUCCEEDED(m_buffer.Modify(offset, ByteCount(count, m_stride), readOnly, data)))
        Describe(data, offset, desc);
}

void SourceIndexBuffer::ModifyEnd(IndexDesc_t& desc)
{
    m_buffer.EndModify();
}

void SourceIndexBuffer::Spew(int count, const IndexDesc_t& desc)
{
    char message[128];
    std::snprintf(message, sizeof(message), "Source index buffer: %d indices at byte %u, stride %u\n",
        count, desc.m_nOffset, m_stride);
    OutputDebugStringA(message);
}

void SourceIndexBuffer::ValidateData(int count, const IndexDesc_t& desc)
{
    const bool valid = desc.m_nOffset <= m_buffer.Capacity() && count >= 0 && m_stride &&
        static_cast<UINT>(count) <= (m_buffer.Capacity() - desc.m_nOffset) / m_stride;
    if (!valid)
        OutputDebugStringA("Source index buffer range is out of bounds.\n");
}
}
