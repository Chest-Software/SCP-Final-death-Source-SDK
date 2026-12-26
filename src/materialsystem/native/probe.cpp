// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include <array>
#include <filesystem>
#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <fstream>
#include <thread>
#include <vector>
#include <cmath>
#include <io.h>
#include <fcntl.h>
#include "sdk.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialproxy.h"
#include "materialsystem/imaterialproxyfactory.h"
#include "vstdlib/cvar.h"
#include "tier1/convar.h"
#include "vtf/vtf.h"
#include "filesystem.h"
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s (win32=%lu)\n", __LINE__, #expr, GetLastError()); return false; } } while (0)

#include "model_asset_probe.h"

static bool studioRenderData(IMaterialSystem* ms, HWND window)
{
    CHECK(ms->AddView(window) && !ms->AddView(nullptr));
    ms->SetView(window);
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx && ctx->IsRenderData(nullptr) && !ctx->IsRenderData(ms));
    CHECK(!ctx->LockRenderData(0) && !ctx->LockRenderData(-1));
    ms->BeginFrame(.016f);
    // The live StudioRender path unlocks 17 matrices, writes the pose and
    // asks for another palette before the previous draw is consumed.
    constexpr int bytes = 17 * sizeof(matrix3x4_t);
    auto* first = static_cast<unsigned char*>(ctx->LockRenderData(bytes));
    CHECK(first && !(uintptr_t(first) & 15));
    ctx->UnlockRenderData(first);
    CHECK(ctx->IsRenderData(first) && ctx->IsRenderData(first + bytes - 1));
    std::memset(first, 0x5a, bytes);
    auto* second = ctx->LockRenderData(bytes);
    CHECK(second && second != first);
    std::memset(second, 0x25, bytes);
    ctx->UnlockRenderData(second);
    auto* large = ctx->LockRenderData(131073);
    CHECK(large && !(uintptr_t(large) & 15));
    ctx->UnlockRenderData(large);
    CHECK(std::all_of(first,first+bytes,[](unsigned char value){ return value == 0x5a; }));
    ms->EndFrame();
    CHECK(!ctx->IsRenderData(first) && !ctx->IsRenderData(second));
    ms->BeginFrame(.016f);
    auto* held = ctx->LockRenderData(4128);
    CHECK(held);
    ctx->AddRefRenderData();
    ctx->UnlockRenderData(held);
    ms->EndFrame();
    CHECK(ctx->IsRenderData(held));
    ctx->ReleaseRenderData();
    CHECK(!ctx->IsRenderData(held));
    ctx->Release();
    ms->SetView(nullptr);
    ms->RemoveView(window);
    std::puts("StudioRender palettes survive early unlock and retire after submission and last reference");
    return true;
}

static bool frame(IMaterialSystem* ms, HWND window, int width, int height, unsigned char red)
{
    MaterialSystem_Config_t config;
    config.SetFlag(MATSYS_VIDCFG_FLAGS_WINDOWED, true);
    config.SetFlag(MATSYS_VIDCFG_FLAGS_NO_WAIT_FOR_VSYNC, true);
    config.m_VideoMode.m_Width = width;
    config.m_VideoMode.m_Height = height;
    CHECK(ms->SetMode(window, config));
    int x, y, w, h;
    ms->GetBackBufferDimensions(w, h);
    CHECK(w == width && h == height);
    ms->BeginFrame(0.016f);
    CHECK(ms->IsInFrame() && !ms->SetMode(window, config));
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->BeginRender();
    ctx->Viewport(1, 2, w - 3, h - 4);
    ctx->GetViewport(x, y, w, h);
    CHECK(x == 1 && y == 2 && w == width - 3 && h == height - 4);
    ctx->Viewport(0, 0, width, height);
    ctx->ClearColor3ub(red, 79, 181);
    ctx->ClearBuffers(true, true, true);
    unsigned char rgb[3]{};
    ctx->ReadPixels(width / 2, height / 2, 1, 1, rgb, IMAGE_FORMAT_RGB888);
    std::printf("GPU %dx%d RGB %u %u %u\n", width, height, rgb[0], rgb[1], rgb[2]);
    CHECK(rgb[0] == red && rgb[1] == 79 && rgb[2] == 181);
    ctx->EndRender();
    CHECK(ctx->Release() == 0);
    ms->EndFrame();
    CHECK(!ms->IsInFrame());
    ms->SwapBuffers();
    return true;
}

static bool targets(IMaterialSystem* ms)
{
    ms->BeginRenderTargetAllocation();
    auto* rt = ms->CreateNamedRenderTargetTexture("_rt_probe", 96, 64, RT_SIZE_LITERAL,
        IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_SEPARATE);
    auto* full = ms->CreateNamedRenderTargetTexture("_rt_testfull", 1, 1, RT_SIZE_FULL_FRAME_BUFFER,
        IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_SHARED);
    ms->EndRenderTargetAllocation();
    CHECK(rt && rt->IsRenderTarget() && full && full->GetActualWidth() == 320);
    ms->AddTextureAlias("_rt_alias", "_rt_probe");
    CHECK(ms->FindTexture("_rt_alias", "RenderTargets") == rt);
    ms->RemoveTextureAlias("_rt_alias");
    CHECK(!ms->IsTextureLoaded("_rt_alias"));
    ms->BeginFrame(0.016f);
    auto* ctx = ms->GetRenderContext();
    ctx->BeginRender();
    ctx->Viewport(0,0,320,240);
    ctx->PushRenderTargetAndViewport(rt);
    ctx->ClearColor3ub(101,39,223);
    ctx->ClearBuffers(true,true,true);
    unsigned char rgb[3]{};
    ctx->ReadPixels(48,32,1,1,rgb,IMAGE_FORMAT_RGB888);
    CHECK(rgb[0] == 101 && rgb[1] == 39 && rgb[2] == 223);
    ctx->PopRenderTargetAndViewport();
    int x,y,w,h;
    ctx->GetViewport(x,y,w,h);
    CHECK(!ctx->GetRenderTarget() && w == 320 && h == 240);
    ctx->EndRender();
    ctx->Release();
    ms->EndFrame();
    return true;
}

static bool assets(IMaterialSystem* ms)
{
    CHECK(ms->GetNumMaterials() == 0);
    CHECK(ms->FindMaterial("../invalid", "probe", false)->IsErrorMaterial());
    CHECK(ms->FindTexture("probe/missing", "probe", false)->IsError());
    auto* loading = ms->FindMaterial("console/startup_loading", "probe");
    CHECK(!loading->IsErrorMaterial() && !_stricmp(loading->GetShaderName(), "UnlitGeneric"));
    CHECK(loading->IsTranslucent());
    CHECK(ms->FindMaterial("Materials/Console/Startup_Loading.vmt", "probe") == loading);
    auto* wall = ms->FindMaterial("brick/brickwall026f", "probe");
    CHECK(!wall->IsErrorMaterial() && !_stricmp(wall->GetShaderName(), "PBR"));
    CHECK(wall->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_LIGHTMAP) && !wall->IsVertexLit());
    CHECK(wall->FindVar("$flags2",nullptr,false)->GetIntValue() & MATERIAL_VAR2_LIGHTING_LIGHTMAP);
    CHECK(ms->IsTextureLoaded("Brick/brickwall026f.vtf"));
    ITexture* tex = ms->FindTexture("brick\\brickwall026f", "probe");
    CHECK(tex && !tex->IsError() && tex->GetActualWidth() > 0);
    CHECK(tex->GetActualWidth() == wall->GetMappingWidth() && wall->GetTextureMemoryBytes() > 0);
    CHECK(ms->GetNumMaterials() == 2 && ms->GetMaterial(ms->FirstMaterial()) == loading);
    auto second = ms->NextMaterial(ms->FirstMaterial());
    CHECK(ms->GetMaterial(second) == wall && ms->NextMaterial(second) == ms->InvalidMaterial());
    std::printf("VMT %s %dx%d, %s %dx%d, VTF resident and cache OK\n",
        loading->GetShaderName(), loading->GetMappingWidth(), loading->GetMappingHeight(),
        wall->GetShaderName(), wall->GetMappingWidth(), wall->GetMappingHeight());
    bool found = false;
    auto* var = wall->FindVar("$basetexture", &found, false);
    CHECK(found && var && var->GetOwningMaterial() == wall && var->GetTextureValue() == tex);
    unsigned token = ~0u;
    CHECK(wall->FindVarFast("$BaseTexture", &token) == var && token < wall->ShaderParamCount());
    auto* tint = wall->FindVar("$color", &found, false);
    CHECK(found && tint);
    tint->SetVecValue(0.25f,0.5f,1.f);
    CHECK(tint->VectorSize() == 3 && tint->GetVecValueFast()[1] == 0.5f);
    const auto first = ms->FirstMaterial();
    const int id = wall->GetEnumerationID();
    auto* ctx = ms->GetRenderContext();
    ctx->MatrixMode(MATERIAL_MODEL);
    ctx->LoadIdentity();
    ctx->PushMatrix();
    ctx->Translate(1,2,3);
    VMatrix matrix;
    ctx->GetMatrix(MATERIAL_MODEL,&matrix);
    CHECK(matrix[0][3] == 1 && matrix[1][3] == 2 && matrix[2][3] == 3);
    ctx->PopMatrix();
    ctx->GetMatrix(MATERIAL_MODEL,&matrix);
    CHECK(matrix[0][3] == 0);
    loading->AddRef();
    loading->DeleteIfUnreferenced();
    CHECK(ms->GetMaterial(first) == loading);
    ms->BeginLightmapAllocation();
    const int whiteSort = ms->AllocateWhiteLightmap(loading);
    CHECK(whiteSort == 0);
    ms->EndLightmapAllocation();
    int width = 0, height = 0;
    ms->GetLightmapPageSize(whiteSort, &width, &height);
    CHECK(width == 1 && height == 1);
    ms->GetLightmapPageSize(ms->GetNumSortIDs(), &width, &height);
    CHECK(width == 0 && height == 0);
    ctx->Bind(loading);
    loading->Release();
    loading->DeleteIfUnreferenced();
    ms->UncacheUnusedMaterials();
    CHECK(ctx->GetCurrentMaterial() == loading && ms->GetMaterial(first) == loading);
    ctx->Bind(nullptr);
    CHECK(ms->GetMaterial(first) == loading);
    ms->ResetMaterialLightmapPageInfo();
    CHECK(ms->GetMaterial(first) == loading && ms->GetNumSortIDs() == 1);
    // A real level allocation boundary, not a hint reset, releases sort pins.
    ms->BeginLightmapAllocation(); ms->EndLightmapAllocation();
    CHECK(!ms->GetMaterial(first) && ms->FirstMaterial() == second && ms->GetMaterial(second) == wall);
    CHECK(ms->GetNumMaterials() == 1 && wall->GetEnumerationID() == id);
    CHECK(!ms->IsMaterialLoaded("console/startup_loading"));
    CHECK(!ms->FindMaterial("console/startup_loading","probe")->IsErrorMaterial());
    CHECK(ms->NextMaterial(second) != first);
    ctx->Release();
    return true;
}

