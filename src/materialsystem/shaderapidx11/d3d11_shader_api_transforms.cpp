// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_shader_api.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <DirectXMath.h>
#include "tier1/convar.h"
#include "probe_shader.h"

#include "materialsystem/ishadersystem_declarations.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "../stdshaders/common_hlsl_cpp_consts.h"

namespace scp::dx11
{
namespace
{
using namespace DirectX;

const VMatrix Identity(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);

bool MatrixIndex(MaterialMatrixMode_t mode) { return mode >= 0 && mode < NUM_MATRIX_MODES; }

void Copy(VMatrix& target, const VMatrix& source)
{
    std::memcpy(&target[0][0], &source[0][0], 16 * sizeof(float));
}

VMatrix FromNative(FXMMATRIX value)
{
    XMFLOAT4X4 fields;
    XMStoreFloat4x4(&fields, value);
    VMatrix matrix;
    std::memcpy(&matrix[0][0], fields.m, sizeof(fields.m));
    return matrix;
}

XMMATRIX ToNative(const VMatrix& value)
{
    XMFLOAT4X4 fields;
    std::memcpy(fields.m, &value[0][0], sizeof(fields.m));
    return XMLoadFloat4x4(&fields);
}

VMatrix Multiply(const VMatrix& a, const VMatrix& b)
{
    return FromNative(XMMatrixMultiply(ToNative(a), ToNative(b)));
}

// MaterialSystem passes row-vector matrices. The shader DP4 registers and
// the internal stack use column vectors, with translation in column 3.
VMatrix FromSource(const float* fields)
{
    XMFLOAT4X4 source;
    std::memcpy(source.m, fields, sizeof(source.m));
    return FromNative(XMMatrixTranspose(XMLoadFloat4x4(&source)));
}

VMatrix Inverse(const VMatrix& value)
{
    XMVECTOR determinant;
    const auto result = XMMatrixInverse(&determinant, ToNative(value));
    if (std::abs(XMVectorGetX(determinant)) < 1e-15f)
        return Identity;
    return FromNative(result);
}
}

void ShaderAPI::MatrixMode(MaterialMatrixMode_t mode)
{
    if (MatrixIndex(mode))
        m_matrixMode = mode;
}

void ShaderAPI::PushMatrix()
{
    auto& stack = m_matrices[m_matrixMode];
    const auto top = stack.back();
    stack.push_back(top);
}

void ShaderAPI::PopMatrix()
{
    auto& stack = m_matrices[m_matrixMode];
    if (stack.size() > 1)
    {
        stack.pop_back();
        m_matricesDirty = true;
    }
}

void ShaderAPI::LoadMatrix(float* fields)
{
    if (!fields)
        return;
    Copy(m_matrices[m_matrixMode].back(), FromSource(fields));
    m_matricesDirty = true;
}

void ShaderAPI::MultMatrix(float* fields)
{
    if (!fields)
        return;
    const auto operand = FromSource(fields);
    auto& top = m_matrices[m_matrixMode].back();
    Copy(top, Multiply(top, operand));
    m_matricesDirty = true;
}

void ShaderAPI::MultMatrixLocal(float* fields)
{
    if (!fields)
        return;
    const auto operand = FromSource(fields);
    auto& top = m_matrices[m_matrixMode].back();
    Copy(top, Multiply(operand, top));
    m_matricesDirty = true;
}

void ShaderAPI::GetMatrix(MaterialMatrixMode_t mode, float* fields)
{
    if (MatrixIndex(mode) && fields)
    {
        const auto source = FromNative(XMMatrixTranspose(ToNative(m_matrices[mode].back())));
        std::memcpy(fields, &source[0][0], 16 * sizeof(float));
    }
}

void ShaderAPI::LoadIdentity()
{
    Copy(m_matrices[m_matrixMode].back(), Identity);
    m_matricesDirty = true;
}

void ShaderAPI::LoadCameraToWorld()
{
    Copy(m_matrices[m_matrixMode].back(), Inverse(m_matrices[MATERIAL_VIEW].back()));
    m_matricesDirty = true;
}

void ShaderAPI::Ortho(double left, double right, double bottom, double top, double nearZ, double farZ)
{
    if (left == right || bottom == top || nearZ == farZ)
        return;
#ifdef SCP_NATIVE_MATERIALS
    // Source VGUI uses a half-pixel origin. Resolve before its first full-
    // screen projection so bitmap glyphs and icons retain 1:1 pixel coverage.
    // Leave shadow, world-space UI and offscreen projections alone.
    if (m_device.SceneMS() && m_colorTarget == SHADER_RENDERTARGET_BACKBUFFER &&
        m_matrixMode == MATERIAL_PROJECTION && left == .5 && top == .5 &&
        nearZ == -1 && farZ == 1 && right-left == m_device.Width() && bottom-top == m_device.Height())
        m_device.ResolveScene(true);
#endif
    auto projection = FromNative(XMMatrixOrthographicOffCenterRH(left, right, bottom, top, nearZ, farZ));
    MultMatrix(&projection[0][0]);
    if (m_matrixMode == MATERIAL_PROJECTION)
    {
        m_nearZ = nearZ;
        m_farZ = farZ;
    }
}

void ShaderAPI::PerspectiveX(double fov, double aspect, double nearZ, double farZ)
{
    PerspectiveOffCenterX(fov, aspect, nearZ, farZ, 0, 1, 0, 1);
}

void ShaderAPI::PerspectiveOffCenterX(double fov, double aspect, double nearZ, double farZ,
    double bottom, double top, double left, double right)
{
    if (aspect <= 0 || fov <= 0 || fov >= 180 || nearZ <= 0 || farZ <= nearZ || left >= right || bottom >= top)
        return;
    const auto halfWidth = std::tan(XMConvertToRadians(static_cast<float>(fov)) * 0.5f) * nearZ;
    const auto halfHeight = halfWidth / aspect;
    auto projection = FromNative(XMMatrixPerspectiveOffCenterRH(
        (2 * left - 1) * halfWidth, (2 * right - 1) * halfWidth,
        (2 * bottom - 1) * halfHeight, (2 * top - 1) * halfHeight, nearZ, farZ));
    MultMatrix(&projection[0][0]);
    if (m_matrixMode == MATERIAL_PROJECTION)
    {
        m_nearZ = nearZ;
        m_farZ = farZ;
    }
}

void ShaderAPI::PickMatrix(int x, int y, int width, int height)
{
    if (!m_viewportCount || width <= 0 || height <= 0)
        return;
    const auto& viewport = m_viewports[0];
    VMatrix pick = Identity;
    pick[0][0] = static_cast<float>(viewport.m_nWidth) / width;
    pick[1][1] = static_cast<float>(viewport.m_nHeight) / height;
    pick[3][0] = static_cast<float>(viewport.m_nWidth - 2 * (x - viewport.m_nTopLeftX)) / width;
    pick[3][1] = static_cast<float>(2 * (y - viewport.m_nTopLeftY) - viewport.m_nHeight) / height;
    MultMatrix(&pick[0][0]);
}

void ShaderAPI::Rotate(float angle, float x, float y, float z)
{
    if (x == 0 && y == 0 && z == 0)
        return;
    auto transform = FromNative(XMMatrixRotationAxis(XMVectorSet(x, y, z, 0), XMConvertToRadians(angle)));
    MultMatrix(&transform[0][0]);
}

void ShaderAPI::Translate(float x, float y, float z)
{
    auto transform = FromNative(XMMatrixTranslation(x, y, z));
    MultMatrix(&transform[0][0]);
}

void ShaderAPI::Scale(float x, float y, float z)
{
    auto transform = FromNative(XMMatrixScaling(x, y, z));
    MultMatrix(&transform[0][0]);
}

void ShaderAPI::ScaleXY(float x, float y) { Scale(x, y, 1); }

void ShaderAPI::GetWorldSpaceCameraPosition(float* data) const
{
    if (!data)
        return;
    const auto camera = Inverse(m_matrices[MATERIAL_VIEW].back());
    for (int axis = 0; axis < 3; ++axis)
        data[axis] = camera[axis][3];
}

namespace {
constexpr int MaterialThread = FCVAR_MATERIAL_SYSTEM_THREAD;
ConVar contactQuality("r_contact_shadows_quality","1",MaterialThread,"Step budget: 4, 8, 12",true,0,true,2);
ConVar contactSteps("r_contact_shadows_steps","0",MaterialThread,"Override steps (0 = preset)",true,0,true,12);
ConVar contactDistance("r_contact_shadows_distance","16",MaterialThread,"Maximum ray length",true,0,true,64);
ConVar contactThickness("r_contact_shadows_thickness","2",MaterialThread,"View-space thickness",true,.05f,true,16);
ConVar contactBias("r_contact_shadows_bias","0.35",MaterialThread,"Receiver bias",true,.01f,true,4);
ConVar contactIntensity("r_contact_shadows_intensity","0.65",MaterialThread,"Maximum light reduction",true,0,true,1);
}

int ShaderAPI::PrepareContact(const MaterialPass& pass)
{
    if (!pass.blend.RenderTarget[0].BlendEnable ||
        pass.blend.RenderTarget[0].DestBlend != D3D11_BLEND_ONE ||
        m_colorTarget != SHADER_RENDERTARGET_BACKBUFFER || m_depthTarget != SHADER_RENDERTARGET_DEPTHBUFFER ||
        m_viewportCount != 1 || !InFlashlightMode()) return 0;
    const auto& name = pass.pixelShader;
    int coord = ProbeBindingFor(name).worldTexCoord;
    if (name == "flashlight_ps20b" || name == "flashlight_ps20") coord = 5;
    if (name == "skin_ps20b" || name == "skin_ps30") coord = 6;

    const auto& v = m_viewports.front();
    const auto& p = m_matrices[MATERIAL_PROJECTION].back();
    if (coord <= 0 || !pass.depth.DepthEnable || pass.depth.DepthWriteMask != D3D11_DEPTH_WRITE_MASK_ZERO ||
        v.m_nTopLeftX || v.m_nTopLeftY || v.m_nWidth <= 0 || v.m_nHeight <= 0 ||
        UINT(v.m_nWidth) > m_device.Width() || UINT(v.m_nHeight) > m_device.Height() ||
        v.m_flMinZ != 0 || v.m_flMaxZ != 1 || std::abs(p[3][2]) < .99f || p[3][3] != 0 ||
        !contactDistance.GetFloat() || !contactIntensity.GetFloat() || !m_device.ReadOnlyDepth()) return 0;
    const auto vp = Multiply(p,m_matrices[MATERIAL_VIEW].back());
    const auto& light = m_flashlight.m_vecLightOrigin;
    const int steps = contactSteps.GetInt() ? contactSteps.GetInt() : 4*(1+contactQuality.GetInt());
    const float constants[12] = {light.x,light.y,light.z,contactDistance.GetFloat(),
        contactThickness.GetFloat(),contactBias.GetFloat(),contactIntensity.GetFloat(),float(steps),
        float(v.m_nWidth),float(v.m_nHeight),p[2][2]/p[3][2],p[2][3]};
    for (auto value : constants) if (!std::isfinite(value)) return 0;
    auto& ps = m_device.GetShaderConstants(true);
    ps.SetFloat(240,&vp[0][0],4);
    ps.SetFloat(244,constants,3);
    return m_device.SceneMS() ? -coord : coord;
}

void ShaderAPI::CommitTransforms()
{
    if (!m_matricesDirty)
        return;
    const auto& model = m_matrices[MATERIAL_MODEL].back();
    const auto& view = m_matrices[MATERIAL_VIEW].back();
    const auto& projection = m_matrices[MATERIAL_PROJECTION].back();
    const auto modelView = Multiply(view, model);
    const auto viewProj = Multiply(projection, view);
    const auto mvp = Multiply(viewProj, model);
    SetVertexShaderConstant(VERTEX_SHADER_MODELVIEWPROJ, &mvp[0][0], 4, false);
    SetVertexShaderConstant(VERTEX_SHADER_VIEWPROJ, &viewProj[0][0], 4, false);
    SetVertexShaderConstant(VERTEX_SHADER_MODELVIEWPROJ_THIRD_ROW, mvp[2], 1, false);
    SetVertexShaderConstant(VERTEX_SHADER_VIEWPROJ_THIRD_ROW, viewProj[2], 1, false);
    SetVertexShaderConstant(VERTEX_SHADER_VIEWMODEL, &modelView[0][0], 4, false);
    if (m_numBones == 0)
        SetVertexShaderConstant(VERTEX_SHADER_MODEL, &model[0][0], 3, false);
    float eye[4]{0, 0, 0, m_fogZ};
    GetWorldSpaceCameraPosition(eye);
    SetVertexShaderConstant(VERTEX_SHADER_CAMERA_POS, eye, 1, false);
    m_matricesDirty = false;
}

void ShaderAPI::LoadBoneMatrix(int index, const float* fields)
{
    if (index < 0 || index >= NUM_MODEL_TRANSFORMS || !fields)
        return;
    std::copy_n(fields, m_bones[index].size(), m_bones[index].begin());
}

void ShaderAPI::SetSkinningMatrices()
{
    if (m_numBones > 0)
        // SetNumBoneWeights is the number of influences per vertex, not
        // the size of the palette. A three-weight draw can index all 53 bones.
        SetVertexShaderConstant(VERTEX_SHADER_MODEL, m_bones.front().data(), NUM_MODEL_TRANSFORMS * 3, false);
    else
        m_matricesDirty = true;
}

void ShaderAPI::SetNumBoneWeights(int count)
{
    if (m_numBones && !count)
        m_matricesDirty = true;
    m_numBones = std::clamp(count, 0, NUM_MODEL_TRANSFORMS);
}

int ShaderAPI::GetCurrentNumBones() const { return m_numBones; }

void ShaderAPI::Color4f(float r, float g, float b, float a)
{
    m_modulation = {r, g, b, a};
    SetVertexShaderConstant(VERTEX_SHADER_MODULATION_COLOR, m_modulation.data(), 1, false);
}
void ShaderAPI::Color3f(float r, float g, float b) { Color4f(r, g, b, 1); }
void ShaderAPI::Color3fv(const float* data) { if (data) Color3f(data[0], data[1], data[2]); }
void ShaderAPI::Color4fv(const float* data) { if (data) Color4f(data[0], data[1], data[2], data[3]); }
void ShaderAPI::Color3ub(unsigned char r, unsigned char g, unsigned char b) { Color4ub(r, g, b, 255); }
void ShaderAPI::Color4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    Color4f(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}
void ShaderAPI::Color3ubv(const unsigned char* data) { if (data) Color3ub(data[0], data[1], data[2]); }
void ShaderAPI::Color4ubv(const unsigned char* data) { if (data) Color4ub(data[0], data[1], data[2], data[3]); }

void ShaderAPI::SetStandardVertexShaderConstants(float overbright)
{
    if (std::isfinite(overbright) && overbright >= 0.f) m_bakedLightOverbright = overbright;
    const float c0[] = {0, 1, 2, 0.5f};
    const float c1[] = {1.0f / 2.2f, overbright, 1.0f / 3.0f, overbright != 0 ? 1.0f / overbright : 0};
    SetVertexShaderConstant(VERTEX_SHADER_MATH_CONSTANTS0, c0, 1, false);
    SetVertexShaderConstant(VERTEX_SHADER_MATH_CONSTANTS1, c1, 1, false);
}

MaterialFogMode_t ShaderAPI::GetSceneFogMode() { return m_fogMode; }
MaterialFogMode_t ShaderAPI::GetCurrentFogType() const { return m_fogMode; }
void ShaderAPI::SceneFogMode(MaterialFogMode_t mode) { m_fogMode = mode; }
void ShaderAPI::SceneFogColor3ub(unsigned char r, unsigned char g, unsigned char b) { m_fogColor = {r, g, b}; }
void ShaderAPI::GetSceneFogColor(unsigned char* rgb) { if (rgb) std::copy(m_fogColor.begin(), m_fogColor.end(), rgb); }
void ShaderAPI::SceneFogRadial(bool radial) { m_fogRadial = radial; }
bool ShaderAPI::GetSceneFogRadial() { return m_fogRadial; }
void ShaderAPI::FogStart(float start) { m_fogStart = start; }
void ShaderAPI::FogEnd(float end) { m_fogEnd = end; }
void ShaderAPI::SetFogZ(float z) { m_fogZ = z; m_matricesDirty = true; }
void ShaderAPI::FogMaxDensity(float density) { m_fogDensity = std::clamp(density, 0.0f, 1.0f); }
void ShaderAPI::GetFogDistances(float* start, float* end, float* z)
{
    if (start) *start = m_fogStart;
    if (end) *end = m_fogEnd;
    if (z) *z = m_fogZ;
}
int ShaderAPI::GetPixelFogCombo() { return GetPixelFogCombo1(false); }
int ShaderAPI::GetPixelFogCombo1(bool supportsRadial)
{
    return m_fogMode == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ? 1 :
        m_fogMode == MATERIAL_FOG_LINEAR && supportsRadial && m_fogRadial ? 2 : 0;
}

void ShaderAPI::SetPixelShaderFogParams(int reg)
{
    const float span = m_fogEnd - m_fogStart;
    const float inverseRange = (span > 0 && m_fogMode != MATERIAL_FOG_NONE) ? 1.0f / span : 0;
    const float params[] = {m_fogEnd * inverseRange, m_fogZ, inverseRange == 0 ? 0 : m_fogDensity, inverseRange};
    SetPixelShaderConstant(reg, params, 1, false);
}

void ShaderAPI::SetPSNearAndFarZ(int reg)
{
    const float range = m_farZ - m_nearZ;
    const float params[] = {m_nearZ, m_farZ, range, range != 0 ? 1.0f / range : 0};
    SetPixelShaderConstant(reg, params, 1, false);
}

void ShaderAPI::SetDepthFeatheringPixelShaderConstant(int index, float scale)
{
    const float params[] = {m_nearZ, m_farZ, scale, 0};
    SetPixelShaderConstant(index, params, 1, false);
}

void ShaderAPI::SetToneMappingScaleLinear(const Vector& scale)
{
    m_toneMap = scale;
    // common_ps_fxc.h uses c30 for exposure, lightmaps, envmaps and gamma exposure.
    const auto hdr = m_hardware.GetHDRType();
    const float linear = hdr == HDR_TYPE_NONE ? 1.f : std::max(0.0f, scale.x);
    const float envScale = hdr == HDR_TYPE_INTEGER ? 16.f : 1.f;
    const float values[] = {linear, GetLightMapScaleFactor(), envScale, std::pow(linear, 1.0f / 2.2f)};
    SetPixelShaderConstant(TONE_MAPPING_SCALE_PSH_CONSTANT, values, 1, false);
}
const Vector& ShaderAPI::GetToneMappingScaleLinear() const { return m_toneMap; }
float ShaderAPI::GetLightMapScaleFactor() const
{
    // BuildGammaTable divides LDR lightmaps by OVERBRIGHT in gamma space.
    // The lightmap sampler has already decoded them to linear RGB here.
    static const float ldrScale = std::pow(OVERBRIGHT, 2.2f);
    // Integer HDR lightmaps store linear intensity divided by sixteen.
    if (m_hardware.GetHDRType() == HDR_TYPE_INTEGER) return 16.f;
    return m_hardware.GetHDRType() == HDR_TYPE_NONE ? ldrScale : 1.f;
}
void ShaderAPI::SetLightingOrigin(Vector origin) { m_lightingOrigin = origin; }
// The unrolled vs_2_0 combinations support NUM_LIGHTS from 0 to 2.
int ShaderAPI::GetMaxLights() const { return 2; }
void ShaderAPI::SetLight(int index, const LightDesc_t& light)
{
    if (index >= 0 && index < GetMaxLights())
        m_lights[index] = light;
}
const LightDesc_t& ShaderAPI::GetLight(int index) const
{
    static const LightDesc_t disabled{};
    return index >= 0 && index < GetMaxLights() ? m_lights[index] : disabled;
}
void ShaderAPI::DisableAllLocalLights()
{
    for (auto& light : m_lights)
        light.m_Type = MATERIAL_LIGHT_DISABLE;
}
int ShaderAPI::GetCurrentLightCombo() const
{
    return static_cast<int>(std::count_if(m_lights.begin(), m_lights.end(), [](const auto& light) {
        return light.m_Type != MATERIAL_LIGHT_DISABLE;
    }));
}

void ShaderAPI::SetAmbientLight(float r, float g, float b)
{
    m_explicitAmbient = true;
    for (auto& direction : m_ambient)
        direction.Init(r, g, b, 1);
}
void ShaderAPI::SetAmbientLightCube(Vector4D cube[6])
{
    if (!cube) return;
    m_explicitAmbient = true;
    std::copy_n(cube, m_ambient.size(), m_ambient.begin());
}
void ShaderAPI::SetVertexShaderStateAmbientLightCube()
{
    SetVertexShaderConstant(VERTEX_SHADER_AMBIENT_LIGHT, m_ambient.front().Base(), m_ambient.size(), false);
    CommitVertexLights();
}

void ShaderAPI::CommitVertexLights(bool nativeModel)
{
    // common_vs_fxc.h LightInfo occupies five consecutive float4 registers.
    float data[2][5][4]{};
    float nativeLighting[4]{0.f, 0.f, m_explicitAmbient ? 1.f : 0.f, m_bakedLightOverbright};
    int count = 0;
    for (const auto& light : m_lights)
    {
        if (light.m_Type == MATERIAL_LIGHT_DISABLE || count == 2)
            continue;
        nativeLighting[count] = std::isfinite(light.m_Range) ? std::max(0.f, light.m_Range) : 0.f;
        auto& dst = data[count++];
        const bool spot = light.m_Type == MATERIAL_LIGHT_SPOT;
        const bool directional = light.m_Type == MATERIAL_LIGHT_DIRECTIONAL;
        std::copy_n(light.m_Color.Base(), 3, dst[0]);
        dst[0][3] = directional ? 1.f : 0.f;
        if (spot || directional)
            std::copy_n(light.m_Direction.Base(), 3, dst[1]);
        dst[1][3] = spot ? 1.f : 0.f;
        if (!directional)
            std::copy_n(light.m_Position.Base(), 3, dst[2]);
        dst[3][0] = spot ? light.m_Falloff : 1.f;
        dst[3][1] = spot ? light.m_ThetaDot : 1.f;
        dst[3][2] = spot ? light.m_PhiDot : -1.f;
        dst[3][3] = 1.f / std::max(0.0001f, dst[3][1] - dst[3][2]);
        dst[4][0] = directional ? 1.f : light.m_Attenuation0;
        dst[4][1] = directional ? 0.f : light.m_Attenuation1;
        dst[4][2] = directional ? 0.f : light.m_Attenuation2;
    }
    SetVertexShaderConstant(VERTEX_SHADER_LIGHTS, &data[0][0][0], 10, false);
    if (nativeModel)
        SetVertexShaderConstant(VERTEX_SHADER_SHADER_SPECIFIC_CONST_9, nativeLighting, 1, false);
}
void ShaderAPI::SetPixelShaderStateAmbientLightCube(int reg, bool black)
{
    const float zero[24]{};
    SetPixelShaderConstant(reg, black ? zero : m_ambient.front().Base(), m_ambient.size(), false);
}
float ShaderAPI::GetAmbientLightCubeLuminance()
{
    float sum = 0;
    for (const auto& face : m_ambient)
        sum += face.x * 0.2126f + face.y * 0.7152f + face.z * 0.0722f;
    return sum / m_ambient.size();
}
void ShaderAPI::GetDX9LightState(LightState_t* lights) const
{
    if (lights)
    {
        const bool ambient = std::any_of(m_ambient.begin(), m_ambient.end(), [](const auto& v) {
            return v.x != 0 || v.y != 0 || v.z != 0;
        });
        *lights = {GetCurrentLightCombo(), ambient, m_draw.color != nullptr, false};
    }
}

bool ShaderAPI::ShouldWriteDepthToDestAlpha() const
{
    return GetIntRenderingParameter(INT_RENDERPARM_WRITE_DEPTH_TO_DESTALPHA) != 0;
}

void ShaderAPI::SetFlashlightState(const FlashlightState_t& state, const VMatrix& transform)
{
    SetFlashlightStateEx(state, transform, nullptr);
}
void ShaderAPI::SetFlashlightStateEx(const FlashlightState_t& state, const VMatrix& transform, ITexture* depth)
{
    m_flashlight = state;
    Copy(m_flashlightTransform, transform);
    m_flashlightDepth = depth;
    m_inFlashlight = true;
}
bool ShaderAPI::InFlashlightMode() const { return m_util ? m_util->InFlashlightMode() : m_inFlashlight; }
const FlashlightState_t& ShaderAPI::GetFlashlightState(VMatrix& transform) const
{
    return GetFlashlightStateEx(transform, nullptr);
}
const FlashlightState_t& ShaderAPI::GetFlashlightStateEx(VMatrix& transform, ITexture** depth) const
{
    Copy(transform, m_flashlightTransform);
    if (depth)
        *depth = m_flashlightDepth;
    return m_flashlight;
}

bool ShaderAPI::InEditorMode() const { return m_util && m_util->InEditorMode(); }
MorphFormat_t ShaderAPI::GetBoundMorphFormat() { return m_util ? m_util->GetBoundMorphFormat() : 0; }
bool ShaderAPI::IsHWMorphingEnabled() const { return false; }
void ShaderAPI::GetLightmapDimensions(int* width, int* height)
{
    if (m_util)
        m_util->GetLightmapDimensions(width, height);
    else
        GetStandardTextureDimensions(width, height, TEXTURE_LIGHTMAP);
}
}
