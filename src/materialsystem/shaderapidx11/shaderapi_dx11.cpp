// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_device.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "scp_local_lights.h"
// ---> Chest-Software
#include "d3d11_hardware_config.h"
#include "d3d11_shader_api.h"
#include "d3d11_material_pipeline.h"
#include "d3d11_shader_device.h"
#include "d3d11_shader_shadow.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>

#include "filesystem.h"
#include "icvar.h"
#include "tier1/tier1.h"
#include "tier1/convar.h"

#include "shaderapi/IShaderDevice.h"
#include "materialsystem/imaterialsystem.h"
#include "tier1/KeyValues.h"

namespace
{
void DX11StartupTrace(const char* format, ...)
{
    if (!std::getenv("SCP_DX11_STARTUP_TRACE"))
        return;
    FILE* file = nullptr;
    if (fopen_s(&file, "dx11-startup-trace.log", "a") != 0 || !file)
        return;
    va_list args;
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
    fputc('\n', file);
    fclose(file);
}

using Microsoft::WRL::ComPtr;
using scp::dx11::Device;

class TextureInfo final : public IDebugTextureInfo
{
public:
    explicit TextureInfo(Device& device) : m_device(device) {}
    ~TextureInfo() { Clear(); }
    void Clear()
    {
        if (m_list)
            m_list->deleteThis();
        m_list = nullptr;
    }

