// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_constants.h"

#include <algorithm>
#include <cstring>

namespace scp::dx11
{
namespace
{
bool ValidRange(int start, int count, int capacity, const void* data)
{
    return start >= 0 && count >= 0 && start <= capacity && count <= capacity - start && (!count || data);
}
}

HRESULT ShaderConstants::SetFloat(int start, const float* data, int count)
{
    return SetVectors(0, FloatCount, start, data, count);
}

HRESULT ShaderConstants::SetInt(int start, const int* data, int count)
{
    return SetVectors(FloatCount, IntCount, start, data, count);
}

HRESULT ShaderConstants::SetVectors(int offset, int capacity, int start, const void* data, int count)
{
    if (!ValidRange(start, count, capacity, data))
        return E_INVALIDARG;
    if (!count)
        return S_OK;

    const size_t bytes = count * Components * sizeof(m_values[0]);
    auto* destination = m_values.data() + (offset + start) * Components;
    if (std::memcmp(destination, data, bytes) != 0)
    {
        std::memcpy(destination, data, bytes);
        m_dirty = true;
    }
    return S_OK;
}

HRESULT ShaderConstants::SetBool(int start, const bool* data, int count)
{
    if (!ValidRange(start, count, BoolCount, data))
        return E_INVALIDARG;

    auto* destination = m_values.data() + (FloatCount + IntCount + start) * Components;
    for (int i = 0; i < count; ++i, destination += Components)
    {
        const std::uint32_t value = data[i] ? 1 : 0;
        if (*destination != value)
        {
            std::fill_n(destination, Components, value);
            m_dirty = true;
        }
    }
    return S_OK;
}

HRESULT ShaderConstants::Upload(ID3D11DeviceContext* context)
{
    if (!context)
        return E_INVALIDARG;
    if (!m_buffer)
    {
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        context->GetDevice(device.GetAddressOf());
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = sizeof(m_values);
        buffer.Usage = D3D11_USAGE_DYNAMIC;
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        HRESULT result = device->CreateBuffer(&buffer, nullptr, m_buffer.GetAddressOf());
        if (FAILED(result))
            return result;
    }

    if (m_dirty)
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT result = context->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result))
            return result;
        std::memcpy(mapped.pData, m_values.data(), sizeof(m_values));
        context->Unmap(m_buffer.Get(), 0);
        m_dirty = false;
    }

    return S_OK;
}

HRESULT ShaderConstants::Bind(ID3D11DeviceContext* context, bool pixel)
{
    auto hr = Upload(context);
    if (FAILED(hr)) return hr;
    auto* buffer = m_buffer.Get();
    if (pixel)
        context->PSSetConstantBuffers(0, 1, &buffer);
    else
        context->VSSetConstantBuffers(0, 1, &buffer);
    return S_OK;
}
}
