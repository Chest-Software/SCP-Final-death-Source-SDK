// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_device.h"
#include "d3d11_shader_api.h"
#include "d3d11_failure_log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <d3dcompiler.h>
#include <new>

#include "shaderapi/ishaderutil.h"
#ifndef SCP_NATIVE_MATERIALS
#include "source_shader_library.h"
#endif

namespace scp::dx11
{
namespace
{
using Microsoft::WRL::ComPtr;

class ShaderBuffer final : public IShaderBuffer
{
public:
    explicit ShaderBuffer(ComPtr<ID3DBlob> blob) : m_blob(std::move(blob)) {}
    size_t GetSize() const override { return m_blob->GetBufferSize(); }
    const void* GetBits() const override { return m_blob->GetBufferPointer(); }
    void Release() override { delete this; }

private:
    ComPtr<ID3DBlob> m_blob;
};

template<typename Shader, typename Handle, typename Create>
Handle MakeShader(ID3D11Device* device, const IShaderBuffer* buffer, Create create)
{
    if (!device || !buffer || !buffer->GetBits() || buffer->GetSize() < 4)
        return nullptr;
    const void* bytes = buffer->GetBits();
    size_t size = buffer->GetSize();
#ifdef SCP_NATIVE_MATERIALS
    // ID3D11Device validates the stage and shader model. Never translate
    // Source's older shader token streams in the native renderer.
    if (std::memcmp(bytes, "DXBC", 4) != 0)
        return nullptr;
#else
    std::vector<std::uint8_t> native;
    if (std::memcmp(bytes, "DXBC", 4) != 0)
    {
        if (FAILED(TranslateShaderBytecode(bytes, size, native)))
            return nullptr;
        bytes = native.data();
        size = native.size();
    }
#endif

    ComPtr<Shader> shader;
    if (FAILED((device->*create)(bytes, size, nullptr, shader.GetAddressOf())))
        return nullptr;
    return reinterpret_cast<Handle>(shader.Detach());
}

template<typename Shader, typename Handle>
void ReleaseShader(Handle handle)
{
    if (handle)
        reinterpret_cast<Shader*>(handle)->Release();
}
}

void ShaderDevice::Configure(HWND window, int adapter, bool vsync, const wchar_t* displayName)
{
    m_window = window;
    m_adapter = adapter;
    m_vsync = vsync;
    if (!displayName || !WideCharToMultiByte(CP_UTF8, 0, displayName, -1, m_displayName, ARRAYSIZE(m_displayName), nullptr, nullptr))
        m_displayName[0] = 0;
}

void ShaderDevice::Reset()
{
    m_loadingFrame.Reset();
    ResetDynamicBuffers();
    m_fullscreen = false;
    m_window = nullptr;
    m_adapter = 0;
    m_displayName[0] = 0;
}

void ShaderDevice::ResetDynamicBuffers()
{
    for (auto& buffer : m_dynamicVertices)
        buffer.reset();
    for (auto& buffer : m_dynamicIndices)
        buffer.reset();
}

void ShaderDevice::ReleaseResources()
{
    if (auto* context = m_device.GetContext())
    {
        context->ClearState();
        context->Flush();
    }
}

bool ShaderDevice::ShouldRestorePresentation()
{
    if (!m_window) return false;
    // Source can supply a child HWND. Focus belongs to its top-level window.
    HWND root = GetAncestor(m_window, GA_ROOT);
    if (!root || IsIconic(root) || GetForegroundWindow() != root)
    {
        m_device.RequestRestore();
        m_checkWindowAt = 0;
        return false;
    }
    const ULONGLONG now = GetTickCount64();
    if (now < m_checkWindowAt) return false;
    // Some switches suspend the game entirely, so no frame sees the focus loss.
    if (!m_device.NeedsRestore() && m_fullscreen)
    {
        m_checkWindowAt = now + 1000;
        if (m_device.LostFullscreen()) m_device.RequestRestore();
    }
    if (!m_device.NeedsRestore()) return false;
    RECT rect{};
    if (!GetClientRect(m_window, &rect) || rect.right <= 0 || rect.bottom <= 0) return false;
    m_checkWindowAt = now + 250;
    return true;
}

void ShaderDevice::ReacquireResources()
{
    auto* device = m_device.GetDevice();
    if (!device) return;
    const HRESULT hr = device->GetDeviceRemovedReason();
    if (FAILED(hr))
        ReportRendererFailure("ShaderDevice::GetDeviceRemovedReason", hr, "device needs a mode reset");
    else if (m_shaderAPI)
        m_shaderAPI->BeginFrame();
}

void ShaderDevice::GetBackBufferDimensions(int& width, int& height) const
{
    width = m_device.Width();
    height = m_device.Height();
}

void ShaderDevice::SpewDriverInfo() const
{
    const auto* name = m_displayName[0] ? m_displayName : "No adapter";
    char message[192];
    const auto level = m_device.GetDevice() ? m_device.GetDevice()->GetFeatureLevel() : 0;
    std::snprintf(message, sizeof(message), "Direct3D 11: %s, feature level 0x%x\n", name, static_cast<unsigned>(level));
    OutputDebugStringA(message);
}

void ShaderDevice::Present()
{
    // Optional GPU readback for unattended native-runtime tests.
    static const bool capture = std::getenv("SCP_DX11_CAPTURE") != nullptr;
    static ULONGLONG nextCapture = 0;
    static unsigned frame = 0;
    if (capture && m_shaderAPI && m_device.Width() && GetTickCount64() >= nextCapture)
    {
        nextCapture = GetTickCount64() + 2000;
        const auto w = m_device.Width(), h = m_device.Height();
        std::vector<unsigned char> data(size_t(w) * h * 3);
        m_shaderAPI->ReadPixels(0, 0, w, h, data.data(), IMAGE_FORMAT_RGB888);
        char path[64];
        std::snprintf(path, sizeof(path), "dx11-frame-%02u.ppm", frame++ % 16);
        if (auto* file = std::fopen(path, "wb"))
        {
            std::fprintf(file, "P6\n%u %u\n255\n", w, h);
            std::fwrite(data.data(), 1, data.size(), file);
            std::fclose(file);
        }
    }
    if (m_shaderAPI) m_shaderAPI->PresentFrame(m_vsync);
    else if (FAILED(m_device.Present(m_vsync)))
        OutputDebugStringA("Source DX11 present failed.\n");
}

void ShaderDevice::GetWindowSize(int& width, int& height) const
{
    // In borderless mode VGUI paints at the logical resolution, before
    // DXGI scales the back buffer to the monitor. Minimized clients are 0x0.
    if (m_fullscreen || (m_window && IsIconic(m_window)))
    {
        GetBackBufferDimensions(width, height);
        return;
    }
    RECT rect{};
    if (m_window)
        GetClientRect(m_window, &rect);
    if (rect.right <= rect.left || rect.bottom <= rect.top)
    {
        GetBackBufferDimensions(width, height);
        return;
    }
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;
}

void ShaderDevice::SetHardwareGammaRamp(float, float, float, float, bool)
{
    OutputDebugStringA("Hardware gamma control is unavailable for this Source DX11 output.\n");
}

void ShaderDevice::RemoveView(void* window)
{
    if (window && window != m_window)
        OutputDebugStringA("Additional DX11 window views are unavailable.\n");
}

void ShaderDevice::SetView(void* window)
{
    if (window && window != m_window)
        OutputDebugStringA("Cannot select a window that has no DX11 swap chain.\n");
}

IShaderBuffer* ShaderDevice::CompileShader(const char* program, size_t bytes, const char* version)
{
    if (!program || !bytes || !version)
        return nullptr;
    ComPtr<ID3DBlob> code, errors;
    const auto result = D3DCompile(program, bytes, nullptr, nullptr, nullptr, "main", version,
        0, 0, code.GetAddressOf(), errors.GetAddressOf());
    if (FAILED(result))
    {
        if (errors)
            OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return nullptr;
    }
    return new (std::nothrow) ShaderBuffer(std::move(code));
}

VertexShaderHandle_t ShaderDevice::CreateVertexShader(IShaderBuffer* buffer)
{
    return MakeShader<ID3D11VertexShader, VertexShaderHandle_t>(m_device.GetDevice(), buffer, &ID3D11Device::CreateVertexShader);
}

void ShaderDevice::DestroyVertexShader(VertexShaderHandle_t handle)
{
    ReleaseShader<ID3D11VertexShader>(handle);
}

GeometryShaderHandle_t ShaderDevice::CreateGeometryShader(IShaderBuffer* buffer)
{
    return MakeShader<ID3D11GeometryShader, GeometryShaderHandle_t>(m_device.GetDevice(), buffer, &ID3D11Device::CreateGeometryShader);
}

void ShaderDevice::DestroyGeometryShader(GeometryShaderHandle_t handle)
{
    ReleaseShader<ID3D11GeometryShader>(handle);
}

PixelShaderHandle_t ShaderDevice::CreatePixelShader(IShaderBuffer* buffer)
{
    return MakeShader<ID3D11PixelShader, PixelShaderHandle_t>(m_device.GetDevice(), buffer, &ID3D11Device::CreatePixelShader);
}

void ShaderDevice::DestroyPixelShader(PixelShaderHandle_t handle)
{
    ReleaseShader<ID3D11PixelShader>(handle);
}

IMesh* ShaderDevice::CreateStaticMesh(VertexFormat_t format, const char*, IMaterial* material)
{
    return m_shaderAPI ? m_shaderAPI->CreateStaticMesh(format, material) : nullptr;
}

void ShaderDevice::DestroyStaticMesh(IMesh* mesh)
{
    delete mesh;
}

IVertexBuffer* ShaderDevice::CreateVertexBuffer(ShaderBufferType_t type, VertexFormat_t format, int count, const char*)
{
    if (type < SHADER_BUFFER_TYPE_STATIC || type >= SHADER_BUFFER_TYPE_COUNT)
        return nullptr;
    auto buffer = std::unique_ptr<SourceVertexBuffer>(new (std::nothrow) SourceVertexBuffer);
    const auto hr=buffer ? buffer->Create(m_device.GetDevice(), format, count, IsDynamicBufferType(type)) : E_OUTOFMEMORY;
    if (FAILED(hr))
    {
        ReportRendererFailure("ShaderDevice::CreateVertexBuffer",hr);
        return nullptr;
    }
    return buffer.release();
}

void ShaderDevice::DestroyVertexBuffer(IVertexBuffer* buffer)
{
    delete buffer;
}

IIndexBuffer* ShaderDevice::CreateIndexBuffer(ShaderBufferType_t type, MaterialIndexFormat_t format, int count, const char*)
{
    if (type < SHADER_BUFFER_TYPE_STATIC || type >= SHADER_BUFFER_TYPE_COUNT)
        return nullptr;
    auto buffer = std::unique_ptr<SourceIndexBuffer>(new (std::nothrow) SourceIndexBuffer);
    const auto hr=buffer ? buffer->Create(m_device.GetDevice(), format, count, IsDynamicBufferType(type)) : E_OUTOFMEMORY;
    if (FAILED(hr))
    {
        ReportRendererFailure("ShaderDevice::CreateIndexBuffer",hr);
        return nullptr;
    }
    return buffer.release();
}

void ShaderDevice::DestroyIndexBuffer(IIndexBuffer* buffer)
{
    delete buffer;
}

IVertexBuffer* ShaderDevice::GetDynamicVertexBuffer(int stream, VertexFormat_t format, bool buffered)
{
    if (stream < 0 || static_cast<size_t>(stream) >= m_dynamicVertices.size())
        return nullptr;
    auto& buffer = m_dynamicVertices[stream];
    if (!buffer)
    {
        VertexLayout layout;
        if (FAILED(layout.Create(format)))
            return nullptr;
        const int bytes = buffered ? DYNAMIC_VERTEX_BUFFER_MEMORY : DYNAMIC_VERTEX_BUFFER_MEMORY_SMALL;
        auto* created = CreateVertexBuffer(SHADER_BUFFER_TYPE_DYNAMIC, format, bytes / layout.Stride(), nullptr);
        buffer.reset(static_cast<SourceVertexBuffer*>(created));
    }
    return buffer.get();
}

IIndexBuffer* ShaderDevice::GetDynamicIndexBuffer(MaterialIndexFormat_t format, bool)
{
    if (format != MATERIAL_INDEX_FORMAT_16BIT && format != MATERIAL_INDEX_FORMAT_32BIT)
        return nullptr;
    auto& buffer = m_dynamicIndices[format];
    if (!buffer)
    {
        auto* created = CreateIndexBuffer(SHADER_BUFFER_TYPE_DYNAMIC, format, INDEX_BUFFER_SIZE, nullptr);
        buffer.reset(static_cast<SourceIndexBuffer*>(created));
    }
    return buffer.get();
}

void ShaderDevice::EnableNonInteractiveMode(MaterialNonInteractiveMode_t mode, ShaderNonInteractiveInfo_t* info)
{
    m_loadingFrame.Configure(m_device, mode, info);
}

void ShaderDevice::RefreshFrontBufferNonInteractive()
{
    if (!m_loadingFrame.Draw(m_device, GetTickCount64()))
    {
        Present();
        return;
    }
    if (FAILED(m_device.Present(m_vsync)))
        OutputDebugStringA("Source DX11 loading frame present failed.\n");
}

void ShaderDevice::HandleThreadEvent(uint32 event)
{
    if (event == SHADER_THREAD_OTHER_APP_START || event == SHADER_THREAD_OTHER_APP_END ||
        event == SHADER_THREAD_RELEASE_RESOURCES)
    {
        m_device.RequestRestore();
        m_checkWindowAt = 0;
    }
    if (event == SHADER_THREAD_RESET_RENDER_STATE && m_shaderAPI)
    {
        m_shaderAPI->ResetRenderState(false);
        return;
    }
    if (event == SHADER_THREAD_RELEASE_RESOURCES || event == SHADER_THREAD_OTHER_APP_START ||
        event == SHADER_THREAD_RESET_RENDER_STATE || event == SHADER_THREAD_EVICT_RESOURCES)
        ReleaseResources();
    else if (event == SHADER_THREAD_ACQUIRE_RESOURCES || event == SHADER_THREAD_OTHER_APP_END || event == SHADER_THREAD_DEVICE_LOST)
        ReacquireResources();
}
}