    void EnableDebugTextureList(bool enabled) override
    {
        if (enabled != m_enabled)
        {
            Clear();
            m_enabled = enabled;
            auto* textures = m_device.GetTextures();
            m_start = textures ? textures->frame : 0;
        }
    }
    void EnableGetAllTextures(bool all) override
    {
        if (m_all != all)
            Clear();
        m_all = all;
    }
    KeyValues* GetDebugTextureList() override
    {
        auto* textures = m_device.GetTextures();
        if (!IsDebugTextureListFresh())
            return nullptr;
        if (m_list && m_frame == textures->frame)
            return m_list;
        Clear();
        m_frame = textures->frame;
        m_list = new KeyValues("TextureList");
        textures->VisitTextures([&](const char* name, UINT width, UINT height, ImageFormat fmt, unsigned binds) {
            if (!m_all && !binds)
                return;
            auto* item = new KeyValues("Texture");
            item->SetString("Name", *name ? name : "<unnamed>");
            item->SetInt("Width", width);
            item->SetInt("Height", height);
            item->SetInt("Format", fmt);
            item->SetInt("Binds", binds);
            m_list->AddSubKey(item);
        });
        return m_list;
    }
    int GetTextureMemoryUsed(TextureMemoryType type) override
    {
        auto* textures = m_device.GetTextures();
        return textures ? textures->MemoryUsed(type) : 0;
    }
    bool IsDebugTextureListFresh(int frames = 1) override
    {
        auto* textures = m_device.GetTextures();
        return m_enabled && frames > 0 && textures && textures->frame != m_start;
    }
    bool SetDebugTextureRendering(bool enabled) override
    {
        auto* textures = m_device.GetTextures();
        return textures && std::exchange(textures->debugRendering, enabled);
    }
private:
    Device& m_device;
    KeyValues* m_list = nullptr;
    unsigned m_start = 0, m_frame = 0;
    bool m_enabled = false, m_all = false;
};

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
class DeviceManager final : public IShaderDeviceMgr, public IScpLocalLights
// ---> Chest-Software
{
public:
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Private extension of PS b3. Keep the public client and SSR layout intact.
    struct LightUpload {
        ScpLocalFrame view;
        float tint[96][4];
        unsigned cells[12][16][16][4];
    };
    static void BinLights(LightUpload &data){
        const auto &view=data.view;
        const bool clustered=view.lights[1].extra[1]>0;
        for(int i=0;i<96 && i<view.count;++i){
            const auto &l=view.lights[i];
            auto &t=data.tint[i];
            const float *e=l.energy;
            float spread=std::max({e[0],e[1],e[2]})-std::min({e[0],e[1],e[2]});
            float neutral=std::max(0.f,1.f-3*spread);
            t[0]=e[0]*(1-.21f*neutral);t[1]=e[1]*(1-.08f*neutral);t[2]=e[2];
            t[3]=1.f/std::max(1.f,l.position[3]*l.position[3]);
            if(!clustered)continue;
            // Conservative squared distance from the emitter to each cell.
            // First and last intervals are open to infinity on the outside.
            float dist[3][16];
            int lo[3],hi[3];
            for(int k=0;k<3;k++){
                int n=k==2?12:16;
                float step=k==2?40.f:64.f;
                float base=view.lights[0].extra[1+k]-step*(n/2);
                lo[k]=n;hi[k]=-1;
                for(int j=0;j<n;j++){
                    float a=j?base+step*j-1:-1.e30f;
                    float b=j+1<n?base+step*(j+1)+1:1.e30f;
                    if(b<l.lo[k]-12 || a>l.hi[k]+12)continue;
                    float delta=std::max(0.f,std::max(a-l.position[k],l.position[k]-b));
                    dist[k][j]=delta*delta;
                    lo[k]=std::min(j,lo[k]);hi[k]=j;
                }
            }
            float radius2=l.position[3]*l.position[3];
            for(int z=lo[2];z<=hi[2];z++)for(int y=lo[1];y<=hi[1];y++){
                float remaining=radius2-dist[2][z]-dist[1][y];
                if(remaining<=0)continue;
                for(int x=lo[0];x<=hi[0];x++)
                    if(dist[0][x]<remaining)data.cells[z][y][x][i/32]|=1u<<(i%32);
            }
        }
    }
    void Submit(ScpLocalFrame frame) override
    {
        static_assert(sizeof(ScpLocalFrame)==16*(3+6*96+144+32));
        auto *device=m_device.GetDevice();
        if(!device)return;
        auto *ctx=m_device.GetContext(); // flush any outstanding batch
        if(!ctx)return;
        if(!m_device.lightGrid){
            D3D11_BUFFER_DESC desc={};
            static_assert(sizeof(LightUpload)<=65536);
            desc.ByteWidth=sizeof(LightUpload);
            desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(device->CreateBuffer(&desc,nullptr,m_device.lightGrid.GetAddressOf())))return;
        }
        LightUpload upload={};
        upload.view=frame;
        BinLights(upload);
        ctx->UpdateSubresource(m_device.lightGrid.Get(),0,nullptr,&upload,0,0);
    }
    // ---> Chest-Software
    DeviceManager() { m_shaderDevice.SetShaderAPI(&m_api); }

    bool Connect(CreateInterfaceFn factory) override
    {
        g_pCVar = factory ? static_cast<ICvar*>(factory(CVAR_INTERFACE_VERSION, nullptr)) : nullptr;
        ConVar_Register();
        m_materials.SetFilesystem(factory ? static_cast<IFileSystem*>(factory(FILESYSTEM_INTERFACE_VERSION, nullptr)) : nullptr);
        m_api.Connect(factory);
        return true;
    }
    void Disconnect() override
    {
        ConVar_Unregister();
        g_pCVar = nullptr;
        m_api.Connect(nullptr);
        m_materials.SetFilesystem(nullptr);
    }