// Both triangles sets must render after one Bind, including the second
// independent indexed range in the same mesh (the old native backend dropped it).
static bool repeatedDrawRanges(IMaterialSystem* ms)
{
    constexpr int width = 320, height = 240;
    constexpr unsigned char background[] = {17, 91, 233};
    constexpr float positions[8][3] = {
        {-.9f,-.5f,.5f}, {-.2f,-.5f,.5f}, {-.2f,.5f,.5f}, {-.9f,.5f,.5f},
        { .2f,-.5f,.5f}, { .9f,-.5f,.5f}, { .9f,.5f,.5f}, { .2f,.5f,.5f},
    };
    constexpr float uv[2] = {.42f, .52f};
    constexpr unsigned short indices[12] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    auto* material = ms->FindMaterial("brick/brickwall026f", "DX11 range probe");
    CHECK(material && !material->IsErrorMaterial());
    ms->BeginFrame(.016f);
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->BeginRender();
    ctx->Viewport(0, 0, width, height);
    for (auto mode : {MATERIAL_MODEL, MATERIAL_VIEW, MATERIAL_PROJECTION})
    {
        ctx->MatrixMode(mode);
        ctx->LoadIdentity();
    }
    ctx->ClearColor3ub(background[0], background[1], background[2]);
    ctx->ClearBuffers(true, true, true);
    auto* mesh = ctx->CreateStaticMesh(material->GetVertexFormat(), "DX11 range probe", material);
    CHECK(mesh);
    mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
    auto* indexStream=static_cast<IIndexBuffer*>(mesh);
    IndexDesc_t held{};
    CHECK(indexStream->Lock(12,false,held));
    MeshDesc_t rejected{};
    mesh->LockMesh(8,12,rejected);
    CHECK(!rejected.m_pPosition && !rejected.m_pIndices);
    VertexDesc_t available{};
    auto* vertexStream=static_cast<IVertexBuffer*>(mesh);
    CHECK(vertexStream->Lock(8,false,available));
    vertexStream->Unlock(0,available);
    indexStream->Unlock(0,held);
    MeshDesc_t desc{};
    mesh->LockMesh(8, 12, desc);
    CHECK(desc.m_pPosition && desc.m_pTexCoord[0] && desc.m_pIndices);
    CHECK(desc.m_VertexSize_Position >= sizeof(positions[0]) && desc.m_VertexSize_TexCoord[0] >= sizeof(uv));
    for (int i = 0; i < 8; ++i)
    {
        std::memcpy(reinterpret_cast<char*>(desc.m_pPosition) + i*desc.m_VertexSize_Position,
                    positions[i], sizeof(positions[0]));
        std::memcpy(reinterpret_cast<char*>(desc.m_pTexCoord[0]) + i*desc.m_VertexSize_TexCoord[0],
                    uv, sizeof(uv));
    }
    std::memcpy(desc.m_pIndices, indices, sizeof(indices));
    mesh->UnlockMesh(8, 12, desc);
    // An override caps only its own stream, not the writable sibling.
    int fixedV=0, fixedI=0, freeV=0, freeI=0;
    ctx->GetMaxToRender(mesh,false,&fixedV,&fixedI);
    CHECK(fixedV==8 && fixedI==12);
    auto* withV=ctx->GetDynamicMesh(false,mesh,nullptr,material);
    CHECK(withV);
    ctx->GetMaxToRender(withV,true,&fixedV,&freeI);
    CHECK(fixedV==8 && freeI==ctx->GetMaxIndicesToRender());
    auto* withI=ctx->GetDynamicMesh(false,nullptr,mesh,material);
    CHECK(withI);
    ctx->GetMaxToRender(withI,false,&freeV,&fixedI);
    CHECK(freeV==ctx->GetMaxVerticesToRender(material) && fixedI==12);
    ctx->Bind(material);
    mesh->Draw(0, 6);
    mesh->Draw(6, 6);  // no intervening Bind or BeginPass
    ctx->DestroyStaticMesh(mesh);
    ctx->Bind(nullptr);
    ctx->EndRender();
    ms->EndFrame();
    unsigned char left[3]{}, right[3]{}, gap[3]{};
    ctx->ReadPixels(72, 120, 1, 1, left, IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(248, 120, 1, 1, right, IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(160, 120, 1, 1, gap, IMAGE_FORMAT_RGB888);
    ctx->Release();
    ms->SwapBuffers();
    CHECK(!std::memcmp(gap, background, sizeof gap));
    CHECK(std::memcmp(left, background, sizeof left) && std::memcmp(right, background, sizeof right));
    std::puts("DX11 atomic mesh lock rejected a busy stream and recovered both indexed ranges");
    return true;
}
static bool screenRectangle(IMaterialSystem* ms)
{
    auto* material = ms->FindMaterial("brick/brickwall026f", "DX11 screen probe");
    auto* previous = ms->FindMaterial("console/startup_loading", "DX11 screen probe");
    CHECK(material && previous && !material->IsErrorMaterial() && !previous->IsErrorMaterial());
    ms->BeginFrame(.016f);
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->BeginRender();
    ctx->Viewport(0, 0, 320, 240);
    ctx->ClearColor3ub(17, 91, 233);
    ctx->ClearBuffers(true, true, true);
    ctx->Bind(previous);
    ctx->MatrixMode(MATERIAL_MODEL);
    ctx->LoadIdentity();
    ctx->Translate(1, 2, 3);
    const int sw = material->GetMappingWidth(), sh = material->GetMappingHeight();
    ctx->DrawScreenSpaceRectangle(material, 48, 36, 110, 82,
                                  0.f, 0.f, float(sw-1), float(sh-1), sw, sh);
    CHECK(ctx->GetCurrentMaterial() == previous);
    VMatrix restored;
    ctx->GetMatrix(MATERIAL_MODEL, &restored);
    CHECK(restored[0][3] == 1 && restored[1][3] == 2 && restored[2][3] == 3);
    ctx->LoadIdentity();
    ctx->Bind(nullptr);
    ctx->EndRender();
    ms->EndFrame();
    unsigned char inside[3]{}, outside[3]{};
    const unsigned char background[] = {17, 91, 233};
    ctx->ReadPixels(103, 77, 1, 1, inside, IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(220, 160, 1, 1, outside, IMAGE_FORMAT_RGB888);
    ctx->Release();
    ms->SwapBuffers();
    CHECK(std::memcmp(inside, background, sizeof inside) && !std::memcmp(outside, background, sizeof outside));
    std::puts("DX11 rendered the screen rectangle and restored the caller state");

    // The SCP loading emblem is an alpha mask. Both the untouched background
    // and the white strokes must survive the native unlit material path.
    auto* logo = ms->FindMaterial("gamepadui/scp_loading_overlay", "DX11 screen probe", false);
    if (logo && !logo->IsErrorMaterial())
    {
        ms->BeginFrame(.016f);
        ctx = ms->GetRenderContext();
        CHECK(ctx);
        ctx->BeginRender();
        ctx->Viewport(0,0,320,240);
        ctx->ClearColor3ub(28,28,28);
        ctx->ClearBuffers(true,true,true);
        const int w=logo->GetMappingWidth(), h=logo->GetMappingHeight();
        constexpr int size=160;
        ctx->DrawScreenSpaceRectangle(logo,0,0,size,size,0,0,float(w-1),float(h-1),w,h);
        ctx->EndRender();
        ms->EndFrame();
        std::vector<unsigned char> image(size*size*3);
        ctx->ReadPixels(0,0,size,size,image.data(),IMAGE_FORMAT_RGB888);
        ctx->Release();
        ms->SwapBuffers();
        int white=0, clear=0;
        for (size_t j=0;j<image.size();j+=3)
        {
            if (std::min({image[j],image[j+1],image[j+2]})>=245) ++white;
            if (std::abs(int(image[j])-28)<=1) ++clear;
        }
        std::printf("DX11 loading emblem: %d white and %d background pixels\n",white,clear);
        logo->DeleteIfUnreferenced();
        CHECK(white>size*size/20 && clear>size*size/2);
    }
    return true;
}

static bool proxyChain(IMaterialSystem* ms)
{
    struct Instance final : IMaterialProxy {
        int* calls;
        IMaterial* mat = nullptr;
        int op = 0;
        Instance(int* count) : calls(count) {}
        bool Init(IMaterial* m, KeyValues* kv) override {
            mat = m; op = kv->GetInt("operation");
            return op == 1 || op == 2;
        }
        void OnBind(void* arg) override {
            ++*calls;
            if (!arg) return;
            auto* channel = mat->FindVar("$color", nullptr, false);
            const int selector = *static_cast<int*>(arg);
            if (op == 1) channel->SetVecValue(selector ? 0.f : 1.f, selector ? 1.f : 0.f, 0.f);
            else channel->SetVecComponentValue(.25f, 2);
        }
        void Release() override { delete this; }
        IMaterial* GetMaterial() override { return mat; }
    };
    struct Factory final : IMaterialProxyFactory {
        int created = 0, destroyed = 0, calls = 0;
        IMaterialProxy* CreateProxy(const char* type) override {
            if (std::strcmp(type, "Probe")) return nullptr;
            ++created; return new Instance(&calls);
        }
        void DeleteProxy(IMaterialProxy* item) override { ++destroyed; item->Release(); }
    } first, second;
    const auto keys = []() {
        auto* kv = new KeyValues("UnlitGeneric");
        auto* proxies = kv->FindKey("Proxies", true);
        for (auto op : {1, 0, 3, 2}) {
            auto* node = new KeyValues(op == 0 ? "Missing" : "Probe");
            node->SetInt("operation", op); proxies->AddSubKey(node);
        }
        return kv;
    };
    auto* m = ms->CreateMaterial("__dx11_proxy_chain", keys());
    CHECK(m && !m->IsErrorMaterial() && m->HasProxy());
    int red = 0, green = 1;
    m->CallBindProxy(&red); // cache must not become permanently empty before client init
    ms->SetMaterialProxyFactory(&first);
    struct Reset { IMaterialSystem* ms; ~Reset(){ ms->SetMaterialProxyFactory(nullptr); } } reset{ms};
    ms->BeginFrame(.016f);
    auto* ctx = ms->GetRenderContext();
    ctx->BeginRender(); ctx->Viewport(0,0,320,240);
    ctx->ClearColor3ub(0,0,0); ctx->ClearBuffers(true,true,true);
    ctx->Bind(m, &red);
    for (int i = 0; i != 2; ++i)
        ctx->DrawScreenSpaceRectangle(m, 30+i*90, 30, 50, 50, 0,0,0,0,1,1, i==0 ? &red : &green);
    ctx->Bind(nullptr); ctx->EndRender(); ms->EndFrame();
    unsigned char a[3]{}, b[3]{};
    ctx->ReadPixels(55,55,1,1,a,IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(145,55,1,1,b,IMAGE_FORMAT_RGB888);
    ctx->Release(); ms->SwapBuffers();
    CHECK(a[0] > 245 && b[1] > 245 && a[1] < 5 && b[0] < 5 && a[2] > 25 && b[2] == a[2]);
    CHECK(first.created == 3 && first.destroyed == 1 && first.calls == 6);
    ms->SetMaterialProxyFactory(&second);
    CHECK(first.destroyed == first.created);
    m->CallBindProxy(&red);
    CHECK(second.created == 3 && second.destroyed == 1 && second.calls == 2);
    auto* replacement = keys(); m->SetShaderAndParams(replacement); replacement->deleteThis();
    CHECK(second.destroyed == second.created);
    m->CallBindProxy(&green);
    CHECK(second.created == 6 && second.calls == 4);
    // The client proxy factory goes away between UncacheAllMaterials
    // and ModShutdown. Even a bound (pinned) material must let it go.
    ctx = ms->GetRenderContext();
    ctx->Bind(m, &red);
    ms->UncacheAllMaterials();
    CHECK(second.destroyed == second.created);
    ctx->Bind(m, &green);
    CHECK(second.created == 9 && second.calls == 8);
    ctx->Bind(nullptr);
    ctx->Release();
    m->DecrementReferenceCount(); m->DeleteIfUnreferenced();
    CHECK(second.destroyed == second.created);
    std::printf("DX11 proxy chain: RGB %u,%u,%u / %u,%u,%u; ordered callbacks and factory lifetimes passed\n",
                a[0],a[1],a[2],b[0],b[1],b[2]);
    return true;
}

static bool rotatingLightmaps(IMaterialSystem* ms)
{
    auto* kv=new KeyValues("PBR");
    kv->SetString("$bumpmap","__native_white");
    auto* m=ms->CreateMaterial("__dx11_rotating_lightmap",kv);
    CHECK(m && !m->IsErrorMaterial());
    int area[2]{2,2}, offset[2]{}, forceFull[2]{512,512};
    ms->BeginLightmapAllocation();
    CHECK(ms->AllocateDynamicLightmap(area,offset,10)==-1);
    CHECK(ms->AllocateLightmap(2,2,offset,m)==0);
    ms->EndLightmapAllocation();
    MaterialSystem_SortInfo_t sort{}; ms->GetSortInfo(&sort);
    CHECK(sort.material==m && sort.lightmapPageID>=0);
    const int first=ms->AllocateDynamicLightmap(area,offset,10);
    CHECK(first>=0 && first!=sort.lightmapPageID && !offset[0] && !offset[1]);
    int spare[2]{};
    CHECK(ms->AllocateDynamicLightmap(forceFull,spare,10)==-1);
    CHECK(ms->AllocateDynamicLightmap(area,spare,10)==first && spare[0]==2 && !spare[1]);
    const int second=ms->AllocateDynamicLightmap(area,offset,80);
    CHECK(second>=0 && second!=first && second!=sort.lightmapPageID && !offset[0] && !offset[1]);
    const int ids[]={sort.lightmapPageID, first, second};
    ms->BeginUpdateLightmaps();
    for (int i=0;i<3;++i) {
        float color[16]{};
        for (int p=0;p<4;++p) { color[p*4+i]=1; color[p*4+3]=1; }
        // Reproduce engine uploads on a PBR face without a directional bake.
        // White bump planes must not replace the actual lightmap. Reuse an
        // area that had directional coverage to catch stale coverage too.
        float white[16], black[16]{};
        std::fill_n(white,16,1.f);
        if (i==0) ms->UpdateLightmap(ids[i],area,offset,color,white,black,black);
        if (i==0) ms->UpdateLightmap(ids[i],area,offset,color,white,white,white);
        else if (i==1) ms->UpdateLightmap(ids[i],area,offset,color,white,black,black);
        else ms->UpdateLightmap(ids[i],area,offset,color,nullptr,nullptr,nullptr);
    }
    ms->EndUpdateLightmaps(); ms->ResetMaterialLightmapPageInfo();
    CHECK(ms->GetNumSortIDs()==1);
    ms->BeginFrame(.016f);
    auto* ctx=ms->GetRenderContext(); ctx->BeginRender(); ctx->Viewport(0,0,320,240);
    for (auto mode : {MATERIAL_MODEL,MATERIAL_VIEW,MATERIAL_PROJECTION}) {
        ctx->MatrixMode(mode); ctx->LoadIdentity();
    }
    ctx->ClearColor3ub(0,0,0); ctx->ClearBuffers(true,true,true); ctx->Bind(m);
    for (int i=0;i<3;++i) {
        ctx->BindLightmapPage(ids[i]);
        auto* mesh=ctx->CreateStaticMesh(m->GetVertexFormat(),"Lightmap probe",m);
        CHECK(mesh); mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
        MeshDesc_t d{}; mesh->LockMesh(4,6,d);
        CHECK(d.m_pPosition && d.m_pTexCoord[0] && d.m_pTexCoord[1] && d.m_pIndices);
        const float x=-.9f+.65f*i;
        const float pos[][3]={{x,-.4f,.4f},{x+.48f,-.4f,.4f},{x+.48f,.4f,.4f},{x,.4f,.4f}};
        const float uv[2]={1.f/512,1.f/512};
        const unsigned short ix[]={0,1,2,0,2,3};
        for (int k=0;k<4;++k) {
            std::memcpy(reinterpret_cast<char*>(d.m_pPosition)+k*d.m_VertexSize_Position,pos[k],sizeof pos[k]);
            for (int j=0;j<2;++j) std::memcpy(reinterpret_cast<char*>(d.m_pTexCoord[j])+k*d.m_VertexSize_TexCoord[j],uv,sizeof uv);
        }
        std::memcpy(d.m_pIndices,ix,sizeof ix); mesh->UnlockMesh(4,6,d); mesh->Draw(0,6); ctx->DestroyStaticMesh(mesh);
    }
    ctx->Bind(nullptr); ctx->EndRender(); ms->EndFrame();
    for (int i=0;i<3;++i) {
        unsigned char rgb[3]{}; ctx->ReadPixels(54+104*i,120,1,1,rgb,IMAGE_FORMAT_RGB888);
        CHECK(rgb[i]>250 && rgb[(i+1)%3]<5 && rgb[(i+2)%3]<5);
    }
    ctx->Release(); ms->SwapBuffers();
    const int third=ms->AllocateDynamicLightmap(forceFull,offset,81);
    CHECK(third>=0 && third!=first && third!=second && ms->AllocateDynamicLightmap(area,offset,81)==-1);
    CHECK(ms->AllocateDynamicLightmap(area,offset,82)==first && !offset[0] && !offset[1]);
    ms->BeginLightmapAllocation(); ms->EndLightmapAllocation();
    m->DecrementReferenceCount(); m->DeleteIfUnreferenced();
    std::puts("DX11 rendered independent static/red, previous-frame/green and current-frame/blue lightmaps after hint reset");
    return true;
}

static bool videoControls(IMaterialSystem* ms, ICvar* vars)
{
    CHECK(vars);
    const char* names[] = {"mat_picmip","mat_forceaniso","mat_trilinear","mat_antialias","mat_aaquality",
                            "mat_vsync","mat_reducefillrate","mat_motion_blur_enabled","mat_queue_mode"};
    for (auto name : names) CHECK(vars->FindVar(name));
    const auto saved = ms->GetCurrentConfigForVideoCard();
    auto* hw=ms->GetHardwareConfig(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION,nullptr);
    auto* aa=vars->FindVar("mat_antialias");
    CHECK(hw && aa && ms->SupportsMSAAMode(1) && !ms->SupportsMSAAMode(3));
    for (int requested : {2,4,8,3,1})
    {
        int expected=1;
        for (int n : {2,4,8}) if (n<=requested && ms->SupportsMSAAMode(n)) expected=n;
        aa->SetValue(requested);
        CHECK(!ms->UpdateConfig(false));
        CHECK(ms->GetCurrentConfigForVideoCard().m_nAASamples==expected && aa->GetInt()==expected);
        ms->BeginFrame(.016f);
        CHECK(hw->IsAAEnabled()==(expected>1));
        ms->EndFrame();
        ms->SwapBuffers();
    }
    std::puts("DX11 native scene MSAA console, supported sample counts, fallback and disable verified");
    vars->FindVar("mat_forceaniso")->SetValue(4);
    vars->FindVar("mat_picmip")->SetValue(2);
    vars->FindVar("mat_queue_mode")->SetValue(2);
    vars->FindVar("mat_vsync")->SetValue(!saved.WaitForVSync());
    CHECK(vars->FindVar("mat_queue_mode")->GetInt()==0);
    CHECK(!ms->UpdateConfig(false));
    const auto applied = ms->GetCurrentConfigForVideoCard();
    CHECK(applied.m_nForceAnisotropicLevel==4 && applied.skipMipLevels==2 && applied.WaitForVSync()!=saved.WaitForVSync());
    CHECK(!ms->OverrideConfig(saved,false));
    CHECK(vars->FindVar("mat_picmip")->GetInt()==std::clamp(saved.skipMipLevels,0,4));
    CHECK(vars->FindVar("mat_vsync")->GetInt()==int(saved.WaitForVSync()));
    std::puts("DX11 public console: nine video controls, settings applied both directions, immediate mode retained");
    return true;
}

static bool menuCompositing(IMaterialSystem* ms)
{
    struct Pattern final : ITextureRegenerator
    {
        void Release() override {}
        void RegenerateTextureBits(ITexture*, IVTFTexture* vtf, Rect_t* part) override
        {
            if (part)
            {
                // A glyph generator can rebuild fresh scratch data. Only the
                // requested atlas rectangle is valid for this upload.
                std::memset(vtf->ImageData(),0,vtf->ComputeTotalSize());
                for (int y=part->y;y<part->y+part->height;++y)
                    for (int x=part->x;x<part->x+part->width;++x)
                        std::memset(vtf->ImageData(0,0,0,x,y),255,4);
                return;
            }
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                {
                    auto* rgba = vtf->ImageData(0,0,0,x,y);
                    rgba[0] = rgba[1] = rgba[2] = 255;
                    rgba[3] = y < 4 ? 0 : 128;
                }
        }
    } pattern;
    auto* tex = ms->CreateProceduralTexture("dx11_probe_ui", "DX11 probe", 8, 8,
        IMAGE_FORMAT_RGBA8888, TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_POINTSAMPLE);
    CHECK(tex && !tex->IsError());
    tex->SetTextureRegenerator(&pattern);
    tex->Download(nullptr, 0);
    Rect_t firstGlyph{1,1,2,2}, secondGlyph{6,4,1,2}, outsideGlyph{11,0,1,1};
    CHECK(tex->BDownload(&firstGlyph,0) && tex->BDownload(&secondGlyph,0));
    CHECK(!tex->BDownload(&outsideGlyph,0));
    tex->SetTextureRegenerator(nullptr);

    auto* material = ms->FindMaterial("console/startup_loading", "DX11 UI probe");
    CHECK(material && !material->IsErrorMaterial());
    bool found = false;
    auto* base = material->FindVar("$basetexture", &found);
    CHECK(found && base && base->IsTexture());
    constexpr MaterialVarFlags_t flags[] = {MATERIAL_VAR_VERTEXCOLOR, MATERIAL_VAR_VERTEXALPHA,
        MATERIAL_VAR_IGNOREZ, MATERIAL_VAR_TRANSLUCENT, MATERIAL_VAR_ADDITIVE, MATERIAL_VAR_ALPHATEST};
    struct Restore
    {
        IMaterial* material;
        IMaterialVar* base;
        ITexture* texture;
        const MaterialVarFlags_t* flags;
        bool values[6];
        ~Restore()
        {
            base->SetTextureValue(texture);
            for (int i=0; i<6; ++i) material->SetMaterialVarFlag(flags[i], values[i]);
        }
    } restore{material,base,base->GetTextureValue(),flags,{}};
    for (int i = 0; i < 6; ++i)
    {
        restore.values[i] = material->GetMaterialVarFlag(flags[i]);
        material->SetMaterialVarFlag(flags[i], i < 4);
    }
    base->SetTextureValue(tex);
    CHECK(VertexFlags(material->GetVertexFormat()) & VERTEX_COLOR);
    ms->BeginFrame(.016f);
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->BeginRender();
    ctx->Viewport(0,0,320,240);
    const unsigned char background[] = {20,40,120};
    ctx->ClearColor3ub(background[0],background[1],background[2]);
    ctx->ClearBuffers(true,true,true);
    for (auto mode : {MATERIAL_MODEL,MATERIAL_VIEW,MATERIAL_PROJECTION})
    {
        ctx->MatrixMode(mode);
        ctx->LoadIdentity();
    }
    ctx->Bind(material);
    auto* mesh = ctx->GetDynamicMesh(false);
    CHECK(mesh);
    // The game queries these before LockMesh (detail sprites use 4/6 per quad).
    int batchVertices=0, batchIndices=0, immediateVertices=0, immediateIndices=0;
    ctx->GetMaxToRender(mesh,false,&batchVertices,&batchIndices);
    ctx->GetMaxToRender(mesh,true,&immediateVertices,&immediateIndices);
    std::printf("DX11 fresh dynamic batch: full=%d/%d immediate=%d/%d\n",batchVertices,batchIndices,immediateVertices,immediateIndices);
    CHECK(batchVertices==ctx->GetMaxVerticesToRender(material) && batchIndices==ctx->GetMaxIndicesToRender());
    CHECK(batchVertices>=4 && batchVertices<=65535 && batchIndices>=6);
    CHECK(immediateVertices>=4 && immediateVertices<=batchVertices && immediateIndices>=6 && immediateIndices<=batchIndices);
    MeshDesc_t capacity{};
    mesh->LockMesh(batchVertices,batchIndices,capacity);
    CHECK(capacity.m_pPosition && capacity.m_pIndices);
    mesh->UnlockMesh(0,0,capacity);
    mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
    MeshDesc_t desc{};
    mesh->LockMesh(4,6,desc);
    const float positions[4][3] = {{-.8f,.8f,.5f},{.8f,.8f,.5f},{.8f,-.8f,.5f},{-.8f,-.8f,.5f}};
    const float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    const unsigned short indices[] = {0,1,2,0,2,3};
    const unsigned char bgra[] = {16,64,220,128};
    CHECK(desc.m_pPosition && desc.m_pTexCoord[0] && desc.m_pColor && desc.m_pIndices &&
        desc.m_VertexSize_Position >= sizeof(positions[0]) &&
        desc.m_VertexSize_TexCoord[0] >= sizeof(uv[0]) && desc.m_VertexSize_Color >= sizeof(bgra));
    for (int i=0; i<4; ++i)
    {
        std::memcpy(reinterpret_cast<char*>(desc.m_pPosition)+i*desc.m_VertexSize_Position,positions[i],sizeof(positions[i]));
        std::memcpy(reinterpret_cast<char*>(desc.m_pTexCoord[0])+i*desc.m_VertexSize_TexCoord[0],uv[i],sizeof(uv[i]));
        std::memcpy(desc.m_pColor+i*desc.m_VertexSize_Color,bgra,sizeof(bgra));
    }
    std::memcpy(desc.m_pIndices,indices,sizeof(indices));
    mesh->UnlockMesh(4,6,desc);
    mesh->Draw(0,6);
    ctx->Bind(nullptr);
    ctx->EndRender();
    ms->EndFrame();
    unsigned char top[3]{}, bottom[3]{}, outside[3]{}, glyph[3]{};
    ctx->ReadPixels(80,60,1,1,glyph,IMAGE_FORMAT_RGB888);
    unsigned char thumbnail[5*8]; std::fill_n(thumbnail,sizeof(thumbnail),0xd7);
    Rect_t crop{80,60,1,1}, target{1,1,2,2};
    // x/y offset, destination stride, channel conversion and upscaling.
    unsigned char padded[4*16]; std::fill_n(padded,sizeof(padded),0xd7);
    ctx->ReadPixelsAndStretch(&crop,&target,padded,IMAGE_FORMAT_BGR888,16);
    CHECK(padded[0]==0xd7 && padded[18]==0xd7 && padded[25]==0xd7 && padded[48]==0xd7);
    for (int y=1;y<=2;++y) for (int x=1;x<=2;++x)
        CHECK(padded[y*16+x*3]==glyph[2] && padded[y*16+x*3+1]==glyph[1] && padded[y*16+x*3+2]==glyph[0]);
    Rect_t whole{0,0,320,240}, tiny{0,0,1,1};
    ctx->ReadPixelsAndStretch(&whole,&tiny,thumbnail,IMAGE_FORMAT_RGB888,0);
    unsigned char center[3]{}; ctx->ReadPixels(160,120,1,1,center,IMAGE_FORMAT_RGB888);
    CHECK(!std::memcmp(center,thumbnail,3) && thumbnail[3]==0xd7);
    std::puts("DX11 screenshot readback: crop, resize, channel order, offset and pitch verified");
    ctx->ReadPixels(160,60,1,1,top,IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(160,180,1,1,bottom,IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(10,120,1,1,outside,IMAGE_FORMAT_RGB888);
    ctx->Release();
    ms->SwapBuffers();
    std::printf("UI sampled top RGB %u %u %u; bottom RGB %u %u %u\n",
        top[0],top[1],top[2],bottom[0],bottom[1],bottom[2]);
    CHECK(!std::memcmp(top,background,3) && !std::memcmp(outside,background,3));
    CHECK(std::abs(int(bottom[0])-70) <= 2 && std::abs(int(bottom[1])-46) <= 2 &&
          std::abs(int(bottom[2])-94) <= 2);
    CHECK(std::abs(int(glyph[0])-120)<=2 && std::abs(int(glyph[1])-52)<=2 && std::abs(int(glyph[2])-68)<=2);
    std::printf("DX11 UI atlas retained earlier glyph and untouched alpha after two partial writes: %u,%u,%u\n",glyph[0],glyph[1],glyph[2]);
    std::puts("DX11 UI preserved orientation and composited texture alpha with vertex color/alpha");
    return true;
}

static bool modelPasses(IMaterialSystem* ms, bool pbr=false)
{
    auto* keys = new KeyValues(pbr ? "PBR" : "VertexLitGeneric");
    if (pbr) keys->SetInt("$model",1);
    auto* material = ms->CreateMaterial("__dx11_lit_model_probe", keys);
    CHECK(material && !material->IsErrorMaterial() && material->IsVertexLit());
    CHECK(VertexFlags(material->GetVertexFormat()) & VERTEX_NORMAL);
    CHECK(!material->NeedsSoftwareSkinning() && !material->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_LIGHTMAP));
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    const auto render = [&](bool skin, bool packed, float normal, int lightByte,
        const LightDesc_t* lights=nullptr, int lightCount=0, const int* expectedRGB=nullptr, int baked=0)
    {
        ms->BeginFrame(.016f);
        ctx->BeginRender();
        ctx->Viewport(0,0,320,240);
        constexpr unsigned char background[] = {15,30,50};
        ctx->ClearColor3ub(background[0],background[1],background[2]);
        ctx->ClearBuffers(true,true,true);
        for (auto mode : {MATERIAL_MODEL,MATERIAL_VIEW,MATERIAL_PROJECTION})
        {
            ctx->MatrixMode(mode);
            ctx->LoadIdentity();
        }
        Vector4D ambient[6];
        const float baseAmbient = expectedRGB ? 0.f : .25f;
        for (auto& side : ambient) side.Init(baseAmbient,baseAmbient,baseAmbient,1.f);
        if (!expectedRGB)
        {
            ambient[4].Init(.8f,.8f,.8f,1.f);
            ambient[5].Init(.2f,.2f,.2f,1.f);
        }
        ctx->SetAmbientLightCube(ambient);
        ctx->SetAmbientLight(0.f,0.f,0.f); // StudioRender resets legacy ambient after setting its cube.
        ctx->DisableAllLocalLights();
        for (int i=0;i<lightCount;++i) ctx->SetLight(i,lights[i]);
        ctx->Bind(material);
        VertexFormat_t fmt = material->GetVertexFormat();
        if (skin)
        {
            fmt |= VERTEX_BONE_INDEX | VERTEX_BONEWEIGHT(2);
            matrix3x4_t bone;
            bone.Init(Vector(1,0,0),Vector(0,1,0),Vector(0,0,1),Vector(.85f,0,0));
            ctx->LoadBoneMatrix(5,bone);
        }
        if (packed) fmt |= VERTEX_FORMAT_COMPRESSED;
        ctx->SetNumBoneWeights(skin ? 3 : 0);
        auto* mesh = packed ? ctx->CreateStaticMesh(fmt,"DX11 model probe",material)
                            : ctx->GetDynamicMeshEx(fmt,false,nullptr,nullptr,material);
        CHECK(mesh);
        IMesh* colors=nullptr;
        if (baked == 4)
        {
            // Map-loaded VHV data uses a standalone COLOR1 mesh. The
            // direct copy bypasses CMeshBuilder::AdvanceVertex.
            colors=ctx->CreateStaticMesh(VERTEX_SPECULAR,"DX11 VHV colors",material);
            CHECK(colors);
            MeshDesc_t data{};
            colors->LockMesh(4,-1,data);
            CHECK(data.m_pSpecular && data.m_VertexSize_Specular == 4);
            const unsigned char actual[4]={0,96,64,255};
            for (int i=0;i<4;++i)
                std::memcpy(data.m_pSpecular+i*data.m_VertexSize_Specular,actual,4);
            colors->UnlockMesh(0,-1,data);
            mesh->SetColorMesh(colors,0);
        }
        else if (baked == 3)
        {
            // Static props reserve with an empty unlock. A subsequent
            // ModifyBegin uploads baked COLOR data directly to that mesh.
            colors=ctx->CreateStaticMesh(VERTEX_COLOR,"DX11 static prop colors",material);
            CHECK(colors);
            MeshDesc_t data{};
            colors->LockMesh(8,-1,data);
            CHECK(data.m_pColor && data.m_VertexSize_Color == 4);
            colors->UnlockMesh(0,-1,data);
            CHECK(colors->VertexCount() == 0);
            colors->ModifyBegin(1,4,0,0,data);
            CHECK(data.m_pColor && data.m_VertexSize_Color == 4);
            const unsigned char actual[4]={0,96,64,255};
            for (int i=0;i<4;++i)
                std::memcpy(data.m_pColor+i*data.m_VertexSize_Color,actual,4);
            colors->ModifyEnd(data);
            CHECK(colors->VertexCount() == 5);
            colors->ModifyBeginEx(true,1,1,0,0,data);
            CHECK(data.m_pColor && std::memcmp(data.m_pColor,actual,4) == 0);
            colors->ModifyEnd(data);
            CHECK(colors->VertexCount() == 5);
            mesh->SetColorMesh(colors,4);
        }
        else if (baked)
        {
            // Include unrelated position data and skip the first color entry:
            // the consumer must use both the field and the caller's byte offset.
            colors=ctx->CreateStaticMesh(VERTEX_POSITION | VERTEX_COLOR,"DX11 baked color stream",material);
            CHECK(colors);
            MeshDesc_t data{};
            colors->LockMesh(5,-1,data);
            CHECK(data.m_pColor && data.m_pPosition && data.m_VertexSize_Color >= 4 && data.m_VertexSize_Position >= 12);
            const unsigned char skip[4]={255,0,255,255}, actual[4]={0,96,64,255};
            for (int i=0;i<5;++i)
            {
                std::memset(reinterpret_cast<char*>(data.m_pPosition)+i*data.m_VertexSize_Position,0,12);
                std::memcpy(data.m_pColor+i*data.m_VertexSize_Color,i ? actual : skip,4);
            }
            colors->UnlockMesh(5,-1,data);
            mesh->SetColorMesh(colors,data.m_VertexSize_Color);
            if (baked == 2) mesh->SetColorMesh(nullptr,0);
        }
        mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
        MeshDesc_t data{};
        mesh->LockMesh(4,6,data);
        CHECK(data.m_pPosition && data.m_pNormal && data.m_pTexCoord[0] && data.m_pIndices &&
            data.m_VertexSize_Position >= 12 && data.m_VertexSize_Normal >= (packed ? 4 : 12) &&
            data.m_VertexSize_TexCoord[0] >= 8);
        const float coords[4][3] = {{-.7f,.4f,.5f},{-.3f,.4f,.5f},{-.3f,-.4f,.5f},{-.7f,-.4f,.5f}};
        const float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
        const float n[3] = {0,0,normal};
        const unsigned int packedNormal = normal > 0 ? 0x0000c0c0 : 0x0000c03f;
        const float weights[] = {1,0};
        const short packedWeights[] = {32767,-1};
        const unsigned char idx[] = {5,0,0,0};
        if (skin)
            CHECK(data.m_pBoneWeight && data.m_pBoneMatrixIndex &&
                  data.m_VertexSize_BoneWeight >= (packed ? 4 : 8) && data.m_VertexSize_BoneMatrixIndex >= 4);
        for (int i=0; i<4; ++i)
        {
            const auto write = [i](void* target, int stride, const void* src, size_t bytes)
                { std::memcpy(static_cast<char*>(target) + i*stride, src, bytes); };
            write(data.m_pPosition,data.m_VertexSize_Position,coords[i],sizeof(coords[i]));
            write(data.m_pTexCoord[0],data.m_VertexSize_TexCoord[0],uv[i],sizeof(uv[i]));
            if (packed) write(data.m_pNormal,data.m_VertexSize_Normal,&packedNormal,sizeof(packedNormal));
            else write(data.m_pNormal,data.m_VertexSize_Normal,n,sizeof(n));
            if (skin)
            {
                if (packed) write(data.m_pBoneWeight,data.m_VertexSize_BoneWeight,packedWeights,sizeof(packedWeights));
                else write(data.m_pBoneWeight,data.m_VertexSize_BoneWeight,weights,sizeof(weights));
                write(data.m_pBoneMatrixIndex,data.m_VertexSize_BoneMatrixIndex,idx,sizeof(idx));
            }
        }
        constexpr unsigned short indices[] = {0,1,2,0,2,3};
        std::memcpy(data.m_pIndices,indices,sizeof(indices));
        mesh->UnlockMesh(4,6,data);
        mesh->Draw(0,6);
        if (colors)
        {
            mesh->SetColorMesh(nullptr,0);
            ctx->DestroyStaticMesh(colors);
        }
        if (packed) ctx->DestroyStaticMesh(mesh);
        ctx->SetNumBoneWeights(0);
        ctx->Bind(nullptr);
        ctx->EndRender();
        ms->EndFrame();
        unsigned char left[3]{}, right[3]{};
        ctx->ReadPixels(80,120,1,1,left,IMAGE_FORMAT_RGB888);
        ctx->ReadPixels(216,120,1,1,right,IMAGE_FORMAT_RGB888);
        ms->SwapBuffers();
        const auto* lit = skin ? right : left;
        const auto* blank = skin ? left : right;
        std::printf("DX11 model packed=%d skin=%d RGB %u %u %u\n", packed,skin,lit[0],lit[1],lit[2]);
        CHECK(!std::memcmp(blank,background,3));
        for (int i=0; i<3; ++i)
        {
            const float linear = (expectedRGB ? expectedRGB[i] : lightByte) / 255.f;
            const float srgb = linear <= .0031308f ? 12.92f * linear :
                1.055f * std::pow(linear,1.f/2.4f) - .055f;
            CHECK(std::abs(lit[i] - srgb*255.f) <= (expectedRGB ? 5.f : 3.f));
        }
        return true;
    };
    CHECK(render(false,false,1,204) && render(false,true,-1,51) &&
          render(true,false,1,204) && render(true,true,1,204));
    if (!pbr)
    {
        // Same model draw, four controlled public light states. The GPU must
        // retain explicit black, combine both slots, and reject out-of-range / off-axis lights.
        LightDesc_t directions[2]{};
        directions[0].m_Type=MATERIAL_LIGHT_DIRECTIONAL;
        directions[0].m_Direction.Init(0,0,-1);
        directions[0].m_Color.Init(.6f,0,0);
        directions[1]=directions[0];
        directions[1].m_Color.Init(0,.5f,0);
        const int combined[]={153,128,0}, dark[]={0,0,0}, blue[]={0,0,144};
        CHECK(render(false,false,1,0,directions,2,combined));
        CHECK(render(false,false,1,0,nullptr,0,dark));

        LightDesc_t local{};
        local.m_Type=MATERIAL_LIGHT_POINT;
        local.m_Position.Init(-.5f,0,2);
        local.m_Color.Init(0,0,.8f);
        local.m_Attenuation0=.75f;
        local.m_Attenuation2=.25f;
        CHECK(render(false,false,1,0,&local,1,blue));
        local.m_Range=1.f;
        CHECK(render(false,false,1,0,&local,1,dark));

        local.m_Type=MATERIAL_LIGHT_SPOT;
        local.m_Position.Init(.35f,0,2);
        local.m_Range=0.f;
        local.m_Direction.Init(0,0,-1);
        local.m_ThetaDot=.95f;
        local.m_PhiDot=.85f;
        local.m_Falloff=1.f;
        CHECK(render(true,true,1,0,&local,1,blue));
        local.m_Direction.Init(1,0,0);
        CHECK(render(true,true,1,0,&local,1,dark));
        std::puts("DX11 model lights: two directional slots, black ambient, point range, skinned spot cone and reset confirmed");

        const int bakedOnly[]={56,137,0}, litBaked[]={56,137,76};
        CHECK(render(false,false,1,0,nullptr,0,bakedOnly,1));
        CHECK(render(false,true,1,0,nullptr,0,bakedOnly,1));
        CHECK(render(true,false,1,0,nullptr,0,bakedOnly,1));
        CHECK(render(true,false,1,0,nullptr,0,bakedOnly,3));
        CHECK(render(false,false,1,0,nullptr,0,bakedOnly,4));
        directions[0].m_Color.Init(0,0,.3f);
        CHECK(render(true,true,1,0,directions,1,litBaked,1));
        CHECK(render(false,false,1,0,nullptr,0,dark,2));
        std::puts("DX11 baked COLOR1: direct VHV upload, static prop subrange, interleaved byte offset, four weight/format paths, direct-light sum and detach verified");
    }
    ctx->Release();
    material->DecrementReferenceCount();
    material->DeleteIfUnreferenced();
    CHECK(!ms->IsMaterialLoaded("__dx11_lit_model_probe"));
    std::printf("DX11 %s model ambient normal and Source bone palette verified for raw and packed vertices\n",pbr ? "PBR diffuse" : "VertexLitGeneric");
    return true;
}

static bool independentMaterialPages(IMaterialSystem* ms)
{
    struct Fill final : ITextureRegenerator {
        unsigned char rgb[3]{};
        void RegenerateTextureBits(ITexture*,IVTFTexture* v,Rect_t*) override {
            for(int y=0;y<2;++y) for(int x=0;x<2;++x){auto* pixel=v->ImageData(0,0,0,x,y);std::copy_n(rgb,3,pixel);pixel[3]=255;}
        }
        void Release() override {}
    } fill;
    ITexture* tex[2]{}; IMaterial* page[2]{};
    const char* names[]={"dx11_probe_glyph_page_a","dx11_probe_glyph_page_b"};
    const char* label="__dx11_probe_glyph_page";
    const int initial=ms->GetNumMaterials();
    for(int i=0;i<2;++i){
        std::fill_n(fill.rgb,3,0);fill.rgb[i]=255;
        tex[i]=ms->CreateProceduralTexture(names[i],"VGUI",2,2,IMAGE_FORMAT_RGBA8888,TEXTUREFLAGS_NOMIP);
        CHECK(tex[i] && !tex[i]->IsError());
        tex[i]->SetTextureRegenerator(&fill);tex[i]->Download(nullptr,0);tex[i]->SetTextureRegenerator(nullptr);
        auto* kv=new KeyValues("UnlitGeneric");kv->SetString("$basetexture",names[i]);kv->SetInt("$ignorez",1);kv->SetInt("$nocull",1);
        page[i]=ms->CreateMaterial(label,kv);CHECK(page[i] && !page[i]->IsErrorMaterial());
    }
    CHECK(page[0]!=page[1] && !std::strcmp(page[0]->GetName(),page[1]->GetName()));
    CHECK(ms->GetNumMaterials()==initial+2);
    ms->BeginFrame(.016f); auto* ctx=ms->GetRenderContext();CHECK(ctx);ctx->BeginRender();ctx->Viewport(0,0,320,240);
    ctx->ClearColor3ub(0,0,0);ctx->ClearBuffers(true,true,true);
    for(int i=0;i<2;++i) ctx->DrawScreenSpaceRectangle(page[i],20+i*100,20,80,80,0,0,1,1,2,2);
    ctx->Bind(nullptr);ctx->EndRender();ms->EndFrame();
    unsigned char a[3]{},b[3]{};ctx->ReadPixels(60,60,1,1,a,IMAGE_FORMAT_RGB888);ctx->ReadPixels(160,60,1,1,b,IMAGE_FORMAT_RGB888);
    ctx->Release();ms->SwapBuffers();
    CHECK(a[0]>=250 && a[1]<=2 && a[2]<=2 && b[1]>=250 && b[0]<=2 && b[2]<=2);
    page[0]->DecrementReferenceCount();page[0]->DeleteIfUnreferenced();
    CHECK(ms->FindProceduralMaterial(label,"VGUI",nullptr)==page[1]);
    page[1]->DecrementReferenceCount();page[1]->DeleteIfUnreferenced();
    CHECK(!ms->IsMaterialLoaded(label) && ms->GetNumMaterials()==initial);
    for(auto* t:tex){t->Release();t->DeleteIfUnreferenced();}
    std::printf("DX11 two pages of the same material name keep their own GPU pixels: (%u,%u,%u),(%u,%u,%u)\n",a[0],a[1],a[2],b[0],b[1],b[2]);
    return true;
}

static bool proceduralTextureRelease(IMaterialSystem* ms)
{
    struct Producer final : ITextureRegenerator
    {
        int generations = 0, releases = 0;
        void RegenerateTextureBits(ITexture*, IVTFTexture*, Rect_t*) override { ++generations; }
        void Release() override { ++releases; }
    } producer;

    auto* tex = ms->CreateProceduralTexture("dx11_probe_video", "DX11 probe", 8, 8,
                                            IMAGE_FORMAT_RGBA8888, TEXTUREFLAGS_NOMIP);
    CHECK(tex && !tex->IsError());
    auto* secondOwner=ms->CreateProceduralTexture("dx11_probe_video","DX11 probe",8,8,IMAGE_FORMAT_RGBA8888,TEXTUREFLAGS_NOMIP);
    CHECK(secondOwner==tex);
    tex->SetTextureRegenerator(&producer);
    struct DetachProducer
    {
        ITexture* texture;
        ~DetachProducer() { texture->SetTextureRegenerator(nullptr); }
    } detach{tex};
    tex->Download(nullptr, 0);
    CHECK(producer.generations == 1);
    tex->DeleteIfUnreferenced();
    CHECK(producer.releases == 0);
    tex->Release(); // first create result
    tex->DeleteIfUnreferenced();
    CHECK(producer.releases==0);
    auto* keys=new KeyValues("UnlitGeneric");
    keys->SetString("$basetexture","dx11_probe_video");
    auto* held=ms->CreateMaterial("__dx11_owns_atlas",keys);
    CHECK(held && !held->IsErrorMaterial());
    bool found=false; auto* slot=held->FindVar("$basetexture",&found);
    CHECK(found && slot && slot->GetTextureValue()==tex);
    slot->SetTextureValue(tex); // assigning the same pointer must not leak
    secondOwner->Release();
    tex->DeleteIfUnreferenced();
    CHECK(producer.releases==0);
    tex->Download(nullptr,0);
    CHECK(producer.generations==2);
    held->DecrementReferenceCount(); held->DeleteIfUnreferenced();
    tex->DeleteIfUnreferenced();
    tex->DeleteIfUnreferenced();
    CHECK(producer.releases == 1);
    CHECK(ms->FindTexture("dx11_probe_video", "DX11 probe") == tex);
    tex->Download(nullptr, 0);
    CHECK(producer.generations == 2);
    std::puts("DX11 texture stays alive across two create owners and a material; final release detaches the producer once");
    return true;
}

static bool vguiTopLeftProjection(IMaterialSystem* ms)
{
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->Viewport(0,0,320,240);
    ctx->MatrixMode(MATERIAL_PROJECTION);
    const auto approxEqual = [](float a, float b) { return std::abs(a-b) < .0001f; };
    for (bool legacy : {false,true})
    {
        ctx->PushMatrix();
        ctx->LoadIdentity();
        if (legacy) ctx->Scale(1.f,-1.f,1.f);
        ctx->Ortho(.5,.5,320.5,240.5,-1.,1.);
        VMatrix p;
        ctx->GetMatrix(MATERIAL_PROJECTION,&p);
        ctx->PopMatrix();
        CHECK(approxEqual(p[1][1]*.5f+p[1][3],1.f));
        CHECK(approxEqual(p[1][1]*240.5f+p[1][3],-1.f));
        CHECK(approxEqual(p[0][0]*.5f+p[0][3],-1.f));
    }
    // A caller-supplied reflection outside the legacy viewport contract
    // remains intact; this is not a global range- or sign-based flip.
    ctx->PushMatrix();
    ctx->LoadIdentity();
    ctx->Scale(1.f,-1.f,1.f);
    ctx->Ortho(0.,0.,80.,60.,-1.,1.);
    VMatrix p;
    ctx->GetMatrix(MATERIAL_PROJECTION,&p);
    ctx->PopMatrix();
    CHECK(p[1][1] > 0.f);
    ctx->MatrixMode(MATERIAL_MODEL);
    ctx->Release();
    std::puts("DX11 VGUI maps upper and lower edges correctly with and without the legacy prefix");
    return true;
}

struct Vertex { float position[3], uv[2], light[2]; };
static_assert(sizeof(Vertex) == 28);
struct Surface
{
    int sort = -1, planes=1;
    int size[2]{}, offset[2]{};
    std::vector<Vertex> vertices;
    std::vector<unsigned char> light;
};

// These are two encodings of the same Site19 probe. A fully rough
// dielectric over a black lightmap isolates the coarsest reflection mip.
// Scale the UVs without changing the triangle or view, then collapse them.
static bool siteReflections(IMaterialSystem* ms, const std::string& cube)
{
    auto* black = ms->CreateProceduralTexture("__pbr_probe_black", "DX11 probe", 2, 2,
                                              IMAGE_FORMAT_RGBA8888, TEXTUREFLAGS_NOMIP);
    CHECK(black && !black->IsError());
    // Also draw a point in the overlap of two real garage captures, first
    // independently and then with each used as the owning face. A rebuilt
    // BSP may have different probe names or no local captures at all.
    const char* garage[] = {"maps/scp_site19_a1/c-537_4962_-709", "maps/scp_site19_a1/c248_4872_-709"};
    const char* origins[] = {"[-537 4962 -709]", "[248 4872 -709]"};
    const bool testSeam = ms->IsTextureLoaded(garage[0]) && ms->IsTextureLoaded(garage[1]);
    unsigned char rgb[6][3][3]{};
    for (int pass = 0; pass < (testSeam ? 6 : 2); ++pass)
    {
        const bool garagePass = pass >= 2;
        const auto name = garagePass ? std::string(garage[pass%2]) : cube + (pass ? ".hdr" : "");
        auto* kv = new KeyValues("PBR");
        kv->SetString("$envmap", name.c_str());
        if (garagePass) kv->SetString("$mraotexture", "__native_white");
        if (pass >= 4) kv->SetString("$probeorigin", origins[pass%2]);
        auto* mat = ms->CreateMaterial("__pbr_probe", kv);
        CHECK(mat && !mat->IsErrorMaterial());
        ms->BeginFrame(.016f);
        auto* ctx = ms->GetRenderContext();
        CHECK(ctx);
        ctx->BeginRender();
        ctx->Viewport(0, 0, 320, 240);
        for (auto mode : {MATERIAL_MODEL, MATERIAL_VIEW, MATERIAL_PROJECTION})
        {
            ctx->MatrixMode(mode);
            ctx->LoadIdentity();
        }
        const float ox = garagePass ? -145.f : 0.f;
        const float oy = garagePass ? 4917.f : 0.f;
        const float oz = garagePass ? -709.f : 0.f;
        if (garagePass)
        {
            ctx->MatrixMode(MATERIAL_VIEW);
            ctx->LoadMatrix(VMatrix(1,0,0,-ox, 0,1,0,-oy, 0,0,1,-oz, 0,0,0,1));
            ctx->MatrixMode(MATERIAL_PROJECTION);
        }
        ctx->ClearColor3ub(255, 0, 255);
        ctx->ClearBuffers(true, true, true);
        ctx->BindLightmapTexture(black);
        ctx->Bind(mat);
        auto* tex = mat->FindVar("$envmap", nullptr, false)->GetTextureValue();
        CHECK(tex && tex->IsCubeMap() && !tex->IsError());
        constexpr float scale[] = {1.f, .0001f, 0.f};
        constexpr unsigned short indices[] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 3; ++i)
        {
            // Same ray in all three viewports, even when the last cubemap
            // mip uses seamless filtering across its six one-texel faces.
            ctx->Viewport(96*i, 0, 96, 96);
            auto* mesh = ctx->CreateStaticMesh(mat->GetVertexFormat(), "DX11 probe", mat);
            CHECK(mesh);
            mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
            MeshDesc_t d{};
            mesh->LockMesh(4, 6, d);
            CHECK(d.m_pPosition && d.m_pTexCoord[0] && d.m_pTexCoord[1] && d.m_pIndices);
            for (int k = 0; k < 4; ++k)
            {
                const float u = (k == 1 || k == 2) ? 1.f : 0.f, t = k >= 2 ? 1.f : 0.f;
                const float pos[] = {ox+u-.5f, oy+t-.5f, oz+.75f};
                const float uv[] = {u*scale[i], t*scale[i]};
                std::memcpy(reinterpret_cast<char*>(d.m_pPosition) + k*d.m_VertexSize_Position, pos, sizeof pos);
                for (int j = 0; j < 2; ++j)
                    std::memcpy(reinterpret_cast<char*>(d.m_pTexCoord[j]) + k*d.m_VertexSize_TexCoord[j], uv, sizeof uv);
            }
            std::memcpy(d.m_pIndices, indices, sizeof indices);
            mesh->UnlockMesh(4, 6, d);
            mesh->Draw(0, 6);
            ctx->DestroyStaticMesh(mesh);
        }
        ctx->Viewport(0, 0, 320, 240);
        for (int i = 0; i < 3; ++i)
            ctx->ReadPixels(48+96*i, 48, 1, 1, rgb[pass][i], IMAGE_FORMAT_RGB888);
        ctx->Bind(nullptr);
        ctx->BindLightmapTexture(nullptr);
        ctx->EndRender();
        ctx->Release();
        ms->EndFrame();
        ms->SwapBuffers();
        mat->DecrementReferenceCount();
        mat->DeleteIfUnreferenced();
    }
    black->Release();
    black->DeleteIfUnreferenced();
    std::printf("Site19 PBR red channel at standard, small and zero UV scale: LDR %u/%u/%u HDR %u/%u/%u\n",
                rgb[0][0][0],rgb[0][1][0],rgb[0][2][0],rgb[1][0][0],rgb[1][1][0],rgb[1][2][0]);
    for (int c = 0; c < 3; ++c)
    {
        CHECK(rgb[0][0][c] > 4 && std::abs(rgb[0][0][c] - rgb[1][0][c]) <= 2);
        for (int hdr = 0; hdr < 2; ++hdr)
            CHECK(std::abs(rgb[hdr][0][c] - rgb[hdr][1][c]) <= 1 && rgb[hdr][2][c] == 0);
    }
    if (testSeam)
    {
        std::printf("Site19 PBR garage boundary, separate %u/%u, blended %u/%u\n",
                    rgb[2][0][0],rgb[3][0][0],rgb[4][0][0],rgb[5][0][0]);
        const int lo = std::min(rgb[2][0][0], rgb[3][0][0]);
        const int hi = std::max(rgb[2][0][0], rgb[3][0][0]);
        CHECK(hi - lo > 15);
        CHECK(rgb[4][0][0] > lo + 2 && rgb[4][0][0] < hi - 2);
        for (int c = 0; c < 3; ++c)
            CHECK(std::abs(rgb[4][0][c] - rgb[5][0][c]) <= 1);
    }
    else std::puts("Site19 PBR garage captures unavailable");
    return true;
}

static bool mapMaterials(IMaterialSystem* ms, HWND window, const wchar_t* bsp, const wchar_t* output)
{
    constexpr int width = 960, height = 540;
    auto config = ms->GetCurrentConfigForVideoCard();
    config.m_VideoMode.m_Width = width;
    config.m_VideoMode.m_Height = height;
    CHECK(ms->SetMode(window, config));
    ms->BeginFrame(0.016f);
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    ctx->BeginRender();
    ctx->Viewport(0, 0, width, height);
    ctx->ClearColor3ub(33, 42, 56);
    ctx->ClearBuffers(true, true, true);
    ctx->MatrixMode(MATERIAL_MODEL);
    ctx->LoadIdentity();
    CHECK(_setmode(_fileno(stdin), _O_BINARY) != -1);
    float camera[4]; CHECK(std::cin.read(reinterpret_cast<char*>(camera),sizeof camera));
    const auto angle=camera[3]*.01745329252f, co=std::cos(angle), si=std::sin(angle);
    const bool site=std::filesystem::path(bsp).stem()==L"scp_site19_a1";
    ctx->MatrixMode(MATERIAL_VIEW);
    ctx->LoadMatrix(VMatrix(si,-co,0,-si*camera[0]+co*camera[1], 0,0,1,-camera[2],
                            co,si,0,-co*camera[0]-si*camera[1], 0,0,0,1));
    ctx->MatrixMode(MATERIAL_PROJECTION);
    ctx->LoadMatrix(VMatrix(1,0,0,0, 0,float(width)/height,0,0, 0,0,1,-2, 0,0,1,0));
    int surfaces, triangles = 0, bumpedSurfaces=0;
    std::vector<Surface> world;
    ms->BeginLightmapAllocation();
    int total = 0, loaded = 0, faces = 0, covered = 0, count;
    std::string name;
    while (std::cin >> count >> surfaces && std::getline(std::cin, name))
    {
        CHECK(surfaces >= 0 && surfaces <= count);
        name.erase(0, 1);
        ++total;
        faces += count;
        auto* mat = ms->FindMaterial(name.c_str(), "World textures", false);
        if (!mat || mat->IsErrorMaterial() || !mat->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_LIGHTMAP) ||
            mat->GetMappingWidth() <= 0 || mat->GetMappingHeight() <= 0 ||
            ms->FindMaterial(name.c_str(), "World textures", false) != mat)
        {
            if (total - loaded <= 4) std::fprintf(stderr, "Unresolved: %s\n", name.c_str());
            return false;
        }
        ++loaded;
        covered += count;
        for (int i = 0; i < surfaces; ++i)
        {
            Surface& f = world.emplace_back();
            int n;
            CHECK(std::cin.read(reinterpret_cast<char*>(&n), sizeof(n)));
            CHECK(std::cin.read(reinterpret_cast<char*>(f.size), sizeof(f.size)));
            CHECK(std::cin.read(reinterpret_cast<char*>(&f.planes),sizeof(f.planes)) && (f.planes==1 || f.planes==4));
            CHECK(n > 0 && n <= 200000 && n % 3 == 0);
            for (int dim : f.size) CHECK(dim >= 0 && dim <= 512);
            if (f.size[0] && f.size[1])
            {
                f.sort = ms->AllocateLightmap(f.size[0], f.size[1], f.offset, mat);
                f.light.resize(f.size[0] * f.size[1] * 4 * f.planes);
                bumpedSurfaces+=int(f.planes==4);
                CHECK(std::cin.read(reinterpret_cast<char*>(f.light.data()), f.light.size()));
            }
            else f.sort = ms->AllocateWhiteLightmap(mat);
            CHECK(f.sort >= 0);
            f.vertices.resize(n);
            CHECK(std::cin.read(reinterpret_cast<char*>(f.vertices.data()), n * sizeof(Vertex)));
        }
    }
    ms->EndLightmapAllocation();
    const auto committedSorts=ms->GetNumSortIDs();
    ms->ResetMaterialLightmapPageInfo();
    CHECK(committedSorts>0 && ms->GetNumSortIDs()==committedSorts);
    std::vector<MaterialSystem_SortInfo_t> sorts(ms->GetNumSortIDs());
    ms->GetSortInfo(sorts.data());
    std::vector<std::vector<Vertex>> groups(sorts.size());
    ms->BeginUpdateLightmaps();
    int pages = 0;
    for (auto& f : world)
    {
        CHECK(size_t(f.sort) < sorts.size());
        int page = sorts[f.sort].lightmapPageID;
        if (!f.light.empty())
        {
            CHECK(page >= 0);
            pages = std::max(pages, page + 1);
            int w, h;
            ms->GetLightmapPageSize(f.sort, &w, &h);
            CHECK(w >= f.offset[0] + f.size[0] && h >= f.offset[1] + f.size[1]);
            std::vector<float> rgba(f.light.size(), 1.0f);
            for (size_t j = 0; j < rgba.size(); j += 4)
            {
                float scale = std::ldexp(1.0f/255, static_cast<signed char>(f.light[j+3]));
                for (int c = 0; c < 3; ++c) rgba[j+c] = f.light[j+c] * scale;
            }
            const size_t stride=size_t(f.size[0])*f.size[1]*4;
            const bool d=f.planes==4;
            ms->UpdateLightmap(page,f.size,f.offset,rgba.data(),d?rgba.data()+stride:nullptr,
                               d?rgba.data()+stride*2:nullptr,d?rgba.data()+stride*3:nullptr);
            for (auto& v : f.vertices)
            {
                v.light[0] = (f.offset[0] + v.light[0]) / w;
                v.light[1] = (f.offset[1] + v.light[1]) / h;
            }
        }
        auto& dst = groups[f.sort];
        dst.insert(dst.end(), f.vertices.begin(), f.vertices.end());
    }
    ms->EndUpdateLightmaps();
    // A forced update of the current output mode doesn't discard the native
    // linear lightmaps. The subsequent pixel/world checks still use them.
    const auto currentMode = ms->GetCurrentConfigForVideoCard();
    CHECK(!ms->OverrideConfig(currentMode, true));
    std::puts("DX11 mode refresh keeps existing world lightmaps");
    std::printf("World lightmaps: %d pages, %zu sort groups\n", pages, sorts.size());
    CHECK(pages > 0);
    for (size_t group = 0; group < sorts.size(); ++group)
    {
        const auto& batch = groups[group];
        int vertices = static_cast<int>(batch.size());
        auto* mat = sorts[group].material;
        ctx->Bind(mat);
        ctx->BindLightmapPage(sorts[group].lightmapPageID);
        for (int first = 0; first < vertices; first += 8190)
        {
            auto* mesh = ctx->CreateStaticMesh(mat->GetVertexFormat(), "World textures", mat);
            CHECK(mesh && ctx->GetCurrentMaterial() == mat);
            const int n = std::min(vertices - first, 8190);
            mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
            MeshDesc_t desc{};
            mesh->LockMesh(n, n, desc);
            CHECK(desc.m_pPosition && desc.m_pTexCoord[0] && desc.m_pTexCoord[1] && desc.m_pIndices);
            for (int i = 0; i < n; ++i)
            {
                const auto& v = batch[first+i];
                std::memcpy(reinterpret_cast<char*>(desc.m_pPosition) + i*desc.m_VertexSize_Position,
                            v.position, sizeof(v.position));
                std::memcpy(reinterpret_cast<char*>(desc.m_pTexCoord[0]) + i*desc.m_VertexSize_TexCoord[0],
                            v.uv, sizeof(v.uv));
                std::memcpy(reinterpret_cast<char*>(desc.m_pTexCoord[1]) + i*desc.m_VertexSize_TexCoord[1],
                            v.light, sizeof(v.light));
                desc.m_pIndices[i] = static_cast<unsigned short>(i);
            }
            mesh->UnlockMesh(n, n, desc);
            mesh->Draw(0, n);
            ctx->DestroyStaticMesh(mesh);
            triangles += n / 3;
        }
    }
    std::vector<unsigned char> rgb(width*height*3);
    ctx->ReadPixels(0,0,width,height,rgb.data(), IMAGE_FORMAT_RGB888);
    ctx->EndRender();
    ctx->Release();
    ms->EndFrame();
    ms->SwapBuffers();
    std::ofstream file(std::filesystem::path(output), std::ios::binary);
    file << "P6\n" << width << " " << height << "\n255\n";
    CHECK(file.write(reinterpret_cast<const char*>(rgb.data()), rgb.size()));
    int changed = 0;
    for (size_t i = 0; i < rgb.size(); i += 3)
        if (rgb[i] != 33 || rgb[i+1] != 42 || rgb[i+2] != 56) ++changed;
    std::printf("World triangles %d, covered pixels %d\n", triangles, changed);
    CHECK(triangles && changed > width*height/4);
    std::printf("World materials %d/%d, BSP faces covered %d/%d\n", loaded, total, covered, faces);
    CHECK(total && total == loaded && covered == faces && ms->GetNumMaterials() == loaded);
    if (site)
    {
        // A cubemap rebuild creates multiple BSP patches for the same base
        // material. Inspect what was actually bound, including those patches.
        std::set<std::string> bases;
        std::set<IMaterial*> checked;
        int localized = 0;
        std::string probe;
        for (const auto& sorted : sorts)
        {
            auto* m = sorted.material;
            if (!checked.insert(m).second) continue;
            CHECK(m && !m->IsErrorMaterial() && !_stricmp(m->GetShaderName(),"PBR"));
            CHECK(m->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_BUMPED_LIGHTMAPS));
            for (auto p:{"$basetexture","$bumpmap","$mraotexture"}) {
                bool found=false; auto* var=m->FindVar(p,&found,false);
                CHECK(found && var->IsTexture() && var->GetTextureValue() && !var->GetTextureValue()->IsError());
            }
            bases.insert(m->FindVar("$basetexture",nullptr,false)->GetTextureValue()->GetName());
            if (!_strnicmp(m->GetName(),"maps/",5))
            {
                auto* env = m->FindVar("$envmap",nullptr,false);
                CHECK(!m->UsesEnvCubemap() && env && env->IsTexture());
                CHECK(env->GetTextureValue() && !env->GetTextureValue()->IsError() && env->GetTextureValue()->IsCubeMap());
                if (probe.empty()) probe = env->GetTextureValue()->GetName();
                ++localized;
            }
        }
        CHECK(checked.size() == size_t(loaded));
        for (auto key:{"scp/map/tilefloor","scp/map/medibay","scp/map/ceiling","scp/map/concretewall"})
            CHECK(bases.count(key));
        std::printf("Site19: %zu PBR bases, %d localized cubemap materials, %d directional faces\n",
                    bases.size(), localized, bumpedSurfaces);
        if (!probe.empty()) CHECK(siteReflections(ms, probe));
        return true;
    }
    // This BSP overrides the generic cubemap for a specific floor surface.
    const char* floor = "maps/dm_lockdown/tile/tilefloor001b_-3184_4720_192";
    CHECK(ms->IsMaterialLoaded(floor));
    auto* patched = ms->FindMaterial(floor, "World textures");
    auto* parent = ms->FindMaterial("tile/tilefloor001b", "World textures");
    CHECK(!parent->IsErrorMaterial() && parent != patched);
    CHECK(parent->UsesEnvCubemap() && !patched->UsesEnvCubemap());
    CHECK(parent->GetMappingWidth() == patched->GetMappingWidth());
    CHECK(ms->IsTextureLoaded("tile/tilefloor001b"));
    std::puts("BSP cubemap override and original VPK material are distinct");
    return true;
}

static bool resourcesAcrossLevels(IMaterialSystem* ms, HWND window)
{
    struct Receiver final : IAsyncTextureOperationReceiver
    {
        int refs = 1, finds = 0;
        bool received = false;
        int AddRef() override { return ++refs; }
        int Release() override { return --refs; }
        int GetRefCount() const override { return refs; }
        void OnAsyncCreateComplete(ITexture*,void*) override {}
        void OnAsyncMapComplete(ITexture*,void*,void*,int) override {}
        void OnAsyncReadbackBegin(ITexture*,ITexture*,void*) override {}
        void OnAsyncFindComplete(ITexture* t,void* arg) override
        {
            ++finds;
            received = t && !t->IsError() && arg == this;
        }
    } request;
    auto* ctx = ms->GetRenderContext();
    CHECK(ctx);
    auto* target = ms->FindTexture("_rt_testfull", "RenderTargets");
    auto* material = ms->FindMaterial("console/startup_loading", "DX11 level probe");
    CHECK(target && !target->IsError() && material && !material->IsErrorMaterial());
    ms->BeginLightmapAllocation();
    int offset[2]{};
    CHECK(ms->AllocateLightmap(2,2,offset,material) == 0);
    ms->EndLightmapAllocation();
    ctx->SetFrameBufferCopyTexture(target,0);
    ms->AsyncFindTexture("brick/brickwall026f", "DX11 level probe", &request, &request, false);
    CHECK(request.refs == 2 && !request.finds);
    int w, h;
    ms->GetBackBufferDimensions(w,h);
    ms->ModShutdown();

    int keptW, keptH;
    ms->GetBackBufferDimensions(keptW,keptH);
    CHECK(keptW == w && keptH == h);
    CHECK(ms->GetNumSortIDs() == 0 && ms->GetNumMaterials() == 0 &&
          !ctx->GetFrameBufferCopyTexture(0) && !ctx->GetCurrentMaterial());
    CHECK(request.refs == 1 && request.finds == 0);
    CHECK(!ms->IsTextureLoaded("console/startup_loading") &&
          !ms->IsMaterialLoaded("console/startup_loading"));

    ms->ModInit();
    auto* missing = ms->FindMaterial("__dx11_test_missing_after_level_reload", "DX11 level probe", false);
    CHECK(missing && missing->IsErrorMaterial() && missing->GetMappingWidth() == 32);
    material = ms->FindMaterial("console/startup_loading", "DX11 level probe");
    CHECK(material && !material->IsErrorMaterial());
    ms->AsyncFindTexture("brick/brickwall026f", "DX11 level probe", &request, &request, false);
    ms->BeginFrame(.016f);
    CHECK(request.refs == 1 && request.finds == 1 && request.received);
    ctx->BeginRender();
    ctx->Viewport(0,0,w,h);
    ctx->ClearColor3ub(15,33,55);
    ctx->ClearBuffers(true,true,true);
    ctx->DrawScreenSpaceQuad(missing);
    ctx->EndRender();
    ms->EndFrame();
    unsigned char magenta[3]{}, black[3]{};
    ctx->ReadPixels(w*3/4,h/4,1,1,magenta,IMAGE_FORMAT_RGB888);
    ctx->ReadPixels(w/4,h/4,1,1,black,IMAGE_FORMAT_RGB888);
    ctx->Release();
    ms->SwapBuffers();
    CHECK(magenta[0] == 255 && !magenta[1] && magenta[2] == 255 &&
          !black[0] && !black[1] && !black[2]);
    // Verify that normal frame presentation is still possible after the
    // level's asset cache and lightmap namespace have been replaced.
    CHECK(frame(ms,window,w,h,73));
    std::puts("DX11 same-device level restart: discarded old targets, lightmaps and pending lookup; rebuilt materials and rendered");
    return true;
}

static bool probe(const std::filesystem::path& runtime, const wchar_t* map, const wchar_t* output)
{
    wchar_t exe[32768];
    CHECK(GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe)));
    auto dll = std::filesystem::path(exe).parent_path() / L"materialsystem.dll";
    CHECK(!GetModuleHandleW(L"materialsystem.dll"));
    CHECK(!GetModuleHandleW(L"shaderapidx11.dll"));
    auto module = LoadLibraryW(dll.c_str());
    CHECK(module);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
    CHECK(factory);
    int status = -1;
    CHECK(!factory("UnknownVersion", &status) && status == IFACE_FAILED);
    auto* ms = static_cast<IMaterialSystem*>(factory(MATERIAL_SYSTEM_INTERFACE_VERSION, &status));
    CHECK(ms && status == IFACE_OK && !ms->GetRenderContext());
    CHECK(!ms->Init("invalid", nullptr, nullptr, nullptr));
    HMODULE fsModule = nullptr;
    IFileSystem* fs = nullptr;
    CreateInterfaceFn fsFactory = nullptr;
    if (map)
    {
        CommandLine()->CreateCmdLine(GetCommandLineA());
        fsModule = LoadLibraryExW((runtime / L"filesystem_stdio.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        CHECK(fsModule);
        fsFactory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(fsModule, "CreateInterface"));
        CHECK(fsFactory);
        fs = static_cast<IFileSystem*>(fsFactory(FILESYSTEM_INTERFACE_VERSION, nullptr));
        CHECK(fs && fs->Connect(fsFactory) && fs->Init() == INIT_OK);
        auto root = std::filesystem::current_path();
        fs->AddSearchPath(root.string().c_str(), "GAME");
        for (auto pack : {"hl2_pak.vpk", "hl2_textures.vpk", "hl2_misc.vpk"})
            fs->AddSearchPath((root / pack).string().c_str(), "GAME");
        // The SCP BSP uses loose project texture overrides. The stock
        // Lockdown asset test intentionally keeps the stock VPK ordering.
        if (std::filesystem::path(map).stem()==L"scp_site19_a1")
            fs->AddSearchPath(root.string().c_str(),"GAME",PATH_ADD_TO_HEAD);
        if (std::wcscmp(map,L"--vehicle-lod0")) fs->AddSearchPath(std::filesystem::path(map).string().c_str(), "GAME", PATH_ADD_TO_HEAD);
        CHECK(fs->FileExists("materials/metal/metalwall062a.vmt", "GAME"));
    }
    const auto registry = VStdLib_GetICVarFactory();
    auto* testCvars = !map && registry ? static_cast<ICvar*>(registry(CVAR_INTERFACE_VERSION,nullptr)) : nullptr;
    if (!map) CHECK(testCvars && testCvars->Connect(registry) && testCvars->Init()==INIT_OK);
    HWND window = CreateWindowW(L"STATIC", L"DX11 probe", WS_POPUP, 0, 0, 480, 320,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(window);
    for (int cycle = 0; cycle != (map ? 1 : 2); ++cycle)
    {
        if (!map) CommandLine()->CreateCmdLine(cycle ?
            "material_probe -window -width 1600 -height 900" :
            "material_probe -windowed -w 1280 -h 720");
        if (!cycle)
        {
            CHECK(ms->Connect(map ? fsFactory : registry));
            ms->SetShaderAPI("shaderapidx11");
            ms->SetAdapter(0, 0);
            CHECK(ms->Init() == INIT_OK);
        }
        else CHECK(ms->Init("shaderapidx11.dll", nullptr, nullptr, registry));
        if (!map)
        {
            const auto& boot = ms->GetCurrentConfigForVideoCard();
            CHECK(boot.Windowed() && boot.m_VideoMode.m_Width == (cycle ? 1600 : 1280) &&
                  boot.m_VideoMode.m_Height == (cycle ? 900 : 720));
        }
        CHECK(ms->GetDisplayAdapterCount() > 0);
        CHECK(ms->GetDisplayDeviceName() && !*ms->GetDisplayDeviceName());
        // A stock host can enable/disable its queue at signon even when the
        // backend runs in immediate mode. Exercise both requests in order.
        CHECK(ms->IsRenderThreadSafe());
        CHECK(!ms->AllowThreading(false, -1));
        for (auto wanted : {MATERIAL_QUEUED_SINGLE_THREADED, MATERIAL_QUEUED_THREADED, MATERIAL_SINGLE_THREADED})
        {
            ms->SetThreadMode(wanted, 0);
            ms->ExecuteQueued();
            CHECK(ms->GetThreadMode() == MATERIAL_SINGLE_THREADED);
            // No device yet: mode negotiation must not allocate a context.
            CHECK(!ms->GetRenderContext());
        }
        CHECK(!ms->AllowThreading(true, 0));
        bool workerThinksSafe = true;
        std::thread worker([&] { workerThinksSafe = ms->IsRenderThreadSafe(); });
        worker.join();
        CHECK(!workerThinksSafe && ms->IsRenderThreadSafe());
        std::puts("DX11 keeps immediate submission across loading queue transitions; worker does not own it");
        CHECK(ms->GetHardwareConfig(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, &status) && status == IFACE_OK);
        // The production loader must find its sibling before the probe takes any
        // reference, and its forwarding must hit exactly that DLL's interfaces.
        auto renderer = GetModuleHandleW(L"shaderapidx11.dll");
        CHECK(renderer);
        wchar_t backendPath[32768];
        DWORD backendLength=GetModuleFileNameW(renderer,backendPath,ARRAYSIZE(backendPath));
        CHECK(backendLength && backendLength<ARRAYSIZE(backendPath));
        std::error_code fileError;
        CHECK(std::filesystem::equivalent(backendPath,dll.parent_path()/L"shaderapidx11.dll",fileError) && !fileError);
        auto pairedFactory=reinterpret_cast<CreateInterfaceFn>(GetProcAddress(renderer,"CreateInterface"));
        CHECK(pairedFactory);
        for (auto version : {SHADER_DEVICE_MGR_INTERFACE_VERSION, SHADERAPI_INTERFACE_VERSION})
        {
            int pairedStatus=-1;
            auto* backend=pairedFactory(version,&pairedStatus);
            CHECK(backend && pairedStatus==IFACE_OK && ms->QueryInterface(version)==backend);
        }
        std::puts("MaterialSystem cold-loaded the built sibling ShaderAPI and forwards its public interfaces");
        CHECK(frame(ms, window, 320, 240, 31));
        if (!map) CHECK(studioRenderData(ms,window));
        ms->SetThreadMode(MATERIAL_QUEUED_THREADED, 0);
        ms->ExecuteQueued();
        auto* immediate = ms->GetRenderContext();
        CHECK(immediate && !immediate->GetCallQueue());
        immediate->Release();
        CHECK(ms->GetThreadMode() == MATERIAL_SINGLE_THREADED);
        ms->SetThreadMode(MATERIAL_SINGLE_THREADED);
        MaterialAdapterInfo_t adapter{};
        ms->GetDisplayAdapterInfo(ms->GetCurrentAdapter(), adapter);
        const char* display = ms->GetDisplayDeviceName();
        CHECK(display && *display && !std::strcmp(display, adapter.m_pDriverName));
        MaterialSystem_Config_t requested = ms->GetCurrentConfigForVideoCard();
        const auto actualFormat = requested.m_VideoMode.m_Format;
        CHECK(actualFormat != IMAGE_FORMAT_UNKNOWN);
        requested.m_VideoMode.m_Format = IMAGE_FORMAT_UNKNOWN;
        CHECK(!ms->OverrideConfig(requested, false));
        CHECK(ms->GetCurrentConfigForVideoCard().m_VideoMode.m_Format == actualFormat);
        std::puts("DX11 reports the active adapter and preserves active video mode settings");
        if (!map) CHECK(videoControls(ms,testCvars) && vguiTopLeftProjection(ms));
        CHECK(map && !std::wcscmp(map,L"--vehicle-lod0") ? realVehicleGeometry(ms,output) : map ? mapMaterials(ms, window, map, output) : assets(ms));
        if (!map) CHECK(repeatedDrawRanges(ms) && screenRectangle(ms) && menuCompositing(ms) &&
                         targets(ms) && independentMaterialPages(ms) && proceduralTextureRelease(ms) && modelPasses(ms) && modelPasses(ms,true) && proxyChain(ms) && rotatingLightmaps(ms));
        CHECK(frame(ms, window, 480, 320, 197));
        if (!map) CHECK(ms->GetNumMaterials() == 2 && ms->IsTextureLoaded("console/startup_loading"));
        if (!map) CHECK(ms->FindTexture("_rt_testfull", "RenderTargets")->GetActualWidth() == 480);
        if (!map) CHECK(resourcesAcrossLevels(ms,window));
        CHECK(!GetModuleHandleW(L"shaderapidx9.dll"));
        ms->Shutdown();
        ms->Disconnect();
        CHECK(!ms->GetRenderContext() && !ms->QueryInterface(SHADERAPI_INTERFACE_VERSION) && !GetModuleHandleW(L"shaderapidx11.dll"));
        if (testCvars) CHECK(!testCvars->FindVar("mat_picmip"));
    }
    if (testCvars) { testCvars->Shutdown(); testCvars->Disconnect(); }
    DestroyWindow(window);
    FreeLibrary(module);

    if (fs)
    {
        fs->Shutdown();
        fs->Disconnect();
        FreeLibrary(fsModule);
    }
    return true;
}

int wmain(int argc, wchar_t** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 3 && argc != 5) return 1;
    auto runtime = std::filesystem::absolute(argv[1]);
    if (!SetCurrentDirectoryW(argv[2]) || !probe(runtime.lexically_normal(),
        argc == 5 ? argv[3] : nullptr, argc == 5 ? argv[4] : nullptr)) return 1;
    std::puts("VMaterialSystem082 lifecycle and DX11 readback passed");
    return 0;
}
