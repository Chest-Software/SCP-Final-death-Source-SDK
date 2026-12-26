// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <array>
#include <memory>

#include "d3d11_device.h"
#include "d3d11_geometry_buffer.h"
#include "d3d11_loading_frame.h"
#include "shaderapi/IShaderDevice.h"

namespace scp::dx11
{
class ShaderAPI;
class ShaderDevice final : public IShaderDevice
{
public:
    explicit ShaderDevice(Device& device) : m_device(device) {}
    void Configure(HWND window, int adapter, bool vsync, const wchar_t* displayName);
    void Reset();
    void ResetDynamicBuffers();
    LoadingFrame& ScreenPass() { return m_loadingFrame; }
    void SetShaderAPI(ShaderAPI* api) { m_shaderAPI = api; }

    void ReleaseResources() override;
    void ReacquireResources() override;
    ImageFormat GetBackBufferFormat() const override { return IMAGE_FORMAT_RGBA8888; }
    void GetBackBufferDimensions(int& width, int& height) const override;
    void SetFullscreen(bool fullscreen) { m_fullscreen = fullscreen; m_checkWindowAt = 0; }
    bool ShouldRestorePresentation();
    bool FullscreenRequested() const { return m_fullscreen; }
    HWND Window() const { return m_window; }
    void SelectAdapter(int adapter) { m_adapter = adapter; }
    int GetCurrentAdapter() const override { return m_adapter; }
    bool IsUsingGraphics() const override { return m_device.GetDevice() != nullptr; }
    void SpewDriverInfo() const override;
    int StencilBufferBits() const override { return 8; }
    bool IsAAEnabled() const override { return m_device.HasMSAA(); }
    void Present() override;
    void GetWindowSize(int& width, int& height) const override;
    void SetHardwareGammaRamp(float gamma, float tvMin, float tvMax, float tvExponent, bool tvEnabled) override;
    bool AddView(void* window) override { return window && window == m_window; }
    void RemoveView(void* window) override;
    void SetView(void* window) override;
    IShaderBuffer* CompileShader(const char* program, size_t bytes, const char* version) override;
    VertexShaderHandle_t CreateVertexShader(IShaderBuffer* buffer) override;
    void DestroyVertexShader(VertexShaderHandle_t handle) override;
    GeometryShaderHandle_t CreateGeometryShader(IShaderBuffer* buffer) override;
    void DestroyGeometryShader(GeometryShaderHandle_t handle) override;
    PixelShaderHandle_t CreatePixelShader(IShaderBuffer* buffer) override;
    void DestroyPixelShader(PixelShaderHandle_t handle) override;
    IMesh* CreateStaticMesh(VertexFormat_t vertexFormat, const char* group, IMaterial* material) override;
    void DestroyStaticMesh(IMesh* mesh) override;
    IVertexBuffer* CreateVertexBuffer(ShaderBufferType_t type, VertexFormat_t format, int count, const char* group) override;
    void DestroyVertexBuffer(IVertexBuffer* buffer) override;
    IIndexBuffer* CreateIndexBuffer(ShaderBufferType_t type, MaterialIndexFormat_t format, int count, const char* group) override;
    void DestroyIndexBuffer(IIndexBuffer* buffer) override;
    IVertexBuffer* GetDynamicVertexBuffer(int stream, VertexFormat_t format, bool buffered) override;
    IIndexBuffer* GetDynamicIndexBuffer(MaterialIndexFormat_t format, bool buffered) override;
    void EnableNonInteractiveMode(MaterialNonInteractiveMode_t mode, ShaderNonInteractiveInfo_t* info) override;
    void RefreshFrontBufferNonInteractive() override;
    void HandleThreadEvent(uint32 event) override;
    char* GetDisplayDeviceName() override { return m_displayName; }

private:
    Device& m_device;
    ShaderAPI* m_shaderAPI = nullptr;
    LoadingFrame m_loadingFrame;
    bool m_fullscreen = false;
    ULONGLONG m_checkWindowAt = 0;
    HWND m_window = nullptr;
    int m_adapter = 0;
    bool m_vsync = false;
    char m_displayName[MATERIAL_ADAPTER_NAME_LENGTH]{};
    std::array<std::unique_ptr<SourceVertexBuffer>, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT> m_dynamicVertices;
    std::array<std::unique_ptr<SourceIndexBuffer>, 2> m_dynamicIndices;
};
}