    void* QueryInterface(const char* name) override
    {
        if (!name)
            return nullptr;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if (std::strcmp(name, "ScpLocalLights002")==0) return static_cast<IScpLocalLights*>(this);
        // ---> Chest-Software
        if (std::strcmp(name, "ScpScreenFX002") == 0 || std::strcmp(name, "ScpScreenFX003") == 0 || std::strcmp(name, "ScpScreenFX004") == 0 || std::strcmp(name, "ScpScreenFX005") == 0)
            return m_api.Effects();
        if (std::strcmp(name, DEBUG_TEXTURE_INFO_VERSION) == 0)
            return static_cast<IDebugTextureInfo*>(&m_textureInfo);
        if (std::strcmp(name, SHADER_DEVICE_MGR_INTERFACE_VERSION) == 0)
            return static_cast<IShaderDeviceMgr*>(this);
        if (std::strcmp(name, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION) == 0)
            return static_cast<IMaterialSystemHardwareConfig*>(&m_hardware);
        if (std::strcmp(name, SHADER_DEVICE_INTERFACE_VERSION) == 0)
            return static_cast<IShaderDevice*>(&m_shaderDevice);
        if (std::strcmp(name, SHADERSHADOW_INTERFACE_VERSION) == 0)
            return static_cast<IShaderShadow*>(&m_shadow);
        if (std::strcmp(name, SHADERAPI_INTERFACE_VERSION) == 0)
            return static_cast<IShaderAPI*>(&m_api);
        if (std::strcmp(name, SHADERDYNAMIC_INTERFACE_VERSION) == 0)
            return static_cast<IShaderDynamicAPI*>(&m_api);
        return nullptr;
    }

    InitReturnVal_t Init() override
    {
        if (m_factory)
            return INIT_OK;
        HRESULT result = CreateDXGIFactory1(IID_PPV_ARGS(m_factory.GetAddressOf()));
        return SUCCEEDED(result) ? INIT_OK : INIT_FAILED;
    }

    void Shutdown() override
    {
        m_textureInfo.EnableDebugTextureList(false);
        m_materials.ReleaseDevice();
        m_shaderDevice.Reset();
        m_api.ResetDeviceState();
        m_device = Device{};
        m_window = nullptr;
        m_activeAdapter = -1;
        m_hardware.SetAdapterMemory(0);
        m_factory.Reset();
    }

    int GetAdapterCount() const override
    {
        int count = 0;
        while (FindAdapter(count))
            ++count;
        return count;
    }

    void GetAdapterInfo(int adapterIndex, MaterialAdapterInfo_t& info) const override
    {
        info = {};
        auto adapter = FindAdapter(adapterIndex);
        DXGI_ADAPTER_DESC1 description{};
        if (!adapter || FAILED(adapter->GetDesc1(&description)))
            return;

        if (!WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, info.m_pDriverName,
                static_cast<int>(sizeof(info.m_pDriverName)), nullptr, nullptr))
            info.m_pDriverName[0] = '\0';
        info.m_VendorID = description.VendorId;
        info.m_DeviceID = description.DeviceId;
        info.m_SubSysID = description.SubSysId;
        info.m_Revision = description.Revision;
        // This field is the Source material feature level, expressed in Source's legacy scale.
        info.m_nDXSupportLevel = 95;
        info.m_nMaxDXSupportLevel = 95;
    }

    bool GetRecommendedConfigurationInfo(int, int, KeyValues*) override { return false; }

    int GetModeCount(int adapter) const override
    {
        return static_cast<int>(ListModes(adapter).size());
    }

    void GetModeInfo(ShaderDisplayMode_t* info, int adapter, int index) const override
    {
        if (!info)
            return;

        *info = ShaderDisplayMode_t{};
        auto modes = ListModes(adapter);
        if (index < 0 || static_cast<size_t>(index) >= modes.size())
            return;

        const auto& mode = modes[index];
        info->m_nWidth = static_cast<int>(mode.Width);
        info->m_nHeight = static_cast<int>(mode.Height);
        info->m_Format = IMAGE_FORMAT_BGRX8888;
        info->m_nRefreshRateNumerator = static_cast<int>(mode.RefreshRate.Numerator);
        info->m_nRefreshRateDenominator = static_cast<int>(mode.RefreshRate.Denominator);
    }

    void GetCurrentModeInfo(ShaderDisplayMode_t* info, int adapter) const override
    {
        if (!info)
            return;
        *info = ShaderDisplayMode_t{};

        auto output = FindOutput(adapter);
        DXGI_OUTPUT_DESC description{};
        DEVMODEW desktop{};
        desktop.dmSize = sizeof(desktop);
        if (!output || FAILED(output->GetDesc(&description)) ||
            !EnumDisplaySettingsW(description.DeviceName, ENUM_CURRENT_SETTINGS, &desktop))
            return;

        info->m_nWidth = static_cast<int>(desktop.dmPelsWidth);
        info->m_nHeight = static_cast<int>(desktop.dmPelsHeight);
        info->m_Format = IMAGE_FORMAT_BGRX8888;
        info->m_nRefreshRateNumerator = static_cast<int>(desktop.dmDisplayFrequency);
        info->m_nRefreshRateDenominator = 1;
    }

    bool SetAdapter(int adapter, int) override
    {
        auto hardwareAdapter = FindAdapter(adapter);
        DXGI_ADAPTER_DESC1 desc{};
        if (!hardwareAdapter || FAILED(hardwareAdapter->GetDesc1(&desc)))
            return false;
        // Source enumerates display modes before the first SetMode.
        if (!m_window)
            m_shaderDevice.SelectAdapter(adapter);
        m_hardware.SetAdapterMemory(desc.DedicatedVideoMemory);
        return true;
    }

    CreateInterfaceFn SetMode(void* window, int adapterIndex, const ShaderDeviceInfo_t& mode) override;

    void AddModeChangeCallback(ShaderModeChangeCallbackFunc_t callback) override
    {
        if (callback && std::find(m_callbacks.begin(), m_callbacks.end(), callback) == m_callbacks.end())
            m_callbacks.push_back(callback);
    }

    void RemoveModeChangeCallback(ShaderModeChangeCallbackFunc_t callback) override
    {
        const auto match = std::find(m_callbacks.begin(), m_callbacks.end(), callback);
        if (match != m_callbacks.end())
            m_callbacks.erase(match);
    }

    Device& NativeDevice() { return m_device; }
    scp::dx11::INativeMaterialPipeline& NativeMaterials() { return m_materials; }

