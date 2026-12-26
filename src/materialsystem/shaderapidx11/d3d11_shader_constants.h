// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <cstring>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

namespace scp::dx11
{
// Shader Model 3 layout used by the legacy bytecode converter. Each register occupies 16 bytes.
class ShaderConstants final
{
public:
    // Each retained draw has stable buffers. Only the submitting thread maps them.
    static constexpr UINT ByteSize() { return sizeof(m_values); }
    void CopyTo(void* dst) const { std::memcpy(dst, m_values.data(), sizeof(m_values)); }
    HRESULT Upload(ID3D11DeviceContext* context);
    ID3D11Buffer* Buffer() const { return m_buffer.Get(); }
    bool Matches(const ShaderConstants& src) const { return m_values == src.m_values; }
    void Capture(const ShaderConstants& src) { m_values = src.m_values; m_dirty = true; }
    HRESULT SetFloat(int start, const float* data, int count);
    HRESULT SetInt(int start, const int* data, int count);
    HRESULT SetBool(int start, const bool* data, int count);
    HRESULT Bind(ID3D11DeviceContext* context, bool pixel);

private:
    static constexpr int FloatCount = 256;
    static constexpr int IntCount = 16;
    static constexpr int BoolCount = 16;
    static constexpr int Components = 4;

    HRESULT SetVectors(int offset, int capacity, int start, const void* data, int count);

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_buffer;
    std::array<std::uint32_t, (FloatCount + IntCount + BoolCount) * Components> m_values{};
    bool m_dirty = true;
};
}
