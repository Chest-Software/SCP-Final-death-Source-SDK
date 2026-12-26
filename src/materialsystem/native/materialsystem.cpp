// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "context.h"
#include "identity_color.h"
#include "video_controls.h"
#include "../shaderapidx11/d3d11_failure_log.h"
#include "shaderapi/ishadershadow.h"
#include <filesystem>
#include <mutex>
#include <atomic>
extern "C" IMAGE_DOS_HEADER __ImageBase;

// Required by the SDK bitmap library for file-backed image operations.
IFileSystem* g_pFullFileSystem = nullptr;

namespace
{
void Texture::DeleteIfUnreferenced()
{
    if (refs || renderTarget || !IsProcedural()) return;
    // Material variables and render contexts can still point at a cached
    // texture. Detach the procedural producer now and reclaim storage when
    // ClearAssets destroys the cache.
    SetTextureRegenerator(nullptr);
}

template<class Fn> struct Callbacks
{
    std::vector<Fn> list;
    void Add(Fn fn)
    {
        if (fn && std::find(list.begin(), list.end(), fn) == list.end()) list.push_back(fn);
    }
    void Remove(Fn fn) { list.erase(std::remove(list.begin(), list.end(), fn), list.end()); }
    template<class... Args> void Notify(Args... args)
    {
        auto current = list;
        for (auto fn : current) fn(args...);
    }
};

class MaterialSystem final : public HardwareContext
{
    Callbacks<MaterialBufferReleaseFunc_t> release;
    Callbacks<MaterialBufferRestoreFunc_t> restore;
    Callbacks<ModeChangeCallbackFunc_t> modeChange;
    bool released = false;
    IdentityColor grading;
    std::recursive_mutex materialLock;
    std::atomic<DWORD> submissionThread{0};
    Texture* loading[MATERIAL_NON_INTERACTIVE_MODE_COUNT]{};
    ShaderNonInteractiveInfo_t loadingInfo{};
    HMODULE module = nullptr;
    CreateInterfaceFn backend = nullptr, host = nullptr, cvars = nullptr;
    IMaterialProxyFactory* proxies = nullptr;
    IShaderDeviceMgr* manager = nullptr;
    IShaderDevice* device = nullptr;
    Material* bound = nullptr;
    void* currentProxy = nullptr;
    Texture* customLight = nullptr;
    enum PassBlend { Opaque, AlphaBlend, Additive, BlendCount };
    StateSnapshot_t textured = -1, lightmapped = -1, modulateDecal = -1;
    StateSnapshot_t shadowMask = -1, shadowReceiver = -1;
    StateSnapshot_t unlit[2][BlendCount] = {{-1,-1,-1},{-1,-1,-1}};
    StateSnapshot_t model[2][BlendCount] = {{-1,-1,-1},{-1,-1,-1}};
    MaterialMatrixMode_t matrixMode = MATERIAL_MODEL;
    int currentPage = MATERIAL_SYSTEM_LIGHTMAP_PAGE_WHITE;
    void* activeWindow = nullptr;
    VideoControls controls;
    MaterialSystem_Config_t config;
    int adapter = 0, flags = 0;
    int references = 0, renderDepth = 0;
    bool connected = false, selected = true, inFrame = false;
    static void* Services(const char* name, int* status);
    void ReleaseModResources()
    {
        if (inFrame) EndFrame();
        EnableNonInteractiveMode(MATERIAL_NON_INTERACTIVE_MODE_NONE);
        std::fill_n(loading, MATERIAL_NON_INTERACTIVE_MODE_COUNT, nullptr);
        loadingInfo = {};
        if (api) Bind(nullptr, nullptr);
        bound = nullptr;
        currentProxy = nullptr;
        currentPage = MATERIAL_SYSTEM_LIGHTMAP_PAGE_WHITE;
        customLight = nullptr;
        renderDepth = 0;
        ResetLevelContextState();
        ResetTargets();
        ClearLighting();
        ClearAssets();
    }
    void RecordActiveConfig(const MaterialSystem_Config_t& next)
    {
        const int requestedSamples=next.m_nAASamples;
        config = next;
        // The flip chain stays at 1x. The next BeginFrame creates only the
        // supported offscreen scene targets, without resizing the window.
        config.m_nAASamples = 1;
        config.m_nAAQuality = 0;
        for (int count : {8,4,2})
            if (requestedSamples >= count && SupportsMSAAMode(count))
            {
                config.m_nAASamples = count;
                break;
            }
        ApplyFileSampling(config);
        GetBackBufferDimensions(config.m_VideoMode.m_Width, config.m_VideoMode.m_Height);
        config.m_VideoMode.m_Format = GetBackBufferFormat();
    }

public:
    bool Connect(CreateInterfaceFn factory) override
    {
        MaterialTrace("Connect");
        if (connected) return host == factory;
        host = factory;
        InitialDisplayMode(config);
        controls.Connect(factory);
        files = factory ? static_cast<IFileSystem*>(factory(FILESYSTEM_INTERFACE_VERSION, nullptr)) : nullptr;
        g_pFullFileSystem = files;
        connected = true;
        return true;
    }

    void SetShaderAPI(const char* name) override
    {
        MaterialTrace("SetShaderAPI", name);
        if (!module)
            selected = !name || !*name || !_stricmp(name, "shaderapidx11") || !_stricmp(name, "shaderapidx11.dll") ||
                !_stricmp(name, "shaderapidx9") || !_stricmp(name, "shaderapidx9.dll");
        // The engine queries hardware capabilities before Connect and Init.
        if (selected) LoadBackend();
    }

    void SetAdapter(int index, int options) override
    {
        if (!device && (!manager || manager->SetAdapter(index, options)))
        {
            adapter = index;
            flags = options;
        }
    }