private:
    ComPtr<IDXGIAdapter1> FindAdapter(int index) const
    {
        ComPtr<IDXGIAdapter1> adapter;
        if (m_factory && index >= 0)
            m_factory->EnumAdapters1(static_cast<UINT>(index), adapter.GetAddressOf());
        return adapter;
    }

    ComPtr<IDXGIOutput> FindOutput(int index) const
    {
        ComPtr<IDXGIOutput> output;
        if (auto adapter = FindAdapter(index == -1 ? m_shaderDevice.GetCurrentAdapter() : index))
            adapter->EnumOutputs(0, output.GetAddressOf());
        return output;
    }

    std::vector<DXGI_MODE_DESC> ListModes(int adapter) const
    {
        constexpr auto format = DXGI_FORMAT_R8G8B8A8_UNORM;
        auto output = FindOutput(adapter);
        UINT count = 0;
        if (!output || FAILED(output->GetDisplayModeList(format, 0, &count, nullptr)) || !count)
            return {};

        std::vector<DXGI_MODE_DESC> modes(count);
        if (FAILED(output->GetDisplayModeList(format, 0, &count, modes.data())))
            return {};
        modes.resize(count);
        return modes;
    }

    ComPtr<IDXGIFactory1> m_factory;
    Device m_device;
    TextureInfo m_textureInfo{m_device};
    scp::dx11::HardwareConfig m_hardware{m_device};
    scp::dx11::ShaderDevice m_shaderDevice{m_device};
    scp::dx11::MaterialPipeline m_materials{m_device};
    scp::dx11::ShaderShadow m_shadow;
    scp::dx11::ShaderAPI m_api{m_device, m_shaderDevice, *this, m_shadow, m_materials, m_hardware};
    HWND m_window = nullptr;
    int m_activeAdapter = -1;
    UINT m_bufferCount = 0;
    std::vector<ShaderModeChangeCallbackFunc_t> m_callbacks;
};

DeviceManager manager;

