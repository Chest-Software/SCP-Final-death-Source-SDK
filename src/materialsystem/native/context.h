// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "targets.h"
#include "tier1/memstack.h"
#include <array>

namespace
{
class HardwareContext : public RenderTargets
{
    bool flashlight = false;
    bool clipping = true;
    std::vector<std::array<float,4>> planes;
    ITexture* localCube = nullptr;
    bool depthValid = false;
    bool hasAmbientCube = false;
    IMesh* batchIndices = nullptr;
    IMesh* batch = nullptr;
    float exposure = 1.f, exposureGoal = 1.f;
    int dataRefs = 0;
    // StudioRender unlocks its bone palette before the client fills it in
    // DrawModelSetup. Keep the addresses stable until submission completes.
    // Reserve virtual address space only. Commit on demand in 64 KiB chunks.
    CMemoryStack renderData;
    struct Query
    {
        ShaderAPIOcclusionQuery_t handle;
        int samples = 0;
        bool pending = false;
    };
    static Query* Cast(OcclusionQueryObjectHandle_t h) { return reinterpret_cast<Query*>(h); }
    MaterialHeightClipMode_t heightMode = MATERIAL_HEIGHTCLIPMODE_DISABLE;
protected:
    void FinishRenderData()
    {
        if (!dataRefs) renderData.FreeAll(false);
    }
    void ResetLevelContextState()
    {
        hasAmbientCube = false;
        dataRefs = 0;
        renderData.FreeAll();
        BindLocalCubemap(nullptr);
        batchIndices = batch = nullptr;
        flashlight = false;
        heightMode = MATERIAL_HEIGHTCLIPMODE_DISABLE;
        if (api)
        {
            for (size_t i = 0; i < planes.size(); ++i)
                api->EnableClipPlane(int(i), false);
            api->DisableAllLocalLights();
            api->SetAmbientLight(1.f,1.f,1.f);
            SetFullScreenDepthTextureValidityFlag(false);
        }
        depthValid = false;
        planes.clear();
        clipping = true;
    }

private:
    static void Transpose(const VMatrix& m, float* rows)
    {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) rows[i*4+j] = m[j][i];
    }
public:
    bool EnableClipping(bool enabled) override
    {
        bool old = clipping;
        if (enabled != old)
            for (int i = 0; i < int(planes.size()); ++i) api->EnableClipPlane(i,enabled);
        clipping = enabled;
        return old;
    }
    void PushCustomClipPlane(const float* p) override
    {
        int i = int(planes.size());
        planes.push_back({p[0],p[1],p[2],p[3]});
        api->SetClipPlane(i,p);
        api->EnableClipPlane(i,clipping);
    }
    void PopCustomClipPlane() override
    {
        if (planes.empty()) return;
        planes.pop_back();
        api->EnableClipPlane(int(planes.size()),false);
    }
    void SetRenderTargetEx(int slot, ITexture* target) override
    {
        if (!slot) return SetRenderTarget(target);
        auto* t = dynamic_cast<Texture*>(target);
        api->SetRenderTargetEx(slot, t ? t->handle : SHADER_RENDERTARGET_NONE, SHADER_RENDERTARGET_NONE);
    }
    void PerformFullScreenStencilOperation() override { api->PerformFullScreenStencilOperation(); }
    void ResetToneMappingScale(float scale) override
    {
        exposure = exposureGoal = std::max(0.f,scale);
        api->SetToneMappingScaleLinear(Vector(exposure,exposure,exposure));
    }
    void SetGoalToneMappingScale(float scale) override { exposureGoal = std::max(0.f,scale); }
    void AdvanceExposure(float dt)
    {
        exposure += (exposureGoal - exposure)*(1.f-std::exp(-std::max(0.f,dt)*3.f));
    }
    void BeginLightingFrame() { hasAmbientCube = false; }
    void TurnOnToneMapping() override { api->SetToneMappingScaleLinear(Vector(exposure,exposure,exposure)); }
    IMesh* GetFlexMesh() override { return api->GetFlexMesh(); }
    void* LockRenderData(int bytes) override
    {
        if (bytes <= 0) return nullptr;
        if (!renderData.GetBase() && !renderData.Init(128u*1024*1024, 64u*1024, 0, 16))
            return nullptr;
        if (bytes > renderData.GetMaxSize() - renderData.GetUsed()) return nullptr;
        auto* data = renderData.Alloc(bytes, true);
        if (!data) return nullptr;
        AddRefRenderData();
        return data;
    }
    void AddRefRenderData() override { ++dataRefs; }
    void ReleaseRenderData() override
    {
        if (dataRefs && !--dataRefs && !IsInFrame()) FinishRenderData();
    }
    void UnlockRenderData(void* data) override { if (data && IsRenderData(data)) ReleaseRenderData(); }
    bool IsRenderData(const void* ptr) const override
    {
        if (!ptr) return true;
        const auto* base = renderData.GetBase();
        return base && uintptr_t(ptr) - uintptr_t(base) <
            size_t(const_cast<CMemoryStack&>(renderData).GetUsed());
    }
    float ComputePixelDiameterOfSphere(const Vector& center, float radius) override
    {
        VMatrix view, projection, model;
        GetMatrix(MATERIAL_VIEW, &view);
        GetMatrix(MATERIAL_PROJECTION, &projection);
        GetMatrix(MATERIAL_MODEL, &model);
        ShaderViewport_t vp{};
        if (!api->GetViewports(&vp,1)) return 0.f;
        const Vector v = view * (model * center);
        const float w = projection[3][2]*v.z + projection[3][3];
        return std::abs(radius*projection[1][1]*vp.m_nHeight) / std::max(.001f,std::abs(w));
    }
    float ComputePixelWidthOfSphere(const Vector& v, float r) override { return 2*ComputePixelDiameterOfSphere(v,r); }
    OcclusionQueryObjectHandle_t CreateOcclusionQueryObject() override
    {
        auto h = api->CreateOcclusionQueryObject();
        return h ? reinterpret_cast<OcclusionQueryObjectHandle_t>(new Query{h}) : nullptr;
    }
    void DestroyOcclusionQueryObject(OcclusionQueryObjectHandle_t h) override
    {
        if (auto* q = Cast(h)) { api->DestroyOcclusionQueryObject(q->handle); delete q; }
    }
    void ResetOcclusionQueryObject(OcclusionQueryObjectHandle_t h) override
    {
        if (auto* q = Cast(h)) { q->samples = 0; q->pending = false; }
    }
    void BeginOcclusionQueryDrawing(OcclusionQueryObjectHandle_t h) override
    {
        if (auto* q = Cast(h)) api->BeginOcclusionQueryDrawing(q->handle);
    }
    void EndOcclusionQueryDrawing(OcclusionQueryObjectHandle_t h) override
    {
        if (auto* q = Cast(h)) { api->EndOcclusionQueryDrawing(q->handle); q->pending = true; }
    }
    int OcclusionQuery_GetNumPixelsRendered(OcclusionQueryObjectHandle_t h) override
    {
        auto* q = Cast(h);
        if (!q) return 0;
        if (q->pending)
        {
            const int count = api->OcclusionQuery_GetNumPixelsRendered(q->handle,false);
            if (count >= 0) { q->samples = count; q->pending = false; }
        }
        return q->samples;
    }
    int CompareMaterialCombos(IMaterial* a, IMaterial* b, int pageA, int pageB) override
    {
        if (a != b)
        {
            if (!a || !b) return a ? 1 : -1;
            const auto va = a->GetVertexFormat(), vb = b->GetVertexFormat();
            if (va != vb) return va < vb ? -1 : 1;
            const int shader = _stricmp(a->GetShaderName(),b->GetShaderName());
            if (shader) return shader;
            const int ia = a->GetEnumerationID(), ib = b->GetEnumerationID();
            if (ia != ib) return ia < ib ? -1 : 1;
        }
        return (pageA > pageB) - (pageA < pageB);
    }
    void BeginBatch(IMesh* indices) override { batchIndices = indices; batch = nullptr; }
    void BindBatch(IMesh* vertices, IMaterial* material) override
    {
        if (material) Bind(material, nullptr);
        batch = api->GetDynamicMesh(GetCurrentMaterial(), 0, false, vertices, batchIndices);
        if (batch) batch->SetPrimitiveType(MATERIAL_TRIANGLES);
    }
    void DrawBatch(int first, int count) override
    {
        if (batch && count > 0) batch->Draw(first,count);
    }
    void EndBatch() override { batch = batchIndices = nullptr; }
    void BindVertexBuffer(int stream, IVertexBuffer* buffer, int offset, int first, int count, VertexFormat_t fmt, int reps) override
    {
        api->BindVertexBuffer(stream, buffer, offset, first, count, fmt, reps);
    }
    void BindIndexBuffer(IIndexBuffer* buffer, int offset) override { api->BindIndexBuffer(buffer, offset); }
    void Draw(MaterialPrimitiveType_t type, int first, int count) override { api->Draw(type, first, count); }
    void BindLocalCubemap(ITexture* t) override
    {
        if (localCube == t) return;
        if (t) t->IncrementReferenceCount();
        if (localCube) localCube->DecrementReferenceCount();
        localCube = t;
    }
    ITexture* GetLocalCubemap() override { return localCube; }
    void CopyRenderTargetToTexture(ITexture* t) override
    {
        if (auto* tex = dynamic_cast<Texture*>(t)) api->CopyRenderTargetToTexture(tex->handle);
    }
    void CopyRenderTargetToTextureEx(ITexture* t, int slot, Rect_t* from, Rect_t* to) override
    {
        if (auto* tex = dynamic_cast<Texture*>(t)) api->CopyRenderTargetToTextureEx(tex->handle, slot, from, to);
    }
    void CopyTextureToRenderTargetEx(int slot, ITexture* t, Rect_t* from, Rect_t* to) override
    {
        if (auto* tex = dynamic_cast<Texture*>(t)) api->CopyTextureToRenderTargetEx(slot, tex->handle, from, to);
    }
    void SetFullScreenDepthTextureValidityFlag(bool valid) override
    {
        depthValid = valid;
        auto it = textures.find("_rt_resolvedfullframedepth");
        api->SetStandardTextureHandle(TEXTURE_FRAME_BUFFER_FULL_DEPTH, valid && it != textures.end()
            ? it->second.handle : INVALID_SHADERAPI_TEXTURE_HANDLE);
    }
    ICallQueue* GetCallQueue() override { return nullptr; } // immediate context
    void LoadMatrix(const VMatrix& m) override
    {
        float rows[16]; Transpose(m, rows); api->LoadMatrix(rows);
    }
    void MultMatrix(const VMatrix& m) override
    {
        float rows[16]; Transpose(m, rows); api->MultMatrix(rows);
    }
    void MultMatrixLocal(const VMatrix& m) override
    {
        float rows[16]; Transpose(m, rows); api->MultMatrixLocal(rows);
    }
    void LoadMatrix(const matrix3x4_t& m) override { LoadMatrix(VMatrix(m)); }
    void MultMatrix(const matrix3x4_t& m) override { MultMatrix(VMatrix(m)); }
    void MultMatrixLocal(const matrix3x4_t& m) override { MultMatrixLocal(VMatrix(m)); }
    void GetMatrix(MaterialMatrixMode_t mode, VMatrix* m) override
    {
        float rows[16]{};
        api->GetMatrix(mode, rows);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) (*m)[i][j] = rows[j*4+i];
    }
    void GetMatrix(MaterialMatrixMode_t mode, matrix3x4_t* m) override
    {
        VMatrix temp;
        GetMatrix(mode, &temp);
        temp.Set3x4(*m);
    }
    void LoadBoneMatrix(int index, const matrix3x4_t& m) override { api->LoadBoneMatrix(index, &m[0][0]); }
    void Ortho(double l, double t, double r, double b, double zn, double zf) override
    {
        if (std::getenv("SCP_DX11_UI_TRACE"))
        {
            static unsigned calls = 0;
            if (calls++ < 12)
            {
                float before[16]{}, after[16]{};
                api->GetMatrix(MATERIAL_PROJECTION, before);
                api->Ortho(l, r, b, t, zn, zf);
                api->GetMatrix(MATERIAL_PROJECTION, after);
                std::fprintf(stderr,
                    "Native Ortho left=%g top=%g right=%g bottom=%g near=%g far=%g projY (%g,%g) -> (%g,%g)\n",
                    l,t,r,b,zn,zf,before[5],before[13],after[5],after[13]);
                return;
            }
        }
        api->Ortho(l, r, b, t, zn, zf);
    }
    void DepthRange(float zn, float zf) override
    {
        ShaderViewport_t vp;
        if (api->GetViewports(&vp, 1))
        {
            vp.m_flMinZ = zn; vp.m_flMaxZ = zf;
            api->SetViewports(1, &vp);
        }
    }
    void FogMode(MaterialFogMode_t m) override { api->SceneFogMode(m); }
    MaterialFogMode_t GetFogMode() override { return api->GetSceneFogMode(); }
    void FogRadial(bool radial) override { api->SceneFogRadial(radial); }
    bool GetFogRadial() override { return api->GetSceneFogRadial(); }
    void FogColor3ub(unsigned char r, unsigned char g, unsigned char b) override { api->SceneFogColor3ub(r,g,b); }
    void FogColor3ubv(const unsigned char* rgb) override { FogColor3ub(rgb[0],rgb[1],rgb[2]); }
    void FogColor3fv(const float* rgb) override { FogColor3f(rgb[0],rgb[1],rgb[2]); }
    void FogColor3f(float r, float g, float b) override
    {
        auto channel = [](float f) { return static_cast<unsigned char>(std::clamp(f,0.f,1.f)*255.f + .5f); };
        FogColor3ub(channel(r),channel(g),channel(b));
    }
    void GetFogColor(unsigned char* rgb) override { api->GetSceneFogColor(rgb); }
    void SetFlashlightMode(bool enabled) override { flashlight = enabled; }
    bool GetFlashlightMode() const override { return flashlight; }
    MaterialHeightClipMode_t GetHeightClipMode() override { return heightMode; }
    void SetHeightClipMode(MaterialHeightClipMode_t mode) override
    {
        if (mode != heightMode) api->SetHeightClipMode(mode);
        heightMode = mode;
    }
    void SetHeightClipZ(float z) override { api->SetHeightClipZ(z); }
    void GetWorldSpaceCameraPosition(Vector* pos) override
    {
        float xyz[4]{};
        api->GetWorldSpaceCameraPosition(xyz);
        if (pos) pos->Init(xyz[0], xyz[1], xyz[2]);
    }
    void GetWorldSpaceCameraVectors(Vector* forward, Vector* right, Vector* up) override
    {
        VMatrix view;
        GetMatrix(MATERIAL_VIEW, &view);
        if (forward) forward->Init(-view[2][0], -view[2][1], -view[2][2]);
        if (right) right->Init(view[0][0], view[0][1], view[0][2]);
        if (up) up->Init(view[1][0], view[1][1], view[1][2]);
    }

    void SetAmbientLight(float r, float g, float b) override
    {
        // StudioRender supplies the shader cube and then zeros the legacy
        // fixed-function ambient. ShaderAPI has one shared ambient slot.
        // Preserve the cube, including a deliberately black six-face cube.
        if (hasAmbientCube && r == 0.f && g == 0.f && b == 0.f) return;
        hasAmbientCube = false;
        api->SetAmbientLight(r, g, b);
    }
    void SetLight(int lightNum, const LightDesc_t& desc) override { api->SetLight(lightNum, desc); }
    void SetAmbientLightCube(Vector4D cube[6]) override
    {
        hasAmbientCube = cube != nullptr;
        api->SetAmbientLightCube(cube);
    }
    void PushMatrix() override { api->PushMatrix(); }
    void PopMatrix() override { api->PopMatrix(); }
    void PerspectiveX(double fovx, double aspect, double zNear, double zFar) override { api->PerspectiveX(fovx, aspect, zNear, zFar); }
    void PickMatrix(int x, int y, int width, int height) override { api->PickMatrix(x, y, width, height); }
    void Rotate(float angle, float x, float y, float z) override { api->Rotate(angle, x, y, z); }
    void Translate(float x, float y, float z) override { api->Translate(x, y, z); }
    void Scale(float x, float y, float z) override { api->Scale(x, y, z); }
    void CullMode(MaterialCullMode_t cullMode) override { api->CullMode(cullMode); }
    void FogStart(float fStart) override { api->FogStart(fStart); }
    void FogEnd(float fEnd) override { api->FogEnd(fEnd); }
    void SetFogZ(float fogZ) override { api->SetFogZ(fogZ); }
    void SetNumBoneWeights(int numBones) override { api->SetNumBoneWeights(numBones); }
    void OverrideDepthEnable(bool bEnable, bool bDepthEnable) override { api->OverrideDepthEnable(bEnable, bDepthEnable); }
    void SetFlashlightState(const FlashlightState_t &state, const VMatrix &worldToTexture) override { api->SetFlashlightState(state, worldToTexture); }
    void EnableUserClipTransformOverride(bool bEnable) override { api->EnableUserClipTransformOverride(bEnable); }
    void UserClipTransform(const VMatrix &worldToView) override { api->UserClipTransform(worldToView); }
    void PerspectiveOffCenterX(double fovx, double aspect, double zNear, double zFar, double bottom, double top, double left, double right) override { api->PerspectiveOffCenterX(fovx, aspect, zNear, zFar, bottom, top, left, right); }
    void SetFloatRenderingParameter(int parm_number, float value) override { api->SetFloatRenderingParameter(parm_number, value); }
    void SetIntRenderingParameter(int parm_number, int value) override { api->SetIntRenderingParameter(parm_number, value); }
    void SetVectorRenderingParameter(int parm_number, Vector const &value) override { api->SetVectorRenderingParameter(parm_number, value); }
    void SetStencilEnable(bool onoff) override { api->SetStencilEnable(onoff); }
    void SetStencilFailOperation(StencilOperation_t op) override { api->SetStencilFailOperation(op); }
    void SetStencilZFailOperation(StencilOperation_t op) override { api->SetStencilZFailOperation(op); }
    void SetStencilPassOperation(StencilOperation_t op) override { api->SetStencilPassOperation(op); }
    void SetStencilCompareFunction(StencilComparisonFunction_t cmpfn) override { api->SetStencilCompareFunction(cmpfn); }
    void SetStencilReferenceValue(int ref) override { api->SetStencilReferenceValue(ref); }
    void SetStencilTestMask(uint32 msk) override { api->SetStencilTestMask(msk); }
    void SetStencilWriteMask(uint32 msk) override { api->SetStencilWriteMask(msk); }
    void ClearStencilBufferRectangle(int xmin, int ymin, int xmax, int ymax,int value) override { api->ClearStencilBufferRectangle(xmin, ymin, xmax, ymax, value); }
    void GetMaxToRender(IMesh *pMesh, bool bMaxUntilFlush, int *pMaxVerts, int *pMaxIndices) override { api->GetMaxToRender(pMesh, bMaxUntilFlush, pMaxVerts, pMaxIndices); }
    int GetMaxVerticesToRender(IMaterial *pMaterial) override { return api->GetMaxVerticesToRender(pMaterial); }
    int GetMaxIndicesToRender() override { return api->GetMaxIndicesToRender(); }
    void DisableAllLocalLights() override { api->DisableAllLocalLights(); }
    void SetFlashlightStateEx(const FlashlightState_t &state, const VMatrix &worldToTexture, ITexture *pFlashlightDepthTexture) override { api->SetFlashlightStateEx(state, worldToTexture, pFlashlightDepthTexture); }
    void ClearBuffersObeyStencil(bool bClearColor, bool bClearDepth) override { api->ClearBuffersObeyStencil(bClearColor, bClearDepth); }
    void GetFogDistances(float *fStart, float *fEnd, float *fFogZ) override { api->GetFogDistances(fStart, fEnd, fFogZ); }
    void SetToneMappingScaleLinear(const Vector &scale) override { api->SetToneMappingScaleLinear(scale); }
    Vector GetToneMappingScaleLinear() override { return api->GetToneMappingScaleLinear(); }
    void SetShadowDepthBiasFactors(float fSlopeScaleDepthBias, float fDepthBias) override { api->SetShadowDepthBiasFactors(fSlopeScaleDepthBias, fDepthBias); }
    void SetLightingOrigin(Vector vLightingOrigin) override { api->SetLightingOrigin(vLightingOrigin); }
    void SetScissorRect(const int nLeft, const int nTop, const int nRight, const int nBottom, const bool bEnableScissor) override { api->SetScissorRect(nLeft, nTop, nRight, nBottom, bEnableScissor); }
    void FogMaxDensity(float flMaxDensity) override { api->FogMaxDensity(flMaxDensity); }
    int GetCurrentNumBones() const override { return api->GetCurrentNumBones(); }
    void OverrideAlphaWriteEnable(bool bEnable, bool bAlphaWriteEnable) override { api->OverrideAlphaWriteEnable(bEnable, bAlphaWriteEnable); }
    void OverrideColorWriteEnable(bool bOverrideEnable, bool bColorWriteEnable) override { api->OverrideColorWriteEnable(bOverrideEnable, bColorWriteEnable); }
    void ClearBuffersObeyStencilEx(bool bClearColor, bool bClearAlpha, bool bClearDepth) override { api->ClearBuffersObeyStencilEx(bClearColor, bClearAlpha, bClearDepth); }
};
}