    bool LoadBackend()
    {
        if (backend) return true;
        // Both the game and probe must use the backend paired with this module.
        wchar_t file[32768];
        DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), file, ARRAYSIZE(file));
        if (!length || length >= ARRAYSIZE(file)) return false;
        auto renderer = std::filesystem::path(file).parent_path() / L"shaderapidx11.dll";
        module = LoadLibraryExW(renderer.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module)
        {
            const auto code=GetLastError();
            scp::dx11::ReportRendererFailure("MaterialSystem::LoadBackend",code ? HRESULT_FROM_WIN32(code) : E_FAIL,"could not open adjacent shaderapidx11.dll");
            return false;
        }
        backend = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
        if (backend) return true;
        scp::dx11::ReportRendererFailure("MaterialSystem::LoadBackend",E_NOINTERFACE,"ShaderAPI CreateInterface export missing");
        FreeLibrary(module);
        module = nullptr;
        return false;
    }

    InitReturnVal_t Init() override
    {
        MaterialTrace("Init");
        if (manager) return INIT_OK;
        if (!connected || !selected || !LoadBackend()) return INIT_FAILED;
        auto* mgr = backend ? static_cast<IShaderDeviceMgr*>(backend(SHADER_DEVICE_MGR_INTERFACE_VERSION, nullptr)) : nullptr;
        if (mgr && mgr->Connect(Services))
        {
            if (mgr->Init() == INIT_OK)
            {
                if (mgr->SetAdapter(adapter, flags))
                {
                    manager = mgr;
                    submissionThread.store(GetCurrentThreadId());
                    MaterialTrace("InitOK");
                    return INIT_OK;
                }
                mgr->Shutdown();
            }
            mgr->Disconnect();
        }
        backend = nullptr;
        FreeLibrary(module);
        module = nullptr;
        return INIT_FAILED;
    }

    CreateInterfaceFn Init(const char* name, IMaterialProxyFactory* factory,
                           CreateInterfaceFn filesystem, CreateInterfaceFn variables) override
    {
        if (manager || !Connect(filesystem)) return nullptr;
        SetShaderAPI(name);
        proxies = factory;
        cvars = variables;
        controls.Connect(variables);
        if (Init() == INIT_OK) return backend;
        Disconnect();
        return nullptr;
    }

    void Shutdown() override
    {
        if (!manager)
        {
            if (module) FreeLibrary(module);
            backend = nullptr;
            module = nullptr;
            return;
        }
        ReleaseModResources();
        textured = lightmapped = modulateDecal = -1;
        shadowMask = shadowReceiver = -1;
        for (auto& row : unlit) std::fill(std::begin(row), std::end(row), -1);
        for (auto& row : model) std::fill(std::begin(row), std::end(row), -1);
        matrixMode = MATERIAL_MODEL;
        submissionThread.store(0);
        manager->Shutdown();
        manager->Disconnect();
        api = nullptr;
        device = nullptr;
        activeWindow = nullptr;
        renderDepth = 0;
        manager = nullptr;
        backend = nullptr;
        FreeLibrary(module);
        module = nullptr;
        config = MaterialSystem_Config_t{};
    }

    void Disconnect() override
    {
        Shutdown();
        controls.Disconnect();
        release.list.clear();
        restore.list.clear();
        modeChange.list.clear();
        released = false;
        connected = false;
        selected = true;
        adapter = flags = 0;
        host = cvars = nullptr;
        files = nullptr;
        g_pFullFileSystem = nullptr;
        proxies = nullptr;
    }

    void* QueryInterface(const char* name) override
    {
        if (!name) return nullptr;
        MaterialTrace("Query", name);
        if (!std::strcmp(name, COLORCORRECTION_INTERFACE_VERSION))
            return static_cast<IColorCorrectionSystem*>(&grading);
        if (!std::strcmp(name, MATERIAL_SYSTEM_INTERFACE_VERSION))
            return static_cast<IMaterialSystem*>(this);
        return backend ? backend(name, nullptr) : nullptr;
    }

    IMaterialProxyFactory* GetMaterialProxyFactory() override { return proxies; }
    void ModInit() override
    {
        MaterialTrace("ModInit");
        if (api) PrepareErrorMaterial();
        CacheUsedMaterials();
    }
    void ModShutdown() override
    {
        MaterialTrace("ModShutdown");
        ReleaseModResources();
    }
    bool UsingFastClipping() override { return false; }
    void EnableColorCorrection(bool enable) override { grading.EnableColorCorrection(enable); }
    void ResetLookupWeights() override { grading.ResetLookupWeights(); }
    ColorCorrectionHandle_t AddLookup(const char* name) override { return grading.AddLookup(name); }
    bool RemoveLookup(ColorCorrectionHandle_t h) override { return grading.RemoveLookup(h); }
    void LockLookup(ColorCorrectionHandle_t h) override { grading.LockLookup(h); }
    void UnlockLookup(ColorCorrectionHandle_t h) override { grading.UnlockLookup(h); }
    void LoadLookup(ColorCorrectionHandle_t h, const char* name) override { grading.LoadLookup(h, name); }
    void SetLookupWeight(ColorCorrectionHandle_t h, float value) override { grading.SetLookupWeight(h, value); }
    void SetResetable(ColorCorrectionHandle_t h, bool value) override { grading.SetResetable(h, value); }
    // VMaterialSystem082 has no D3D11 enumerator. Device selection is explicit.
    RenderBackend_t GetRenderBackend() const override { return RENDER_BACKEND_UNKNOWN; }
    bool SupportsCSAAMode(int, int) override { return false; }
    bool SupportsShadowDepthTextures() override
    {
        return api && api->GetShadowDepthTextureFormat() != IMAGE_FORMAT_UNKNOWN;
    }
    ImageFormat GetShadowDepthTextureFormat() override { return api ? api->GetShadowDepthTextureFormat() : IMAGE_FORMAT_UNKNOWN; }
    ImageFormat GetNullTextureFormat() override { return api ? api->GetNullTextureFormat() : IMAGE_FORMAT_UNKNOWN; }
    void SetNonInteractiveTempFullscreenBuffer(ITexture* t, MaterialNonInteractiveMode_t mode) override
    {
        if (mode >= 0 && mode < MATERIAL_NON_INTERACTIVE_MODE_COUNT) loading[mode] = dynamic_cast<Texture*>(t);
    }
    void SetNonInteractivePacifierTexture(ITexture* t, float x, float y, float size) override
    {
        auto* texture = dynamic_cast<Texture*>(t);
        loadingInfo.m_nPacifierCount = texture && !texture->IsError() ? 1 : 0;
        loadingInfo.m_pPacifierTextures[0] = texture ? texture->handle : INVALID_SHADERAPI_TEXTURE_HANDLE;
        loadingInfo.m_flNormalizedX = x;
        loadingInfo.m_flNormalizedY = y;
        loadingInfo.m_flNormalizedSize = size;
    }
    void EnableNonInteractiveMode(MaterialNonInteractiveMode_t mode) override
    {
        if (!device) return;
        auto* target = mode >= 0 && mode < MATERIAL_NON_INTERACTIVE_MODE_COUNT ? loading[mode] : nullptr;
        loadingInfo.m_hTempFullscreenTexture = target ? target->handle : INVALID_SHADERAPI_TEXTURE_HANDLE;
        const bool content = target || loadingInfo.m_nPacifierCount > 0;
        device->EnableNonInteractiveMode(mode, content ? &loadingInfo : nullptr);
    }
    void RefreshFrontBufferNonInteractive() override { if (device) device->RefreshFrontBufferNonInteractive(); }
    int StencilBufferBits() override { return 8; }
    bool UpdateConfig(bool force) override
    {
        auto next = config;
        const bool changed = controls.ReadConfig(next);
        return changed || force ? OverrideConfig(next,force) : false;
    }
    bool OverrideConfig(const MaterialSystem_Config_t& next, bool force) override
    {
        if (!activeWindow) { config = next; controls.WriteConfig(config); return false; }
        bool changed = next.m_VideoMode.m_Width != config.m_VideoMode.m_Width ||
                       next.m_VideoMode.m_Height != config.m_VideoMode.m_Height ||
                       next.Windowed() != config.Windowed() || next.WaitForVSync() != config.WaitForVSync();
        if (changed || force)
            SetMode(activeWindow, next);
        else
            RecordActiveConfig(next);
        controls.WriteConfig(config);
        // The interface returns "redownload world lightmaps", not "mode
        // change succeeded". SetMode keeps this device and its linear atlas.
        return false;
    }
    void AddReleaseFunc(MaterialBufferReleaseFunc_t fn) override { release.Add(fn); }
    void RemoveReleaseFunc(MaterialBufferReleaseFunc_t fn) override { release.Remove(fn); }
    void AddRestoreFunc(MaterialBufferRestoreFunc_t fn) override { restore.Add(fn); }
    void RemoveRestoreFunc(MaterialBufferRestoreFunc_t fn) override { restore.Remove(fn); }
    void AddModeChangeCallBack(ModeChangeCallbackFunc_t fn) override { modeChange.Add(fn); }
    void RemoveModeChangeCallBack(ModeChangeCallbackFunc_t fn) override { modeChange.Remove(fn); }
    void ReleaseResources() override
    {
        if (!device || released) return;
        released = true;
        release.Notify();
        device->ReleaseResources();
    }
    void ReacquireResources() override
    {
        if (!device || !released) return;
        device->ReacquireResources();
        released = false;
        restore.Notify(0);
    }
    void EvictManagedResources() override { if (api) api->EvictManagedResources(); }
    void HandleDeviceLost() override { if (api) api->HandleDeviceLost(); }
    bool GetRecommendedConfigurationInfo(int level, KeyValues* info) override
    {
        return manager && manager->GetRecommendedConfigurationInfo(adapter, level, info);
    }
    void GetDXLevelDefaults(uint& maxLevel, uint& recommended) override
    {
        auto* hw = GetHardwareConfig(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, nullptr);
        maxLevel = hw ? hw->GetMaxDXSupportLevel() : 0;
        recommended = hw ? hw->GetDXSupportLevel() : 0;
    }
    bool SupportsHDRMode(HDRType_t type) override
    {
        auto* hw = GetHardwareConfig(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, nullptr);
        return hw && hw->SupportsHDRMode(type);
    }
    void SetMaterialProxyFactory(IMaterialProxyFactory* value) override
    {
        if (proxies == value) return;
        UncacheAllMaterials();
        proxies = value;
    }
    MaterialThreadMode_t GetThreadMode() override { return MATERIAL_SINGLE_THREADED; }
    void SetThreadMode(MaterialThreadMode_t, int) override
    {
        // Queue preferences may change during map loading. This backend has
        // only an immediate context; the effective mode never changes. Never
        // hand its context to a requested service thread.
    }
    bool IsRenderThreadSafe() override
    {
        return submissionThread.load() == GetCurrentThreadId();
    }
    void ExecuteQueued() override
    {
        // The immediate context has no pending material call queue. Commands
        // already submitted to D3D are not a CPU call queue; do not fence or
        // re-enter the host's buffered-primitive flush callback here.
    }
    MaterialLock_t Lock() override
    {
        materialLock.lock();
        return reinterpret_cast<MaterialLock_t>(this);
    }
    void Unlock(MaterialLock_t handle) override
    {
        if (handle != reinterpret_cast<MaterialLock_t>(this)) Unsupported("Invalid material lock");
        materialLock.unlock();
    }
    bool SupportsFetch4() override { return api && api->SupportsFetch4(); }
    void ResetTempHWMemory(bool exiting) override
    {
        Flush(false);
        if (exiting) CompactMemory();
    }
    bool AllowThreading(bool, int) override { return false; }
    IMaterialSystemHardwareConfig* GetHardwareConfig(const char* version, int* code) override
    {
        if (backend && version && !std::strcmp(version, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION))
            return static_cast<IMaterialSystemHardwareConfig*>(backend(version, code));
        if (code) *code = IFACE_FAILED;
        return nullptr;
    }

    int GetDisplayAdapterCount() const override { return manager ? manager->GetAdapterCount() : 0; }
    int GetCurrentAdapter() const override { return device ? device->GetCurrentAdapter() : adapter; }
    void GetDisplayAdapterInfo(int index, MaterialAdapterInfo_t& info) const override
    {
        if (manager) manager->GetAdapterInfo(index, info);
        else info = {};
    }
    int GetModeCount(int index) const override { return manager ? manager->GetModeCount(index) : 0; }
    void GetModeInfo(int index, int mode, MaterialVideoMode_t& info) const override
    {
        ShaderDisplayMode_t d;
        if (manager) manager->GetModeInfo(&d, index, mode);
        info = {d.m_nWidth, d.m_nHeight, d.m_Format, d.m_nRefreshRateDenominator ?
            d.m_nRefreshRateNumerator / d.m_nRefreshRateDenominator : 0};
    }
    bool SupportsMSAAMode(int samples) override
    {
        return samples == 0 || samples == 1 || (api && api->SupportsMSAAMode(samples));
    }
    bool AddView(void* hwnd) override { return device && device->AddView(hwnd); }
    void RemoveView(void* hwnd) override { if (device) device->RemoveView(hwnd); }
    void SetView(void* hwnd) override { if (device) device->SetView(hwnd); }
    const MaterialSystem_Config_t& GetCurrentConfigForVideoCard() const override { return config; }
    void GetDisplayMode(MaterialVideoMode_t& mode) const override { mode = config.m_VideoMode; }

    bool SetMode(void* window, const MaterialSystem_Config_t& next) override
    {
        MaterialTrace("SetMode");
        if (!manager || !window || inFrame || renderDepth || !TargetsIdle())
            return false;
        // A different HWND recreates the device and invalidates every cached VTF handle.
        if (activeWindow && window != activeWindow) return false;
        ShaderDeviceInfo_t mode;
        mode.m_DisplayMode.m_nWidth = next.m_VideoMode.m_Width;
        mode.m_DisplayMode.m_nHeight = next.m_VideoMode.m_Height;
        mode.m_DisplayMode.m_Format = next.m_VideoMode.m_Format;
        mode.m_DisplayMode.m_nRefreshRateNumerator = next.m_VideoMode.m_RefreshRate;
        mode.m_DisplayMode.m_nRefreshRateDenominator = next.m_VideoMode.m_RefreshRate ? 1 : 0;
        mode.m_nBackBufferCount = 1;
        mode.m_nAASamples = 1; // Single-sampled swap chain, MSAA is per scene.
        mode.m_bWindowed = next.Windowed();
        mode.m_bWaitForVSync = next.WaitForVSync();
        auto factory = manager->SetMode(window, adapter, mode);
        if (!factory)
        {
            scp::dx11::ReportRendererFailure("MaterialSystem::SetMode",E_FAIL,"renderer rejected the display mode");
            return false;
        }
        device = static_cast<IShaderDevice*>(factory(SHADER_DEVICE_INTERFACE_VERSION, nullptr));
        api = static_cast<IShaderAPI*>(factory(SHADERAPI_INTERFACE_VERSION, nullptr));
        if (!device || !api)
        {
            scp::dx11::ReportRendererFailure("MaterialSystem::SetMode",E_NOINTERFACE,"ShaderDevice or ShaderAPI not available");
            return false;
        }
        if (textured < 0 || lightmapped < 0 || modulateDecal < 0 || shadowMask < 0 ||
            shadowReceiver < 0 || unlit[1][Additive] < 0 || model[1][Additive] < 0)
        {
            auto* shadow = static_cast<IShaderShadow*>(factory(SHADERSHADOW_INTERFACE_VERSION, nullptr));
            if (!shadow) return false;
            shadow->SetDefaultState();
            shadow->EnableCulling(false);
            shadow->EnableTexture(SHADER_SAMPLER0, true);
            int dims = 2;
            shadow->VertexShaderVertexFormat(VERTEX_POSITION, 1, &dims, 0);
            shadow->SetVertexShader("scp_textured_vs", 0);
            shadow->SetPixelShader("scp_textured_ps", 0);
            textured = api->TakeSnapshot();
            if (textured < 0) return false;
            int worldDims[] = {2, 2};
            shadow->VertexShaderVertexFormat(VERTEX_POSITION, 2, worldDims, 0);
            for (int s=1;s<7+probeCount;++s) shadow->EnableTexture(Sampler_t(s),true);
            shadow->EnableSRGBRead(SHADER_SAMPLER0, true);
            // Encoded LDR probes share the base color transfer function.
            // Float HDR cubes have only a linear view. Normal and MRAO stay linear.
            for (int s=7;s<7+probeCount;++s) shadow->EnableSRGBRead(Sampler_t(s), true);
            shadow->EnableSRGBWrite(true);
            shadow->SetVertexShader("scp_world_vs", 0);
            shadow->SetPixelShader("scp_world_ps", 0);
            lightmapped = api->TakeSnapshot();
            if (lightmapped < 0) return false;
            // Source DecalModulate uses gamma-space 2 * source * destination.
            // Preserve the existing depth and destination alpha.
            shadow->SetDefaultState();
            shadow->EnableCulling(false);
            shadow->EnableTexture(SHADER_SAMPLER0, true);
            shadow->EnableDepthWrites(false);
            shadow->EnableAlphaWrites(false);
            shadow->EnablePolyOffset(SHADER_POLYOFFSET_DECAL);
            shadow->EnableBlending(true);
            shadow->BlendFunc(SHADER_BLEND_DST_COLOR, SHADER_BLEND_SRC_COLOR);
            shadow->VertexShaderVertexFormat(VERTEX_POSITION, 1, &dims, 0);
            shadow->SetVertexShader("scp_ui_vs", 0);
            shadow->SetPixelShader("scp_ui_ps", 0);
            modulateDecal = api->TakeSnapshot();
            if (modulateDecal < 0) return false;
            // Project the proxy's atlas rectangle onto the world. The alpha
            // mask darkens existing pixels without overwriting depth or alpha.
            shadow->BlendFunc(SHADER_BLEND_ZERO, SHADER_BLEND_SRC_COLOR);
            shadow->EnableSRGBWrite(true);
            shadow->VertexShaderVertexFormat(VERTEX_POSITION | VERTEX_COLOR, 1, &dims, 0);
            shadow->SetPixelShader("scp_shadow_ps", 0);
            shadowReceiver = api->TakeSnapshot();
            if (shadowReceiver < 0) return false;
            // ShadowBuild accumulates caster opacity in the atlas alpha.
            // Reuse the studio transform, including the bone palette.
            shadow->SetDefaultState();
            shadow->EnableCulling(false);
            shadow->EnableTexture(SHADER_SAMPLER0, true);
            shadow->EnableDepthTest(false);
            shadow->EnableDepthWrites(false);
            shadow->EnableColorWrites(false);
            shadow->EnableAlphaWrites(true);
            shadow->EnableBlending(true);
            shadow->BlendFunc(SHADER_BLEND_ONE, SHADER_BLEND_ONE);
            shadow->VertexShaderVertexFormat(VERTEX_POSITION | VERTEX_NORMAL, 1, &dims, 0);
            shadow->SetVertexShader("scp_model_vs", 0);
            shadow->SetPixelShader("scp_model_ps", 0);
            shadowMask = api->TakeSnapshot();
            if (shadowMask < 0) return false;
            for (int overlay = 0; overlay < 2; ++overlay)
            {
                for (int blend = Opaque; blend < BlendCount; ++blend)
                {
                    shadow->SetDefaultState();
                    shadow->EnableCulling(false);
                    shadow->EnableTexture(SHADER_SAMPLER0, true);
                    shadow->EnableDepthTest(!overlay);
                    shadow->EnableDepthWrites(!overlay && blend == Opaque);
                    shadow->VertexShaderVertexFormat(VERTEX_POSITION, 1, &dims, 0);
                    shadow->SetVertexShader("scp_ui_vs", 0);
                    shadow->SetPixelShader("scp_ui_ps", 0);
                    if (blend != Opaque)
                    {
                        shadow->EnableBlending(true);
                        shadow->BlendFunc(SHADER_BLEND_SRC_ALPHA,
                            blend == Additive ? SHADER_BLEND_ONE : SHADER_BLEND_ONE_MINUS_SRC_ALPHA);
                        shadow->EnableBlendingSeparateAlpha(true);
                        shadow->BlendFuncSeparateAlpha(blend == Additive ? SHADER_BLEND_ZERO : SHADER_BLEND_ONE,
                            blend == Additive ? SHADER_BLEND_ONE : SHADER_BLEND_ONE_MINUS_SRC_ALPHA);
                    }
                    unlit[overlay][blend] = api->TakeSnapshot();
                    if (unlit[overlay][blend] < 0) return false;
                    // Ambient, local lights and decoded COLOR1 are linear.
                    shadow->EnableSRGBRead(SHADER_SAMPLER0, true);
                    shadow->EnableSRGBWrite(true);
                    shadow->VertexShaderVertexFormat(VERTEX_POSITION | VERTEX_NORMAL, 1, &dims, 0);
                    shadow->SetVertexShader("scp_model_vs", 0);
                    shadow->SetPixelShader("scp_model_ps", 0);
                    model[overlay][blend] = api->TakeSnapshot();
                    if (model[overlay][blend] < 0) return false;
                }
            }
        }
        const bool resized = activeWindow && (config.m_VideoMode.m_Width != next.m_VideoMode.m_Width ||
                                               config.m_VideoMode.m_Height != next.m_VideoMode.m_Height);
        activeWindow = window;
        PrepareErrorMaterial();
        CacheUsedMaterials();
        RecordActiveConfig(next);
        if (resized)
        {
            ResizeTargets();
            modeChange.Notify();
        }
        // Ordinary startup receipt: identify the live pair in engine tools
        // without debug flags or observing another process's internals.
        static std::once_flag rendererReceipt;
        std::call_once(rendererReceipt, [] {
            std::fputs("SCP DX11 renderer ready: VMaterialSystem082 paired with DX11 ShaderAPI\n", stderr);
            std::fflush(stderr);
        });
        MaterialTrace("ModeOK");
        return true;
    }

    void GetBackBufferDimensions(int& w, int& h) const override
    {
        if (device) device->GetBackBufferDimensions(w, h);
        else w = h = 0;
    }
    ImageFormat GetBackBufferFormat() const override
    {
        return device ? device->GetBackBufferFormat() : IMAGE_FORMAT_UNKNOWN;
    }
    char* GetDisplayDeviceName() const override
    {
        static char noDevice[] = "";
        return device ? device->GetDisplayDeviceName() : noDevice;
    }
    void BeginFrame(float dt) override
    {
        if (!api || inFrame) return;
        BeginLightingFrame();
        AdvanceExposure(dt);
        CompleteRequests();
        api->BeginFrame();
        inFrame = true;
    }
    bool IsInFrame() const override { return inFrame; }
    void EndFrame() override
    {
        if (!inFrame) return;
        api->EndFrame();
        inFrame = false;
        FinishRenderData();
    }
    void SwapBuffers() override { if (device) device->Present(); }
    void Flush(bool hardware) override
    {
        if (!api) return;
        api->FlushBufferedPrimitives();
        if (hardware) api->FlushHardware();
    }

    // One hardware context owned by this single-threaded module.
    IMatRenderContext* GetRenderContext() override
    {
        if (!api) return nullptr;
        AddRef();
        return static_cast<IMatRenderContext*>(this);
    }
    int AddRef() override { return ++references; }
    int Release() override { return references ? --references : 0; }
    void BeginRender() override { ++renderDepth; }
    void EndRender() override { if (renderDepth) --renderDepth; }
    void MatrixMode(MaterialMatrixMode_t mode) override
    {
        if (mode >= 0 && mode < NUM_MATRIX_MODES) matrixMode = mode;
        if (api) api->MatrixMode(mode);
    }
    void Ortho(double left, double top, double right, double bottom, double nearZ, double farZ) override
    {
        if (!api) return;
        // The prebuilt VGUI surface installs a D3D9 clip-space Y flip before
        // applying its half-pixel, viewport-sized projection. Our top-down
        // D3D11 orthographic projection already accounts for that orientation.
        // Consume only this recognized 2D prefix, not camera/reflection matrices.
        const auto close = [](double a, double b) { return std::abs(a-b) < .0001; };
        if (matrixMode == MATERIAL_PROJECTION && close(left,.5) && close(top,.5) &&
            close(nearZ,-1.) && close(farZ,1.))
        {
            int x, y, w, h;
            GetViewport(x,y,w,h);
            if (w > 0 && h > 0 && close(right-left,w) && close(bottom-top,h))
            {
                VMatrix projection;
                GetMatrix(MATERIAL_PROJECTION,&projection);
                if (close(projection[1][1],-1.) &&
                    close(projection[1][0],0.) && close(projection[1][2],0.) &&
                    close(projection[1][3],0.) && close(projection[0][1],0.) &&
                    close(projection[2][1],0.) && close(projection[3][1],0.))
                    api->Scale(1.f,-1.f,1.f);
            }
        }
        HardwareContext::Ortho(left,top,right,bottom,nearZ,farZ);
    }
    void LoadIdentity() override { api->LoadIdentity(); }
    void* GetCurrentProxy() override { return currentProxy; }
    void Bind(IMaterial* material, void* proxy) override
    {
        BindMaterial(material, proxy, true);
    }
    void BindMaterial(IMaterial* material, void* proxy, bool runProxies)
    {
        auto* next = dynamic_cast<Material*>(material);
        if (next)
        {
            next->Pin();
            Prepare(*next);
            if (runProxies && next->HasProxy())
            {
                next->CallBindProxy(proxy);
                // A proxy can replace the base texture as well as tint/alpha.
                Prepare(*next);
            }
            if (!next->IsPrecached()) { next->Unpin(); next = nullptr; }
        }
        currentProxy = proxy;
        auto* old = bound;
        bound = next;
        api->Bind(bound);
        if (old) old->Unpin();
        if (!bound) return;
        // Explicit snapshot instead of the stock material's private DrawMesh slot.
        api->BindTexture(SHADER_SAMPLER0, bound->base->handle);
        ApplyLightmap();
    }
    void BindLightmapPage(int id) override
    {
        customLight = nullptr;
        currentPage = id;
        ApplyLightmap();
    }
    void BindLightmapTexture(ITexture* t) override
    {
        customLight = dynamic_cast<Texture*>(t);
        ApplyLightmap();
    }
    void ApplyLightmap()
    {
        if (!bound) return;
        auto handle = customLight ? customLight->handle : LightTexture(currentPage);
        const bool lit = handle != INVALID_SHADERAPI_TEXTURE_HANDLE &&
            bound->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_LIGHTMAP);
        if (lit)
        {
            static unsigned traces = 0;
            if (traces++ < 3) MaterialTrace("Bind world",bound->GetName());
            api->BindTexture(SHADER_SAMPLER1, handle);
            auto* norm=OptionalTexture(*bound,"$bumpmap");
            const bool pbr=!_stricmp(bound->GetShaderName(),"PBR");
            auto* mrao=pbr ? OptionalTexture(*bound,"$mraotexture") : nullptr;
            auto* cube=pbr ? OptionalTexture(*bound,"$envmap") : nullptr;
            const bool automatic = !cube && pbr && bound->UsesEnvCubemap();
            if (automatic)
            {
                if (!customLight && !bound->procedural) cube=NearbyCapture(bound->base);
                if (!cube) cube=dynamic_cast<Texture*>(GetLocalCubemap());
            }
            if (cube && (cube->IsError() || !cube->IsCubeMap())) cube=nullptr;
            const auto* dirs=customLight ? nullptr : LightDirections(currentPage);
            api->BindTexture(SHADER_SAMPLER2,norm ? norm->handle : INVALID_SHADERAPI_TEXTURE_HANDLE);
            api->BindTexture(SHADER_SAMPLER3,mrao ? mrao->handle : INVALID_SHADERAPI_TEXTURE_HANDLE);
            for (int i=0;i<3;++i) api->BindTexture(Sampler_t(4+i),dirs?dirs[i]:INVALID_SHADERAPI_TEXTURE_HANDLE);
            const auto hit = cube && (automatic || bound->Lookup("$probeorigin")) ? reflections.find(cube) : reflections.end();
            const auto* group = hit != reflections.end() ? &hit->second : nullptr;
            for (int i=0; i<probeCount; ++i)
            {
                auto* t = group ? group->textures[i] : (i==0 ? cube : nullptr);
                api->BindTexture(Sampler_t(7+i), t ? t->handle : INVALID_SHADERAPI_TEXTURE_HANDLE);
            }
            const float opt[4]={norm?1.f:0.f,mrao?1.f:0.f,dirs?1.f:0.f,cube?float(cube->levels):-1.f};
            api->SetPixelShaderConstant(2, opt, 1, false);
            if (cube)
            {
                static_assert(sizeof(Probe) == 12*sizeof(float));
                const float single[4]{};
                api->SetPixelShaderConstant(3, group ? group->probes[0].origin : single,
                                            group ? 3*probeCount : 1, false);
            }
        }
        if (lit)
            api->BeginPass(lightmapped);
        else if (!_strnicmp(bound->GetName(), "skybox/", 7))
            api->BeginPass(textured);
        else
            BeginUnlitPass(false);
    }
    void BeginUnlitPass(bool screenSpace)
    {
        if (!bound) return;
        const auto flag = [&](MaterialVarFlags_t bit) { return bound->GetMaterialVarFlag(bit); };
        const bool overlay = screenSpace || flag(MATERIAL_VAR_IGNOREZ);
        const bool alphaTest = flag(MATERIAL_VAR_ALPHATEST);
        const auto blend = flag(MATERIAL_VAR_ADDITIVE) ? Additive :
            (bound->IsTranslucent() || flag(MATERIAL_VAR_VERTEXALPHA) ? AlphaBlend : Opaque);
        float modulation[4];
        bound->DrawColor(modulation);
        if (!screenSpace && (bound->IsProjectedShadow() || bound->IsShadowBuild()))
        {
            const bool receiver = bound->IsProjectedShadow();
            if (receiver)
                for (int i=0;i<3;++i) modulation[i]=std::pow(std::clamp(modulation[i],0.f,1.f),2.2f);
            const float maskOptions[4]={0.f,0.f,-1.f,1.f};
            api->SetPixelShaderConstant(0,modulation,1,false);
            api->SetPixelShaderConstant(1,maskOptions,1,false);
            api->BeginPass(receiver ? shadowReceiver : shadowMask);
            return;
        }
        float threshold = .5f;
        if (const auto* ref = bound->Lookup("$alphatestreference"))
        {
            const float val = ref->GetFloatValue();
            if (ref->IsDefined() && std::isfinite(val))
                threshold = std::clamp(val, 0.f, 1.f);
        }
        const bool decal = !screenSpace && bound->IsModulateDecal();
        // A8 represents coverage only. Keep the vertex tint independent of
        // the missing RGB channels in the DXGI A8 shader resource.
        const bool alphaOnly = bound->base && bound->base->format == IMAGE_FORMAT_A8;
        const float options[4] = {(flag(MATERIAL_VAR_VERTEXCOLOR) ? 1.f : 0.f) + (alphaOnly ? 2.f : 0.f),
            flag(MATERIAL_VAR_VERTEXALPHA) ? 1.f : 0.f,
            decal ? .5f/255.f : alphaTest ? threshold : -1.f, blend == Opaque ? 0.f : 1.f};
        api->SetPixelShaderConstant(0, modulation, 1, false);
        api->SetPixelShaderConstant(1, options, 1, false);
        const bool vertexLit = !screenSpace && bound->IsVertexLit() &&
            !flag(MATERIAL_VAR_VERTEXCOLOR) && !flag(MATERIAL_VAR_VERTEXALPHA);
        api->BeginPass(decal ? modulateDecal : vertexLit ? model[overlay][blend] : unlit[overlay][blend]);
    }
    IMaterial* GetCurrentMaterial() override { return bound; }
    void DrawScreenSpaceRectangle(IMaterial* material, int x, int y, int width, int height,
        float sx0, float sy0, float sx1, float sy1, int sourceWidth, int sourceHeight,
        void* proxy, int /*xDice*/, int /*yDice*/) override
    {
        if (!api || !material || unlit[1][Opaque] < 0 || width <= 0 || height <= 0 ||
            sourceWidth <= 0 || sourceHeight <= 0 || !std::isfinite(sx0) ||
            !std::isfinite(sx1) || !std::isfinite(sy0) || !std::isfinite(sy1))
            return;

        int viewX, viewY, viewW, viewH;
        GetViewport(viewX, viewY, viewW, viewH);
        if (viewW <= 0 || viewH <= 0) return;

        // Destination edges are in D3D11 pixel space; API source coordinates
        // specify the centers of the first and last covered destination pixels.
        const float dx = width > 1 ? (sx1 - sx0) / (width - 1) : 0.f;
        const float dy = height > 1 ? (sy1 - sy0) / (height - 1) : 0.f;
        const float u0 = (sx0 + .5f - .5f*dx) / sourceWidth;
        const float u1 = (sx1 + .5f + .5f*dx) / sourceWidth;
        const float v0 = (sy0 + .5f - .5f*dy) / sourceHeight;
        const float v1 = (sy1 + .5f + .5f*dy) / sourceHeight;
        const float l = 2.f * x / viewW - 1.f;
        const float r = 2.f * (float(x) + width) / viewW - 1.f;
        const float t = 1.f - 2.f * y / viewH;
        const float b = 1.f - 2.f * (float(y) + height) / viewH;
        const float pos[][3] = { {l,t,0.f}, {r,t,0.f}, {r,b,0.f}, {l,b,0.f} };
        const float uv[][2] = { {u0,v0}, {u1,v0}, {u1,v1}, {u0,v1} };

        auto* previous = bound;
        auto* previousProxy = currentProxy;
        if (previous) previous->Pin();
        Bind(material, proxy);
        if (bound)
        {
            constexpr MaterialMatrixMode_t modes[] = {MATERIAL_MODEL, MATERIAL_VIEW, MATERIAL_PROJECTION};
            const auto select = matrixMode;
            const auto bones = api->GetCurrentNumBones();
            for (const auto mode : modes)
            {
                MatrixMode(mode);
                api->PushMatrix();
                api->LoadIdentity();
            }
            // One linearly interpolated quad suffices at D3D11 pixel centers.
            // Set a private screen pass; leave the caller's depth override unchanged.
            BeginUnlitPass(true);
            const auto format = VERTEX_POSITION | VERTEX_FORMAT_VERTEX_SHADER | VERTEX_TEXCOORD_SIZE(0, 2);
            if (auto* mesh = api->GetDynamicMeshEx(bound, format, 0, false, nullptr, nullptr))
            {
                MeshDesc_t desc{};
                mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
                mesh->LockMesh(4, 6, desc);
                const bool valid = desc.m_pPosition && desc.m_pTexCoord[0] && desc.m_pIndices &&
                    desc.m_VertexSize_Position >= sizeof(pos[0]) &&
                    desc.m_VertexSize_TexCoord[0] >= sizeof(uv[0]);
                if (valid)
                {
                    constexpr unsigned short indices[] = {0, 1, 2, 0, 2, 3};
                    for (int i = 0; i < 4; ++i)
                    {
                        std::memcpy(reinterpret_cast<char*>(desc.m_pPosition) + i*desc.m_VertexSize_Position,
                                    pos[i], sizeof(pos[i]));
                        std::memcpy(reinterpret_cast<char*>(desc.m_pTexCoord[0]) + i*desc.m_VertexSize_TexCoord[0],
                                    uv[i], sizeof(uv[i]));
                    }
                    std::memcpy(desc.m_pIndices, indices, sizeof(indices));
                }
                mesh->UnlockMesh(valid ? 4 : 0, valid ? 6 : 0, desc);
                if (valid) mesh->Draw(0, 6);
            }
            api->SetNumBoneWeights(bones);
            for (const auto mode : modes)
            {
                MatrixMode(mode);
                api->PopMatrix();
            }
            MatrixMode(select);
        }
        BindMaterial(previous, previousProxy, false);
        if (previous) previous->Unpin();
    }
    void DrawScreenSpaceQuad(IMaterial* material) override
    {
        if (!material) return;
        int x, y, w, h;
        GetViewport(x, y, w, h);
        const int sw = std::max(1, material->GetMappingWidth());
        const int sh = std::max(1, material->GetMappingHeight());
        DrawScreenSpaceRectangle(material, 0, 0, w, h, 0.f, 0.f,
                                 float(sw-1), float(sh-1), sw, sh, nullptr, 1, 1);
    }

    IMesh* GetDynamicMesh(bool buffered, IMesh* vb, IMesh* ib, IMaterial* material) override
    {
        if (material) Bind(material, nullptr);
        return api->GetDynamicMesh(bound, api->GetCurrentNumBones(), buffered, vb, ib);
    }
    IMesh* GetDynamicMeshEx(VertexFormat_t fmt, bool buffered, IMesh* vb, IMesh* ib, IMaterial* material) override
    {
        if (material) Bind(material, nullptr);
        return api->GetDynamicMeshEx(bound, fmt, api->GetCurrentNumBones(), buffered, vb, ib);
    }
    IMesh* CreateStaticMesh(VertexFormat_t format, const char* group, IMaterial* material) override
    {
        if (!format && material) format = material->GetVertexFormat();
        return device->CreateStaticMesh(format, group, material);
    }
    IVertexBuffer* CreateStaticVertexBuffer(VertexFormat_t format, int n, const char* group) override
    {
        return device->CreateVertexBuffer(SHADER_BUFFER_TYPE_STATIC,format,n,group);
    }
    IIndexBuffer* CreateStaticIndexBuffer(MaterialIndexFormat_t format, int n, const char* group) override
    {
        return device->CreateIndexBuffer(SHADER_BUFFER_TYPE_STATIC,format,n,group);
    }
    void DestroyVertexBuffer(IVertexBuffer* vb) override { device->DestroyVertexBuffer(vb); }
    void DestroyIndexBuffer(IIndexBuffer* ib) override { device->DestroyIndexBuffer(ib); }
    IVertexBuffer* GetDynamicVertexBuffer(int stream, VertexFormat_t fmt, bool buffered) override
    {
        return device->GetDynamicVertexBuffer(stream,fmt,buffered);
    }
    IIndexBuffer* GetDynamicIndexBuffer(MaterialIndexFormat_t fmt, bool buffered) override
    {
        return device->GetDynamicIndexBuffer(fmt,buffered);
    }
    void DestroyStaticMesh(IMesh* mesh) override { device->DestroyStaticMesh(mesh); }
    void GetWindowSize(int& w, int& h) const override
    {
        if (device) device->GetWindowSize(w,h);
        else w = h = 0;
    }
    void Viewport(int x, int y, int w, int h) override
    {
        ShaderViewport_t vp;
        vp.Init(x, y, w, h);
        if (api) api->SetViewports(1, &vp);
    }
    void GetViewport(int& x, int& y, int& w, int& h) const override
    {
        ShaderViewport_t vp;
        vp.Init();
        if (api) api->GetViewports(&vp, 1);
        x = vp.m_nTopLeftX; y = vp.m_nTopLeftY; w = vp.m_nWidth; h = vp.m_nHeight;
    }
    void ClearColor3ub(unsigned char r, unsigned char g, unsigned char b) override
    {
        ClearColor4ub(r, g, b, 255);
    }
    void ClearColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) override
    {
        if (api) api->ClearColor4ub(r, g, b, a);
    }
    void ClearBuffers(bool color, bool depth, bool stencil) override
    {
        int w, h;
        GetRenderTargetDimensions(w, h);
        if (api) api->ClearBuffers(color, depth, stencil, w, h);
    }
    void ReadPixelsAndStretch(Rect_t* from, Rect_t* to, unsigned char* pixels, ImageFormat fmt, int stride) override
    {
        if (api && pixels) api->ReadPixels(from,to,pixels,fmt,stride);
    }
    void ReadPixels(int x, int y, int w, int h, unsigned char* pixels, ImageFormat fmt) override
    {
        if (api && pixels && w > 0 && h > 0) api->ReadPixels(x, y, w, h, pixels, fmt);
    }
};

MaterialSystem systemInstance;

void* MaterialSystem::Services(const char* name, int* status)
{
    auto& sys = systemInstance;
    void* value = sys.QueryInterface(name);
    if (!value && sys.host) value = sys.host(name, nullptr);
    if (!value && sys.cvars && sys.cvars != sys.host) value = sys.cvars(name, nullptr);
    if (status) *status = value ? IFACE_OK : IFACE_FAILED;
    return value;
}
}

extern "C" __declspec(dllexport) void* CreateInterface(const char* name, int* status)
{
    void* value = systemInstance.QueryInterface(name);
    if (status) *status = value ? IFACE_OK : IFACE_FAILED;
    return value;
}