void* NativeFactory(const char* name, int* result)
{
    // Internal entry point for the native backend until the Source shader interfaces are implemented.
    void* value = name && std::strcmp(name, "SCPD3D11Device001") == 0 ? &manager.NativeDevice() : nullptr;
    if (!value)
        value = manager.QueryInterface(name);
    if (name && std::strcmp(name, scp::dx11::NativeMaterialPipelineVersion) == 0)
        value = &manager.NativeMaterials();
    if (result)
        *result = value ? IFACE_OK : IFACE_FAILED;
    return value;
}

CreateInterfaceFn DeviceManager::SetMode(void* window, int adapterIndex, const ShaderDeviceInfo_t& mode)
{
    const auto hwnd = static_cast<HWND>(window);
    const auto& display = mode.m_DisplayMode;
    if (!hwnd ||
        mode.m_nVersion != SHADER_DEVICE_INFO_VERSION || display.m_nVersion != SHADER_DISPLAY_MODE_VERSION ||
        display.m_nWidth < 0 || display.m_nHeight < 0 ||
        mode.m_nBackBufferCount < 0 || mode.m_nBackBufferCount > 2)
        return nullptr;

    UINT width = static_cast<UINT>(display.m_nWidth);
    UINT height = static_cast<UINT>(display.m_nHeight);
    if (!width && !height)
    {
        RECT client{};
        if (!GetClientRect(hwnd, &client) || client.right <= client.left || client.bottom <= client.top)
            return nullptr;
        width = static_cast<UINT>(client.right - client.left);
        height = static_cast<UINT>(client.bottom - client.top);
    }
    if (!width || !height)
        return nullptr;

    auto adapter = FindAdapter(adapterIndex);
    DXGI_ADAPTER_DESC1 adapterDesc{};
    if (!adapter || FAILED(adapter->GetDesc1(&adapterDesc)))
        return nullptr;
    const UINT buffers = mode.m_nBackBufferCount == 2 ? 3 : 2;

    // The engine callback touches the client DLL, which is not loaded during
    // initial device creation. Only notify on a change to an existing mode.
    const bool notify = m_window && (hwnd != m_window || width != m_device.Width() || height != m_device.Height());
    HRESULT result;
    m_materials.InvalidateLists();
    if (hwnd == m_window)
    {
        if (adapterIndex != m_activeAdapter || buffers != m_bufferCount)
            return nullptr;
        m_api.Effects()->ReleaseFX();
        result = m_device.Resize(width, height);
    }
    else
    {
        Device device;
        result = device.Create(hwnd, adapter.Get(), width, height, buffers);
        if (SUCCEEDED(result))
        {
            m_materials.ReleaseDevice();
            m_shaderDevice.Reset();
            m_api.ResetDeviceState();
            m_device = std::move(device);
            m_textureInfo.Clear();
            m_api.SetToneMappingScaleLinear(Vector(1, 1, 1));
            m_window = hwnd;
            m_activeAdapter = adapterIndex;
            m_bufferCount = buffers;
        }
    }
    if (FAILED(result))
        return nullptr;

    result = m_device.SetFullscreen(!mode.m_bWindowed, width, height);
    if (FAILED(result))
        return nullptr;
    m_hardware.SetAdapterMemory(adapterDesc.DedicatedVideoMemory);
    m_shaderDevice.Configure(hwnd, adapterIndex, mode.m_bWaitForVSync, adapterDesc.Description);
    m_shaderDevice.SetFullscreen(!mode.m_bWindowed);
    ShaderViewport_t viewport;
    viewport.Init(0, 0, m_device.Width(), m_device.Height());
    m_api.SetViewports(1, &viewport);
    m_api.SetRenderTarget(SHADER_RENDERTARGET_BACKBUFFER, SHADER_RENDERTARGET_DEPTHBUFFER);
    if (notify)
    {
        const auto callbacks = m_callbacks;
        for (auto callback : callbacks)
            callback();
    }
    return NativeFactory;
}
}

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* result)
{
    void* value = manager.QueryInterface(name);
    if (result)
        *result = value ? IFACE_OK : IFACE_FAILED;
    return value;
}
