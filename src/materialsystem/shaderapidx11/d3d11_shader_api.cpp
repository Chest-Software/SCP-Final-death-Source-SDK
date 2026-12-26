// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"
#include "d3d11_failure_log.h"
#include "filesystem.h"
#include "materialsystem/materialsystem_config.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <d3d11_1.h>
#include <new>
#include "icvar.h"
#include "tier1/tier1.h"
#include "tier1/convar.h"
#include "screen_fx.inl"

#include "materialsystem/ishadersystem_declarations.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"

namespace scp::dx11
{
static bool StartupTraceEnabled()
{
    static const bool enabled = std::getenv("SCP_DX11_STARTUP_TRACE") != nullptr;
    return enabled;
}

namespace
{
template<typename T, size_t N>
bool HasIndex(const std::array<T, N>& values, int index)
{
    return index >= 0 && static_cast<size_t>(index) < values.size();
}

D3D11_PRIMITIVE_TOPOLOGY ToTopology(MaterialPrimitiveType_t primitive)
{
    switch (primitive)
    {
    case MATERIAL_POINTS: return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    case MATERIAL_LINES: return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case MATERIAL_TRIANGLES: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    case MATERIAL_TRIANGLE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    case MATERIAL_LINE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
    default: return D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    }
}

void SetBoolConstants(ShaderConstants& constants, int first, const BOOL* input, int count)
{
    if (first < 0 || count < 0 || first > 16 || count > 16 - first || (!input && count))
        return;
    std::array<bool, 16> values{};
    for (int i = 0; i < count; ++i)
        values[i] = input[i] != FALSE;
    constants.SetBool(first, values.data(), count);
}
}

ShaderAPI::ShaderAPI(Device& device, ShaderDevice& presentation, IShaderDeviceMgr& manager,
    ShaderShadow& shadow, MaterialPipeline& materials, const IMaterialSystemHardwareConfig& hardware)
    : m_device(device), m_presentation(presentation), m_manager(manager), m_shadow(shadow), m_materials(materials),
      m_hardware(hardware)
{
    ResetDeviceState();
}

void ShaderAPI::Connect(CreateInterfaceFn interfaces)
{
    m_probeFiles = interfaces ? static_cast<IFileSystem*>(interfaces(FILESYSTEM_INTERFACE_VERSION, nullptr)) : nullptr;
    m_util = interfaces ? static_cast<IShaderUtil*>(interfaces(SHADER_UTIL_INTERFACE_VERSION, nullptr)) : nullptr;
    m_materialSystem = interfaces ? static_cast<IMaterialSystem*>(interfaces(MATERIAL_SYSTEM_INTERFACE_VERSION, nullptr)) : nullptr;
}

void ShaderAPI::ResetDeviceState()
{
    m_fsr = {};
    m_fx.fluxScale={}; m_fx.fluxFrames={};
    m_fx.ReleaseFX();
    m_viewportCount = 0;
    m_standardTextures.fill(INVALID_SHADERAPI_TEXTURE_HANDLE);
    m_pixelTextures.fill(INVALID_SHADERAPI_TEXTURE_HANDLE);
    m_sampling.clear();
    m_textureWrite = {};
    m_vertexBuffer = nullptr;
    m_indexBuffer = nullptr;
    m_flexMesh.reset();
    m_dynamicMesh.reset();
    m_batchMesh.reset();
    m_material = nullptr;
    m_modifiedTexture = INVALID_SHADERAPI_TEXTURE_HANDLE;
    m_colorTarget = SHADER_RENDERTARGET_BACKBUFFER;
    m_depthTarget = SHADER_RENDERTARGET_DEPTHBUFFER;
    m_draw = {};
    m_snapshot = -1;
    m_commandsSupported = true;
    m_dynamicPass = {};
    CullMode(MATERIAL_CULLMODE_CCW);
    m_stencilReference = 0;
    m_inFlashlight = false;
    m_flashlightDepth = nullptr;
    m_vertexCombo = m_pixelCombo = m_numBones = 0;
    m_matricesDirty = true;
    const VMatrix identity(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
    for (auto& stack : m_matrices)
    {
        stack.clear();
        stack.push_back(identity);
    }
    std::memcpy(&m_flashlightTransform[0][0], &identity[0][0], 16 * sizeof(float));
    for (auto& bone : m_bones)
        std::memcpy(bone.data(), &identity[0][0], sizeof(bone));
    for (auto& value : m_vectorParams)
        value.Init();
    DisableAllLocalLights();
    for (auto& light : m_ambient)
        light.Init();
}

void ShaderAPI::Unsupported(const char* method) const
{
    ReportRendererFailure(method, E_NOTIMPL, "Source operation not implemented by ShaderAPI");
}

void ShaderAPI::Check(HRESULT result, const char* operation) const
{
    ReportRendererFailure(operation,result);
}

bool ShaderAPI::SetMode(void* hwnd, int adapter, const ShaderDeviceInfo_t& info)
{
    if (!m_manager.SetMode(hwnd, adapter, info))
        return false;
    ShaderViewport_t viewport;
    viewport.Init(0, 0, m_device.Width(), m_device.Height());
    SetViewports(1, &viewport);
    return true;
}

void ShaderAPI::ChangeVideoMode(const ShaderDeviceInfo_t& info)
{
    if (!SetMode(m_presentation.Window(), m_presentation.GetCurrentAdapter(), info))
        Check(E_FAIL, "ChangeVideoMode");
}

void ShaderAPI::SetViewports(int count, const ShaderViewport_t* viewports)
{
    if (count < 0 || static_cast<size_t>(count) > m_viewports.size() || (count && !viewports))
        return;
    for (int i = 0; i < count; ++i)
        if (viewports[i].m_nVersion != SHADER_VIEWPORT_VERSION || viewports[i].m_nWidth < 0 ||
            viewports[i].m_nHeight < 0 || viewports[i].m_flMinZ < 0 ||
            viewports[i].m_flMaxZ > 1 || viewports[i].m_flMinZ > viewports[i].m_flMaxZ)
            return;
    if (count)
        std::copy_n(viewports, count, m_viewports.begin());
    m_viewportCount = count;
    UpdateViewports();
}

void ShaderAPI::UpdateViewports()
{
    if (auto* context = m_device.GetContext())
    {
        D3D11_VIEWPORT native[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        for (int i = 0; i < m_viewportCount; ++i)
        {
            const auto& view = m_viewports[i];
            native[i] = {static_cast<float>(view.m_nTopLeftX), static_cast<float>(view.m_nTopLeftY),
                static_cast<float>(view.m_nWidth), static_cast<float>(view.m_nHeight), view.m_flMinZ, view.m_flMaxZ};
        }
        context->RSSetViewports(m_viewportCount, native);
    }
}

int ShaderAPI::GetViewports(ShaderViewport_t* viewports, int maximum) const
{
    if (!viewports || maximum <= 0)
        return m_viewportCount;
    const int count = std::min(m_viewportCount, maximum);
    std::copy_n(m_viewports.begin(), count, viewports);
    return count;
}

double ShaderAPI::CurrentTime() const
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void ShaderAPI::ClearColor3ub(unsigned char r, unsigned char g, unsigned char b)
{
    ClearColor4ub(r, g, b, 255);
}

void ShaderAPI::ClearColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    m_clearColor = {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
}

void ShaderAPI::ClearBuffers(bool color, bool depth, bool stencil, int, int)
{
    auto* context = m_device.GetContext();
    if (!context)
        return;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
    context->OMGetRenderTargets(1, target.GetAddressOf(), depthView.GetAddressOf());
    if (color && target)
        context->ClearRenderTargetView(target.Get(), m_clearColor.data());
    const UINT flags = (depth ? D3D11_CLEAR_DEPTH : 0) | (stencil ? D3D11_CLEAR_STENCIL : 0);
    if (flags && depthView)
        context->ClearDepthStencilView(depthView.Get(), flags, 1.0f, 0);
}

void ShaderAPI::ClearBuffersObeyStencil(bool color, bool depth)
{
    ClearBuffersObeyStencilEx(color, color, depth);
}

void ShaderAPI::ClearBuffersObeyStencilEx(bool color, bool alpha, bool depth)
{
    if (m_util)
    {
        const auto byte = [](float value) { return static_cast<unsigned char>(std::lround(value * 255)); };
        m_util->DrawClearBufferQuad(byte(m_clearColor[0]), byte(m_clearColor[1]),
            byte(m_clearColor[2]), byte(m_clearColor[3]), color, alpha, depth);
    }
    else if (color == alpha)
    {
        ClearBuffers(color, depth, false, m_device.Width(), m_device.Height());
    }
    else
    {
        Unsupported("ClearBuffersObeyStencilEx");
    }
}

void ShaderAPI::BindVertexShader(VertexShaderHandle_t shader)
{
    if (auto* context = m_device.GetContext())
        context->VSSetShader(reinterpret_cast<ID3D11VertexShader*>(shader), nullptr, 0);
}

void ShaderAPI::BindGeometryShader(GeometryShaderHandle_t shader)
{
    if (auto* context = m_device.GetContext())
        context->GSSetShader(reinterpret_cast<ID3D11GeometryShader*>(shader), nullptr, 0);
}

void ShaderAPI::BindPixelShader(PixelShaderHandle_t shader)
{
    if (auto* context = m_device.GetContext())
        context->PSSetShader(reinterpret_cast<ID3D11PixelShader*>(shader), nullptr, 0);
}

void ShaderAPI::SetRasterState(const ShaderRasterState_t& state)
{
    auto* device = m_device.GetDevice();
    if (!device)
        return;
    D3D11_RASTERIZER_DESC info{};
    info.FillMode = state.m_FillMode == SHADER_FILL_SOLID ? D3D11_FILL_SOLID : D3D11_FILL_WIREFRAME;
    info.CullMode = state.m_bCullEnable ? D3D11_CULL_BACK : D3D11_CULL_NONE;
    info.FrontCounterClockwise = state.m_CullMode == MATERIAL_CULLMODE_CW;
    info.DepthClipEnable = TRUE;
    info.ScissorEnable = state.m_bScissorEnable;
    info.MultisampleEnable = state.m_bMultisampleEnable;
    if (state.m_bDepthBias)
        info.DepthBias = -1;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    if (SUCCEEDED(device->CreateRasterizerState(&info, rasterizer.GetAddressOf())))
        m_device.GetContext()->RSSetState(rasterizer.Get());
}

void ShaderAPI::SetRenderTarget(ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth)
{
    const auto result = m_device.SetRenderTarget(color, depth, m_srgbWrite);
    if (SUCCEEDED(result))
    {
        m_colorTarget = color;
        m_depthTarget = depth;
    }
    else
    {
        Check(result, "SetRenderTarget");
    }
}

void ShaderAPI::SetRenderTargetEx(int slot, ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth)
{
    if (slot == 0)
        SetRenderTarget(color, depth);
    else if (color != SHADER_RENDERTARGET_NONE)
        Unsupported("SetRenderTargetEx, MRT");
}

void ShaderAPI::EnableLinearColorSpaceFrameBuffer(bool enabled)
{
    m_srgbWrite = !enabled;
    SetRenderTarget(m_colorTarget, m_depthTarget);
}

void ShaderAPI::BeginFrame()
{
    m_fx.BeginFrame();
    m_sceneWidth = m_sceneHeight = 0;
    if (m_device.GetDevice())
    {
        if (m_presentation.ShouldRestorePresentation())
        {
            // Cached lists hold references to the old flip-chain RTV. Drop them
            // before ResizeBuffers, then restart with a valid main view.
            m_materials.InvalidateLists();
            const HRESULT result = m_device.RestorePresentation(m_presentation.FullscreenRequested());
            if (FAILED(result)) ReportRendererFailure("RestorePresentation", result);
            // These textures are independent of the swap chain. Only their
            // previous camera and depth history are stale after a task switch.
            m_fx.InvalidateHistory();
            m_colorTarget = SHADER_RENDERTARGET_BACKBUFFER;
            m_depthTarget = SHADER_RENDERTARGET_DEPTHBUFFER;
            m_viewportCount = 1;
            m_viewports[0].Init(0, 0, m_device.Width(), m_device.Height());
        }
#ifdef SCP_NATIVE_MATERIALS
        // The native front end exposes IMaterialSystem, not stock IShaderUtil.
        const int samples = m_materialSystem ? m_materialSystem->GetCurrentConfigForVideoCard().m_nAASamples : 1;
#else
        const int samples = m_util ? m_util->GetConfig().m_nAASamples : 1;
#endif
        m_device.BeginScene(samples);
        static const bool traceVideo = std::getenv("SCP_DX11_VIDEO_TRACE") != nullptr;
        if (traceVideo)
        {
            static int lastSamples = -1, lastHDR = -1;
            const int hdr = m_hardware.GetHDRType();
            if (lastSamples != samples || lastHDR != hdr)
            {
                std::fprintf(stderr, "DX11 video: samples=%d hdr=%d\n", samples, hdr);
                std::fflush(stderr);
                lastSamples = samples;
                lastHDR = hdr;
            }
        }
        SetRenderTarget(m_colorTarget, m_depthTarget);
        UpdateViewports();
    }
}

void ShaderAPI::EndFrame()
{
    FlushBufferedPrimitives();
    FlushPendingDraws();
    if (auto* textures = m_device.GetTextures())
        textures->FinishFrame();
}

void ShaderAPI::FlushBufferedPrimitives()
{
    if (m_util)
        m_util->OnFlushBufferedPrimitives();
}

void ShaderAPI::FlushHardware()
{
    if (auto* context = m_device.GetContext())
        context->Flush();
}

void ShaderAPI::ForceHardwareSync()
{
    auto* device = m_device.GetDevice();
    if (!device)
        return;
    const D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT, 0};
    Microsoft::WRL::ComPtr<ID3D11Query> query;
    if (FAILED(device->CreateQuery(&desc, query.GetAddressOf())))
        return;
    auto* context = m_device.GetContext();
    context->End(query.Get());
    context->Flush();
    while (context->GetData(query.Get(), nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_FALSE)
        SwitchToThread();
}

void ShaderAPI::GetBackBufferDimensions(int& width, int& height) const
{
    m_presentation.GetBackBufferDimensions(width, height);
}

void ShaderAPI::GetDXLevelDefaults(uint& maximum, uint& recommended)
{
    maximum = recommended = 95;
}

void ShaderAPI::SetDefaultState()
{
    m_vertexCombo = m_pixelCombo = 0;
    m_modulation = {1, 1, 1, 1};
    m_pixelTextures.fill(INVALID_SHADERAPI_TEXTURE_HANDLE);
    SetVertexShaderConstant(VERTEX_SHADER_MODULATION_COLOR, m_modulation.data(), 1, false);
}

void ShaderAPI::ResetRenderState(bool full)
{
    if (auto* context = m_device.GetContext())
        context->ClearState();
    if (full)
        SetDefaultState();
    // Source can reset state between the upscale pass and HUD rendering.
    // Rebind the current targets without restarting the MSAA scene.
    if (m_device.GetDevice())
    {
        SetRenderTarget(m_colorTarget, m_depthTarget);
        UpdateViewports();
    }
}

void ShaderAPI::SetVertexShaderConstant(int first, const float* data, int count, bool)
{
    Check(m_device.GetShaderConstants(false).SetFloat(first, data, count), "SetVertexShaderConstant");
}

void ShaderAPI::SetPixelShaderConstant(int first, const float* data, int count, bool)
{
    Check(m_device.GetShaderConstants(true).SetFloat(first, data, count), "SetPixelShaderConstant");
}

void ShaderAPI::SetBooleanVertexShaderConstant(int first, const BOOL* data, int count, bool)
{
    SetBoolConstants(m_device.GetShaderConstants(false), first, data, count);
}

void ShaderAPI::SetBooleanPixelShaderConstant(int first, const BOOL* data, int count, bool)
{
    SetBoolConstants(m_device.GetShaderConstants(true), first, data, count);
}

void ShaderAPI::SetIntegerVertexShaderConstant(int first, const int* data, int count, bool)
{
    Check(m_device.GetShaderConstants(false).SetInt(first, data, count), "SetIntegerVertexShaderConstant");
}

void ShaderAPI::SetIntegerPixelShaderConstant(int first, const int* data, int count, bool)
{
    Check(m_device.GetShaderConstants(true).SetInt(first, data, count), "SetIntegerPixelShaderConstant");
}

void ShaderAPI::SetVertexShaderIndex(int combo) { m_vertexCombo = std::max(0, combo); }
void ShaderAPI::SetPixelShaderIndex(int combo) { m_pixelCombo = std::max(0, combo); }

StateSnapshot_t ShaderAPI::TakeSnapshot()
{
    if (StartupTraceEnabled())
        std::fprintf(stderr, "TakeSnapshot: %s %s\n", m_shadow.GetPass().vertexShader.c_str(), m_shadow.GetPass().pixelShader.c_str());
    StateSnapshot_t result = -1;
    Check(m_materials.TakeSnapshot(m_shadow.GetPass(), result), "TakeSnapshot");
    return result;
}

void ShaderAPI::ClearSnapshots()
{
    m_materials.ClearSnapshots();
    m_snapshot = -1;
}

bool ShaderAPI::IsTranslucent(StateSnapshot_t id) const
{
    const auto* pass = m_materials.GetSnapshot(id);
    return pass && pass->blend.RenderTarget[0].BlendEnable;
}

bool ShaderAPI::IsAlphaTested(StateSnapshot_t id) const
{
    const auto* pass = m_materials.GetSnapshot(id);
    return pass && pass->alphaTest;
}

bool ShaderAPI::UsesVertexAndPixelShaders(StateSnapshot_t id) const
{
    const auto* pass = m_materials.GetSnapshot(id);
    return pass && !pass->vertexShader.empty() && !pass->pixelShader.empty();
}

bool ShaderAPI::IsDepthWriteEnabled(StateSnapshot_t id) const
{
    const auto* pass = m_materials.GetSnapshot(id);
    return pass && pass->depth.DepthEnable && pass->depth.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL;
}

VertexFormat_t ShaderAPI::ComputeVertexUsage(int count, StateSnapshot_t* ids) const
{
    VertexFormat_t flags = VERTEX_FORMAT_UNKNOWN;
    int userData = 0;
    int boneWeights = 0;
    std::array<int, VERTEX_MAX_TEXTURE_COORDINATES> dimensions{};
    for (int i = 0; ids && i < count; ++i)
    {
        const auto* pass = m_materials.GetSnapshot(ids[i]);
        if (!pass)
            continue;
        flags |= VertexFlags(pass->vertexFlags);
        userData = std::max(userData, pass->userDataSize);
        boneWeights = std::max(boneWeights, NumBoneWeights(pass->vertexFlags));
        if (!pass->vertexShader.empty())
            flags |= VERTEX_FORMAT_VERTEX_SHADER;
        for (size_t j = 0; j < dimensions.size(); ++j)
            dimensions[j] = std::max(dimensions[j], pass->textureDimensions[j]);
    }
    flags |= VERTEX_USERDATA_SIZE(userData) | VERTEX_BONEWEIGHT(boneWeights);
    for (size_t i = 0; i < dimensions.size(); ++i)
        flags |= VERTEX_TEXCOORD_SIZE(i, dimensions[i]);
    return flags;
}

VertexFormat_t ShaderAPI::ComputeVertexFormat(int count, StateSnapshot_t* ids) const
{
    return ComputeVertexUsage(count, ids);
}

MorphFormat_t ShaderAPI::ComputeMorphFormat(int count, StateSnapshot_t* ids) const
{
    MorphFormat_t format = 0;
    for (int i = 0; ids && i < count; ++i)
        if (const auto* pass = m_materials.GetSnapshot(ids[i]))
            format |= pass->morphFormat;
    return format;
}

int ShaderAPI::CompareSnapshots(StateSnapshot_t first, StateSnapshot_t second)
{
    return (first > second) - (first < second);
}

void ShaderAPI::BeginPass(StateSnapshot_t id)
{
    m_snapshot = id;
    m_commandsSupported = true;
}

void ShaderAPI::RenderPass(int, int)
{
    if (!m_commandsSupported || !m_accessAllowed || !m_draw.vertices || !m_draw.indices || !m_draw.indexCount)
        return;

    if (m_material && m_colorTarget == SHADER_RENDERTARGET_BACKBUFFER &&
        !std::strcmp(m_material->GetName(), "dev/upscale") && (m_fx.NeuralScale(m_sceneWidth,m_sceneHeight) || m_fsr.Run(m_device, m_sceneWidth, m_sceneHeight)))
    {
        PostTrace("fsr",m_sceneWidth,m_device.Width());
        static bool once=false;
        static const bool traceUpscale=std::getenv("SCP_DX11_VIDEO_TRACE")!=nullptr;
        if(!once || traceUpscale){std::fprintf(stderr,"Upscale %ux%u -> %ux%u\n",m_sceneWidth,m_sceneHeight,m_device.Width(),m_device.Height());once=true;}
        m_rendered = true;
        return;
    }
    CommitTransforms();
    // Source emits font quads on D3D9 pixel centers. D3D11 centers are at n+0.5.
    const bool font = m_material && !std::strcmp(m_material->GetName(), "__fontpage") && m_viewportCount == 1;
    if (font)
    {
        const auto& view = m_viewports[0];
#ifdef SCP_NATIVE_MATERIALS
        static const bool traceUI = std::getenv("SCP_DX11_UI_TRACE") != nullptr;
        if (traceUI)
        {
            static unsigned fontTrace = 0;
            if (fontTrace++ < 8)
            {
                const auto& projection = m_matrices[MATERIAL_PROJECTION].back();
                const auto& model = m_matrices[MATERIAL_MODEL].back();
                const auto& camera = m_matrices[MATERIAL_VIEW].back();
                std::fprintf(stderr, "Native UI font transform y=(%g,%g) viewY=(%g,%g) modelY=(%g,%g) viewport=%d,%d %dx%d\n",
                    projection[1][1],projection[1][3],camera[1][1],camera[1][3],model[1][1],model[1][3],
                    view.m_nTopLeftX,view.m_nTopLeftY,view.m_nWidth,view.m_nHeight);
            }
        }
#endif
        const D3D11_VIEWPORT shifted{view.m_nTopLeftX + 0.5f, view.m_nTopLeftY + 0.5f,
            float(view.m_nWidth), float(view.m_nHeight), view.m_flMinZ, view.m_flMaxZ};
        m_device.GetContext()->RSSetViewports(1, &shifted);
    }
    // Only plain, opaque UnlitGeneric sky faces use the native sky shader.
    // Keep HDR, layered skies, and other world materials on their own passes.
    const auto* pass = m_materials.GetSnapshot(m_snapshot);
    m_dynamicPass.ldrSky = pass && !pass->depth.DepthEnable && pass->textures[0] &&
        !pass->blend.RenderTarget[0].BlendEnable && !pass->alphaTest && m_material &&
        !_strnicmp(m_material->GetName(), "skybox/", 7) && m_hardware.GetHDRType() == HDR_TYPE_NONE &&
        !_stricmp(m_material->GetShaderName(), "UnlitGeneric");
    int vertexCombo = m_vertexCombo;
#ifdef SCP_NATIVE_MATERIALS
    if (pass && pass->vertexShader == "scp_model_vs")
    {
        const auto layout = m_drawLayout.Format();
        const bool hasSkin = m_numBones > 0 && (VertexFlags(layout) & VERTEX_NORMAL) &&
            (VertexFlags(layout) & VERTEX_BONE_INDEX) && NumBoneWeights(layout) >= 2;
        vertexCombo = hasSkin ? 1 : 0;
        if (hasSkin)
            SetSkinningMatrices();
        else if (m_numBones > 0)
            SetVertexShaderConstant(VERTEX_SHADER_MODEL, &m_matrices[MATERIAL_MODEL].back()[0][0], 3, false);
        SetVertexShaderConstant(VERTEX_SHADER_AMBIENT_LIGHT, m_ambient.front().Base(), m_ambient.size(), false);
        CommitVertexLights(true);
    }
#endif
    const auto result = m_materials.RenderWithState(m_snapshot, vertexCombo, m_pixelCombo, m_drawLayout,
        m_draw, m_pixelTextures, m_colorTarget, m_depthTarget, m_dynamicPass, m_stencilReference, pass ? PrepareContact(*pass) : 0);
    if (font)
        UpdateViewports();
    Check(result, "RenderPass");
    m_rendered = SUCCEEDED(result);
}

void ShaderAPI::Bind(IMaterial* material)
{
    if (m_material != material)
    {
        m_material = material;
        m_snapshot = -1;
    }
}

void ShaderAPI::BindVertexBuffer(int stream, IVertexBuffer* buffer, int offset, int, int,
    VertexFormat_t format, int repetitions)
{
    if (stream != 0 || repetitions != 1)
    {
        if (buffer)
            Unsupported("BindVertexBuffer, additional streams or instancing");
        return;
    }
    m_vertexBuffer = nullptr;
    if (buffer && offset >= 0 && SUCCEEDED(m_drawLayout.Create(format ? format : buffer->GetVertexFormat())))
    {
        m_vertexBuffer = static_cast<SourceVertexBuffer*>(buffer);
        m_vertexOffset = offset;
    }
}

void ShaderAPI::BindIndexBuffer(IIndexBuffer* buffer, int offset)
{
    m_indexBuffer = offset >= 0 ? static_cast<SourceIndexBuffer*>(buffer) : nullptr;
    m_indexOffset = offset >= 0 ? offset : 0;
}

void ShaderAPI::QueueDraw(MaterialPrimitiveType_t primitive, int firstIndex, int count)
{
    m_draw = {};
    m_rendered = false;
    if (!m_vertexBuffer || !m_indexBuffer || count <= 0 || firstIndex < 0)
        return;
    const auto topology = ToTopology(primitive);
    if (topology == D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)
    {
        Unsupported("Draw, primitive type");
        return;
    }
    const auto format = m_indexBuffer->NativeFormat();
    const auto stride = format == DXGI_FORMAT_R16_UINT ? 2 : 4;
    if (m_indexOffset % stride)
        return;
    m_draw = {m_vertexBuffer->NativeBuffer(), m_drawLayout.Stride(), m_vertexOffset, m_indexBuffer->NativeBuffer(),
        format, static_cast<UINT>(count), m_indexOffset / stride + static_cast<UINT>(firstIndex), 0, topology, !m_vertexBuffer->IsDynamic()};
}

void ShaderAPI::DrawBoundMaterial()
{
#ifndef SCP_NATIVE_MATERIALS
    if (m_material && m_util && m_snapshot < 0)
    {
        // Standalone backend with stock VMaterialSystem082 (x64). This
        // private callback is not valid for our own IMaterial implementation.
        using DrawMaterial = void (*)(IMaterial*, VertexCompressionType_t);
        static_assert(sizeof(void*) == 8);
        auto* table = *reinterpret_cast<DrawMaterial**>(m_material);
        table[0x238 / sizeof(void*)](m_material, CompressionType(m_drawLayout.Format()));
        m_snapshot = -1;
        return;
    }
#endif
    if (m_snapshot < 0)
    {
        Unsupported("Draw, material has no active snapshot");
        return;
    }
    RenderPass(0, 1);
#ifndef SCP_NATIVE_MATERIALS
    m_snapshot = -1;
#endif
    // Native Bind/BindLightmap select a pass for all following ranges of
    // that material, not just the first range in an IMesh::Draw.
}

void ShaderAPI::Draw(MaterialPrimitiveType_t primitive, int firstIndex, int count)
{
    if (StartupTraceEnabled())
        std::fprintf(stderr, "Draw: %d %d %d\n", primitive, firstIndex, count);
    QueueDraw(primitive, firstIndex, count);
    if (m_draw.indexCount)
        DrawBoundMaterial();
}

IMesh* ShaderAPI::CreateStaticMesh(VertexFormat_t format, IMaterial* material)
{
    auto* mesh = new (std::nothrow) SourceMesh(*this, format, material, false);
    if (!mesh) ReportRendererFailure("ShaderAPI::CreateStaticMesh", E_OUTOFMEMORY);
    return mesh;
}

IMesh* ShaderAPI::GetDynamicMesh(IMaterial* material, int bones, bool buffered,
    IMesh* vertexOverride, IMesh* indexOverride)
{
    auto* current = material ? material : m_material;
    const auto format = vertexOverride ? vertexOverride->GetVertexFormat() :
        current ? current->GetVertexFormat() : VERTEX_FORMAT_UNKNOWN;
    return GetDynamicMeshEx(current, format, bones, buffered, vertexOverride, indexOverride);
}

IMesh* ShaderAPI::GetDynamicMeshEx(IMaterial* material, VertexFormat_t format, int bones, bool,
    IMesh* vertexOverride, IMesh* indexOverride)
{
    if (StartupTraceEnabled())
        std::fprintf(stderr, "GetDynamicMeshEx: %llx\n", static_cast<unsigned long long>(format));
    if (!format)
        return nullptr;
    // Queued material draws copy uncompressed dynamic vertices verbatim.
    // The compressed flag in a material describes its static vertex stream.
    if (!vertexOverride)
        format &= ~VertexFormat_t(VERTEX_FORMAT_COMPRESSED);
    auto* vertices = dynamic_cast<SourceMesh*>(vertexOverride);
    auto* indices = dynamic_cast<SourceMesh*>(indexOverride);
    if ((vertexOverride && !vertices) || (indexOverride && !indices))
        return nullptr;
    SetNumBoneWeights(bones);
    // A world batch can reuse the dynamic index buffer just filled by the
    // caller. Reusing the same mesh would reset its count and alias itself.
    auto& mesh = (vertices && indices) || (m_dynamicMesh &&
        (vertices == m_dynamicMesh.get() || indices == m_dynamicMesh.get())) ? m_batchMesh : m_dynamicMesh;
    if (!mesh) mesh.reset(new (std::nothrow) SourceMesh(*this, format, material, true));
    if (mesh) mesh->Reuse(format, material, vertices, indices);
    return mesh.get();
}

void ShaderAPI::DrawMesh(SourceMesh& mesh, MaterialPrimitiveType_t primitive, int first, int count)
{
    // A shared mesh can draw several material ranges. Source binds the
    // current range immediately before Draw, after acquiring the mesh.
    if (!m_material && mesh.Material())
        Bind(mesh.Material());
    mesh.BindBuffers();
    QueueDraw(primitive, first, count);
    if (m_draw.indexCount)
    {
        mesh.BindExtraStreams(m_draw);
        DrawBoundMaterial();
    }
}

void ShaderAPI::ComputeVertexDescription(unsigned char* data, VertexFormat_t format, MeshDesc_t& desc) const
{
    desc = {};
    static thread_local VertexLayout layout;
    if (data && SUCCEEDED(layout.Create(format)))
        layout.Describe(data, 0, desc);
}

int ShaderAPI::VertexFormatSize(VertexFormat_t format) const
{
    VertexLayout layout;
    return SUCCEEDED(layout.Create(format)) ? layout.Stride() : 0;
}

namespace
{
int DynamicVertexLimit(int stride)
{
    // LockMesh accepts at most 65535 vertices (16-bit mesh indices).
    return std::min(65535, int(DYNAMIC_VERTEX_BUFFER_MEMORY) / (stride > 0 ? stride : 32));
}
}

void ShaderAPI::GetMaxToRender(IMesh* mesh, bool /*untilFlush*/, int* vertices, int* indices)
{
    // The SDK asks for capacity BEFORE a mesh builder writes any data.
    // Dynamic LockMesh begins both buffers with DISCARD. This immediate
    // backend does not aggregate multiple dynamic locks into a pending batch,
    // so the current lock can use the full budget without flushing one.
    const int vertexLimit = DynamicVertexLimit(mesh ? VertexFormatSize(mesh->GetVertexFormat()) : 0);
    const auto* native = dynamic_cast<const SourceMesh*>(mesh);
    if (vertices) *vertices = native ? native->BatchVertexLimit(vertexLimit) : vertexLimit;
    if (indices) *indices = native ? native->BatchIndexLimit(INDEX_BUFFER_SIZE) : int(INDEX_BUFFER_SIZE);
}

int ShaderAPI::GetMaxVerticesToRender(IMaterial* material)
{
    return DynamicVertexLimit(material ? VertexFormatSize(material->GetVertexFormat()) : 0);
}

int ShaderAPI::GetMaxIndicesToRender() { return INDEX_BUFFER_SIZE; }
int ShaderAPI::GetCurrentDynamicVBSize() { return DYNAMIC_VERTEX_BUFFER_MEMORY; }
void ShaderAPI::DestroyVertexBuffers(bool)
{
    m_vertexBuffer = nullptr;
    m_indexBuffer = nullptr;
    m_draw = {};
    m_dynamicMesh.reset();
    m_batchMesh.reset();
    m_flexMesh.reset();
    m_presentation.ResetDynamicBuffers();
}
void ShaderAPI::EvictManagedResources() { m_presentation.ReleaseResources(); }
void ShaderAPI::HandleDeviceLost() { m_presentation.ReacquireResources(); }
void ShaderAPI::DXSupportLevelChanged() { ClearSnapshots(); }
void ShaderAPI::PurgeUnusedVertexAndPixelShaders() { m_materials.ReleaseDevice(); }
bool ShaderAPI::CanDownloadTextures() const { return m_device.GetTextures() != nullptr; }
bool ShaderAPI::SupportsShadowDepthTextures() { return true; }
ImageFormat ShaderAPI::GetShadowDepthTextureFormat() { return IMAGE_FORMAT_NV_INTZ; }
bool ShaderAPI::SupportsFetch4() { return false; }
bool ShaderAPI::SupportsMSAAMode(int samples) { return m_device.SupportsSamples(samples); }
bool ShaderAPI::SupportsCSAAMode(int, int) { return false; }
bool ShaderAPI::DoRenderTargetsNeedSeparateDepthBuffer() const { return false; }
bool ShaderAPI::OwnGPUResources(bool) { return m_accessAllowed; }

void ShaderAPI::SetDisallowAccess(bool disallow) { m_accessAllowed = !disallow; }
void ShaderAPI::EnableShaderShaderMutex(bool enable) { m_shaderMutex = enable; }
// Source hands off the immediate context at queue boundaries. Ownership can
// span idle time on the render thread while VGUI takes ShaderLock on the
// window thread. Never hold the shader lock across this handoff.
void ShaderAPI::AcquireThreadOwnership() {}
void ShaderAPI::ReleaseThreadOwnership() { FlushPendingDraws(); }
void ShaderAPI::ShaderLock() { if (m_shaderMutex) m_gpuMutex.lock(); }
void ShaderAPI::ShaderUnlock() { if (m_shaderMutex) { FlushPendingDraws(); m_gpuMutex.unlock(); } }

ShaderAPIOcclusionQuery_t ShaderAPI::CreateOcclusionQueryObject()
{
    if (auto* device = m_device.GetDevice())
    {
        const D3D11_QUERY_DESC desc{D3D11_QUERY_OCCLUSION, 0};
        Microsoft::WRL::ComPtr<ID3D11Query> query;
        if (SUCCEEDED(device->CreateQuery(&desc, query.GetAddressOf())))
            return reinterpret_cast<ShaderAPIOcclusionQuery_t>(query.Detach());
    }
    return INVALID_SHADERAPI_OCCLUSION_QUERY_HANDLE;
}

void ShaderAPI::DestroyOcclusionQueryObject(ShaderAPIOcclusionQuery_t handle)
{
    if (handle)
        reinterpret_cast<ID3D11Query*>(handle)->Release();
}

void ShaderAPI::BeginOcclusionQueryDrawing(ShaderAPIOcclusionQuery_t handle)
{
    if (handle && m_device.GetContext())
        m_device.GetContext()->Begin(reinterpret_cast<ID3D11Query*>(handle));
}

void ShaderAPI::EndOcclusionQueryDrawing(ShaderAPIOcclusionQuery_t handle)
{
    if (handle && m_device.GetContext())
        m_device.GetContext()->End(reinterpret_cast<ID3D11Query*>(handle));
}

int ShaderAPI::OcclusionQuery_GetNumPixelsRendered(ShaderAPIOcclusionQuery_t handle, bool flush)
{
    if (!handle || !m_device.GetContext())
        return OCCLUSION_QUERY_RESULT_ERROR;
    UINT64 samples = 0;
    auto* context = m_device.GetContext();
    const auto result = context->GetData(reinterpret_cast<ID3D11Query*>(handle), &samples, sizeof(samples),
        flush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH);
    if (FAILED(result))
        return OCCLUSION_QUERY_RESULT_ERROR;
    return result == S_FALSE ? OCCLUSION_QUERY_RESULT_PENDING : static_cast<int>(std::min<UINT64>(samples, INT_MAX));
}

float ShaderAPI::GammaToLinear_HardwareSpecific(float value) const
{
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

float ShaderAPI::LinearToGamma_HardwareSpecific(float value) const
{
    return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

void ShaderAPI::SetFloatRenderingParameter(int slot, float value)
{
    if (HasIndex(m_floatParams, slot)) m_floatParams[slot] = value;
}
void ShaderAPI::SetIntRenderingParameter(int slot, int value)
{
    if (HasIndex(m_intParams, slot)) m_intParams[slot] = value;
}
void ShaderAPI::SetVectorRenderingParameter(int slot, const Vector& value)
{
    if (HasIndex(m_vectorParams, slot)) m_vectorParams[slot] = value;
}
float ShaderAPI::GetFloatRenderingParameter(int slot) const
{
    return HasIndex(m_floatParams, slot) ? m_floatParams[slot] : 0.0f;
}
int ShaderAPI::GetIntRenderingParameter(int slot) const
{
    return HasIndex(m_intParams, slot) ? m_intParams[slot] : 0;
}
Vector ShaderAPI::GetVectorRenderingParameter(int slot) const
{
    return HasIndex(m_vectorParams, slot) ? m_vectorParams[slot] : Vector(0, 0, 0);
}

void ShaderAPI::PrintfVA(char* format, va_list args)
{
    if (!format)
        return;
    char message[1024];
    std::vsnprintf(message, sizeof(message), format, args);
    OutputDebugStringA(message);
}

void ShaderAPI::Printf(const char* format, ...)
{
    if (!format)
        return;
    va_list args;
    va_start(args, format);
    char message[1024];
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    OutputDebugStringA(message);
}
}
