// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "sdk.h"
#include "filesystem.h"
#include "tier1/KeyValues.h"
#include "tier1/utlbuffer.h"
#include "vtf/vtf.h"
#include "variable.h"
#include "materialsystem/imaterialproxy.h"
#include "materialsystem/imaterialproxyfactory.h"

namespace
{
void MaterialTrace(const char* operation, const char* name = nullptr)
{
    static const char* path = std::getenv("SCP_MATERIAL_TRACE");
    if (!path) return;
    FILE* stream = nullptr;
    if (!fopen_s(&stream, path, "a") && stream)
    {
        std::fprintf(stream, "%s %s\n", operation, name ? name : "");
        std::fclose(stream);
    }
}

[[noreturn]] void Unsupported(const char* method)
{
    MaterialTrace("unsupported", method);
    std::fprintf(stderr, "Unsupported material system call: %s\n", method);
    std::fflush(stderr);
    std::abort();
}
#include "unsupported.inc"

// Source asset names are relative to materials/ and omit file extensions.
std::string AssetKey(const char* raw, const char* extension)
{
    if (!raw) return {};
    std::string key(raw);
    for (auto& ch : key)
    {
        if (ch == '\\') ch = '/';
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    }
    if (key.compare(0, 10, "materials/") == 0) key.erase(0, 10);
    if (key.size() >= 4 && key.compare(key.size()-4, 4, extension) == 0) key.resize(key.size()-4);
    if (key.empty() || key.front() == '/' || key.find(':') != std::string::npos ||
        key.find("..") != std::string::npos) return {};
    return key;
}

struct Texture final : UnsupportedITexture
{
    std::string name;
    int w = 0, h = 0, bytes = 0, levels = 0, refs = 0;
    unsigned flags = 0;
    ImageFormat format = IMAGE_FORMAT_UNKNOWN;
    ShaderAPITextureHandle_t handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    ShaderAPITextureHandle_t depth = SHADER_RENDERTARGET_NONE;
    bool renderTarget = false, depthOnly = false, fileBacked = false;
    Vector reflectivity{.5f,.5f,.5f};
    int lowWidth = 0, lowHeight = 0;
    std::vector<unsigned char> lowRes;
    std::map<uint32,std::vector<unsigned char>> resources;
    IShaderAPI* owner = nullptr;
    std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)> pixels{nullptr, DestroyVTFTexture};
    std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)> updateScratch{nullptr, DestroyVTFTexture};
    ITextureRegenerator* generator = nullptr;

    const char* GetName() const override { return name.c_str(); }
    int GetMappingWidth() const override { return w; }
    int GetMappingHeight() const override { return h; }
    int GetActualWidth() const override { return w; }
    int GetActualHeight() const override { return h; }
    int GetMappingDepth() const override { return 1; }
    int GetActualDepth() const override { return 1; }
    bool IsError() const override { return handle == INVALID_SHADERAPI_TEXTURE_HANDLE; }
    int GetNumAnimationFrames() const override { return 1; }
    bool IsMipmapped() const override { return levels > 1; }
    bool IsTranslucent() const override { return flags & (TEXTUREFLAGS_ONEBITALPHA | TEXTUREFLAGS_EIGHTBITALPHA); }
    bool IsNormalMap() const override { return flags & TEXTUREFLAGS_NORMAL; }
    NormalDecodeMode_t GetNormalDecodeMode() const override { return NORMAL_DECODE_NONE; }
    void GetLowResColorSample(float s, float t, float* color) const override
    {
        if (lowRes.empty()) { std::copy_n(reflectivity.Base(),3,color); return; }
        const auto coord = [](float uv, int n) { return std::clamp(int((uv - std::floor(uv))*n),0,n-1); };
        const int offset = 4*(coord(t,lowHeight)*lowWidth + coord(s,lowWidth));
        for (int i = 0; i < 3; ++i) color[i] = lowRes[offset+i]/255.f;
    }
    void* GetResourceData(uint32 type, size_t* bytes) const override
    {
        auto it = resources.find(type);
        if (bytes) *bytes = it == resources.end() ? 0 : it->second.size();
        return it == resources.end() ? nullptr : const_cast<unsigned char*>(it->second.data());
    }
    bool IsCubeMap() const override { return flags & TEXTUREFLAGS_ENVMAP; }
    bool IsVolumeTexture() const override { return false; }
    bool IsProcedural() const override { return pixels != nullptr; }
    void SetTextureRegenerator(ITextureRegenerator* next) override
    {
        if (next == generator) return;
        auto* old = generator;
        generator = next;
        if (old) old->Release();
    }
    bool BDownload(Rect_t* rect, int) override
    {
        if (!pixels) return !IsError();
        if (!owner || IsError()) return false;
        Rect_t clipped{};
        if (rect)
        {
            if (rect->width <= 0 || rect->height <= 0) return false;
            const int left = std::clamp(rect->x,0,w), top = std::clamp(rect->y,0,h);
            const int right = int(std::clamp<long long>(static_cast<long long>(rect->x)+rect->width,0,w));
            const int bottom = int(std::clamp<long long>(static_cast<long long>(rect->y)+rect->height,0,h));
            if (right <= left || bottom <= top) return false;
            clipped = {left,top,right-left,bottom-top};
        }
        if (!rect || ImageLoader::IsCompressed(format))
        {
            // Compressed blocks have their own alignment rules. Give that
            // producer an explicit full-surface request rather than exporting
            // scratch texels outside a requested rectangle.
            if (generator) generator->RegenerateTextureBits(this,pixels.get(),nullptr);
            owner->ModifyTexture(handle);
            owner->TexImageFromVTF(pixels.get(),0);
            return owner->IsTextureResident(handle);
        }
        const int bpp = ImageLoader::SizeInBytes(format);
        if (bpp <= 0) return false;
        if (generator)
        {
            if (!updateScratch)
            {
                updateScratch.reset(CreateVTFTexture());
                if (!updateScratch || !updateScratch->Init(w,h,1,format,flags,1,levels))
                { updateScratch.reset(); return false; }
            }
            // Font/atlas producers own only the requested rectangle. Preserve
            // the rest of the CPU and GPU atlas even if the producer clears
            // unrelated scratch space, or if it updates several panels in turn.
            if (pixels->ComputeTotalSize() != updateScratch->ComputeTotalSize()) return false;
            std::memcpy(updateScratch->ImageData(),pixels->ImageData(),pixels->ComputeTotalSize());
            auto request = clipped;
            generator->RegenerateTextureBits(this,updateScratch.get(),&request);
        }
        owner->ModifyTexture(handle);
        for (int mip=0; mip<levels; ++mip)
        {
            Rect_t area{};
            pixels->ComputeMipLevelSubRect(&clipped,mip,&area);
            int mw=0,mh=0,md=0;
            pixels->ComputeMipLevelDimensions(mip,&mw,&mh,&md);
            if (area.x<0 || area.y<0 || area.x>=mw || area.y>=mh) continue;
            const int width=std::min(area.width,mw-area.x), height=std::min(area.height,mh-area.y);
            if (width<=0 || height<=0) continue;
            auto* dst=pixels->ImageData(0,0,mip,area.x,area.y);
            const int pitch=pixels->RowSizeInBytes(mip);
            if (generator)
            {
                const auto* src=updateScratch->ImageData(0,0,mip,area.x,area.y);
                for (int y=0;y<height;++y) std::memcpy(dst+y*pitch,src+y*pitch,size_t(width)*bpp);
            }
            owner->TexSubImage2D(mip,0,area.x,area.y,0,width,height,format,pitch,false,dst);
        }
        return owner->IsTextureResident(handle);
    }
    void Download(Rect_t* rect, int extra) override { BDownload(rect, extra); }
    bool IsRenderTarget() const override { return renderTarget; }
    unsigned GetFlags() const override { return flags; }
    ImageFormat GetImageFormat() const override { return format; }
    int GetApproximateVidMemBytes() const override { return bytes; }
    void IncrementReferenceCount() override { ++refs; }
    void DecrementReferenceCount() override { if (refs) --refs; }
    void DeleteIfUnreferenced() override;
};

struct DeleteKeys
{
    void operator()(KeyValues* kv) const { kv->deleteThis(); }
};
using MaterialKeys = std::unique_ptr<KeyValues, DeleteKeys>;

class MaterialLibrary;
struct Material final : UnsupportedIMaterial
{
    MaterialLibrary* library = nullptr;
    int pins = 0;
    bool pendingDelete = false;
    bool procedural = false;
    void DeleteIfUnreferenced() override;
    void Pin() { ++pins; }
    void Unpin()
    {
        if (--pins == 0 && pendingDelete) DeleteIfUnreferenced();
    }
    MaterialKeys parameters;
    std::string name, group, shader;
    Texture* base = nullptr;
    unsigned flags = 0;
    float modulation[4] = {1,1,1,1};
    std::vector<std::unique_ptr<MaterialVariable>> vars;
    std::vector<IMaterialVar*> params;
    IMaterialVar* baseVar = nullptr;
    std::unique_ptr<MaterialVariable> missingVar;

    // Instances belong to the factory (often in the client DLL) and may
    // retain pointers to vars and VMT keys. Destroy them before those keys.
    struct ReturnProxy {
        IMaterialProxyFactory* factory;
        void operator()(IMaterialProxy* proxy) const { factory->DeleteProxy(proxy); }
    };
    using OwnedProxy = std::unique_ptr<IMaterialProxy, ReturnProxy>;
    struct ProxySet { std::vector<OwnedProxy> instances; };
    std::shared_ptr<ProxySet> proxies;
    bool bindingProxy = false;
    void CallBindProxy(void* data) override;

    IMaterialVar* Lookup(const char* key) const
    {
        if (key) for (auto* var : params)
            if (!_stricmp(var->GetName(), key)) return var;
        return nullptr;
    }
    IMaterialVar* AddVar(const char* key)
    {
        if (auto* var = Lookup(key)) return var;
        vars.emplace_back(std::make_unique<MaterialVariable>(this, key));
        params.push_back(vars.back().get());
        return params.back();
    }
    bool WorldDiffuse() const
    {
        return !_stricmp(shader.c_str(),"LightmappedGeneric") ||
            (!_stricmp(shader.c_str(),"PBR") && !(flags & MATERIAL_VAR_MODEL));
    }
    bool BumpedWorld() const { return WorldDiffuse() && parameters && *parameters->GetString("$bumpmap",""); }
    bool ModelDiffuse() const
    {
        // These studio materials need normals and hardware skinning as
        // well. Use the diffuse fallback until their special effects exist.
        return !_stricmp(shader.c_str(),"VertexLitGeneric") ||
            !_stricmp(shader.c_str(),"SDK_VertexLitGeneric") ||
            !_stricmp(shader.c_str(),"Eyes") || !_stricmp(shader.c_str(),"EyeRefract") ||
            !_stricmp(shader.c_str(),"Teeth") ||
            (!_stricmp(shader.c_str(),"PBR") && (flags & MATERIAL_VAR_MODEL));
    }
    bool IsModulateDecal() const { return !_stricmp(shader.c_str(),"DecalModulate"); }
    bool IsProjectedShadow() const { return !_stricmp(shader.c_str(),"Shadow"); }
    bool IsShadowBuild() const { return !_stricmp(shader.c_str(),"ShadowBuild"); }
    void SyncLightingFlags()
    {
        auto* var=Lookup("$flags2");
        if (!var) return;
        // Report only the paths this DX11 implementation actually provides.
        int bits=var->GetIntValue() & ~(MATERIAL_VAR2_LIGHTING_MASK|MATERIAL_VAR2_SUPPORTS_HW_SKINNING);
        if (WorldDiffuse()) bits |= MATERIAL_VAR2_LIGHTING_LIGHTMAP;
        if (BumpedWorld()) bits |= MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP;
        if (ModelDiffuse()) bits |= MATERIAL_VAR2_LIGHTING_VERTEX_LIT|MATERIAL_VAR2_SUPPORTS_HW_SKINNING;
        if (IsShadowBuild()) bits |= MATERIAL_VAR2_SUPPORTS_HW_SKINNING;
        var->SetIntValue(bits);
    }
    void InitVars()
    {
        if (!parameters || !vars.empty()) return;
        for (auto* kv = parameters->GetFirstValue(); kv; kv = kv->GetNextValue())
            AddVar(kv->GetName())->SetValueAutodetectType(kv->GetString());
        baseVar = AddVar("$basetexture");
        AddVar("$flags")->SetIntValue(flags);
        AddVar("$flags2");
        SyncLightingFlags();
        if (!Lookup("$alpha")) AddVar("$alpha")->SetFloatValue(1.f);
        if (!Lookup("$color")) AddVar("$color")->SetVecValue(1.f,1.f,1.f);
        if (!Lookup("$frame")) AddVar("$frame")->SetIntValue(0);
    }
    IMaterialVar* FindVar(const char* key, bool* found, bool complain) override
    {
        auto* var = Lookup(key);
        if (found) *found = var != nullptr;
        if (var) return var;
        if (complain) MaterialTrace("MissingVar", key);
        if (!missingVar) missingVar = std::make_unique<MaterialVariable>(this, "__missing");
        missingVar->SetUndefined();
        return missingVar.get();
    }
    IMaterialVar* FindVarFast(const char* key, unsigned* token) override
    {
        if (!key) return nullptr;
        if (token && *token < params.size() && !_stricmp(params[*token]->GetName(),key))
            return params[*token];
        for (unsigned i = 0; i < params.size(); ++i)
            if (!_stricmp(params[i]->GetName(),key))
            {
                if (token) *token = i;
                return params[i];
            }
        return nullptr;
    }
    int ShaderParamCount() const override { return static_cast<int>(params.size()); }
    IMaterialVar** GetShaderParams() override { return params.data(); }
    int Flags2() const
    {
        auto* var = Lookup("$flags2");
        return var ? var->GetIntValue() : 0;
    }
    bool NeedsTangentSpace() override { return Flags2() & MATERIAL_VAR2_NEEDS_TANGENT_SPACES; }
    bool NeedsPowerOfTwoFrameBufferTexture(bool) override { return Flags2() & MATERIAL_VAR2_NEEDS_POWER_OF_TWO_FRAME_BUFFER_TEXTURE; }
    bool NeedsFullFrameBufferTexture(bool) override { return Flags2() & MATERIAL_VAR2_NEEDS_FULL_FRAME_BUFFER_TEXTURE; }
    bool NeedsSoftwareSkinning() override { return !(Flags2() & MATERIAL_VAR2_SUPPORTS_HW_SKINNING); }
    bool NeedsSoftwareLighting() override { return Flags2() & MATERIAL_VAR2_NEEDS_SOFTWARE_LIGHTING; }
    bool NeedsLightmapBlendAlpha() override { return Flags2() & MATERIAL_VAR2_BLEND_WITH_LIGHTMAP_ALPHA; }
    bool IsSpriteCard() override { return !_stricmp(shader.c_str(),"SpriteCard") || (Flags2() & MATERIAL_VAR2_IS_SPRITECARD); }
    MorphFormat_t GetMorphFormat() const override { return 0; } // CPU deformation
    bool WasReloadedFromWhitelist() override { return false; }
    void SetUseFixedFunctionBakedLighting(bool enable) override
    {
        if (auto* var = Lookup("$flags2"))
        {
            const int bit = MATERIAL_VAR2_USE_FIXED_FUNCTION_BAKED_LIGHTING;
            var->SetIntValue(enable ? Flags2() | bit : Flags2() & ~bit);
        }
    }
    void Refresh() override
    {
        if (!parameters) return;
        flags = Lookup("$flags") ? Lookup("$flags")->GetIntValue() : parameters->GetInt("$flags");
        const auto read = [&](const char* name, MaterialVarFlags_t bit)
        {
            if (auto* var = Lookup(name)) SetMaterialVarFlag(bit, var->GetIntValue() != 0);
            else if (parameters->FindKey(name)) SetMaterialVarFlag(bit, parameters->GetInt(name) != 0);
        };
        read("$alphatest", MATERIAL_VAR_ALPHATEST);
        read("$translucent", MATERIAL_VAR_TRANSLUCENT);
        read("$nocull", MATERIAL_VAR_NOCULL);
        read("$ignorez", MATERIAL_VAR_IGNOREZ);
        read("$vertexcolor", MATERIAL_VAR_VERTEXCOLOR);
        read("$vertexalpha", MATERIAL_VAR_VERTEXALPHA);
        read("$additive", MATERIAL_VAR_ADDITIVE);
        read("$model", MATERIAL_VAR_MODEL);
        read("$nodraw", MATERIAL_VAR_NO_DRAW);
        read("$decal", MATERIAL_VAR_DECAL);
        SyncLightingFlags();
        if (baseVar && baseVar->IsTexture()) base = dynamic_cast<Texture*>(baseVar->GetTextureValue());
    }
    void RecomputeStateSnapshots() override { Refresh(); }
    void SetShader(const char* type) override
    {
        shader = type ? type : "";
        if (parameters) parameters->SetName(shader.c_str());
        Refresh();
    }
    void SetShaderAndParams(KeyValues* kv) override
    {
        if (!kv) return;
        proxies.reset();
        parameters.reset(kv->MakeCopy());
        shader = parameters->GetName();
        base = nullptr;
        for (auto* var : params) var->SetUndefined();
        for (auto* item = parameters->GetFirstValue(); item; item = item->GetNextValue())
            AddVar(item->GetName())->SetValueAutodetectType(item->GetString());
        baseVar = AddVar("$basetexture");
        if (!AddVar("$alpha")->IsDefined()) Lookup("$alpha")->SetFloatValue(1);
        if (!AddVar("$color")->IsDefined()) Lookup("$color")->SetVecValue(1,1,1);
        Refresh();
    }
    void RefreshPreservingMaterialVars() override { Refresh(); }
    bool GetMaterialVarFlag(MaterialVarFlags_t bit) const override { return (flags & bit) != 0; }
    void SetMaterialVarFlag(MaterialVarFlags_t bit, bool on) override
    {
        if (on) flags |= bit; else flags &= ~unsigned(bit);
        if (bit==MATERIAL_VAR_MODEL) SyncLightingFlags();
        if (auto* var = Lookup("$flags")) var->SetIntValue(flags);
    }
    void AlphaModulate(float alpha) override { modulation[3] = alpha; }
    float GetAlphaModulation() override { return modulation[3]; }
    void ColorModulate(float r, float g, float b) override
    {
        modulation[0] = r; modulation[1] = g; modulation[2] = b;
    }
    void GetColorModulation(float* r, float* g, float* b) override
    {
        *r = modulation[0]; *g = modulation[1]; *b = modulation[2];
    }
    int id = -1, refs = 0;
    const char* GetName() const override { return name.c_str(); }
    const char* GetTextureGroupName() const override { return group.c_str(); }
    const char* GetShaderName() const override { return shader.c_str(); }
    bool IsErrorMaterial() const override { return !parameters || (base && base->IsError()); }
    bool IsPrecached() const override { return base && !base->IsError(); }
    bool HasProxy() const override { return parameters && parameters->FindKey("Proxies"); }
    bool IsTwoSided() override { return GetMaterialVarFlag(MATERIAL_VAR_NOCULL); }
    bool IsVertexLit() override { return ModelDiffuse(); }
    bool InMaterialPage() override { return false; }
    IMaterial* GetMaterialPage() override { return nullptr; } // independent texture, full UV range
    void GetMaterialOffset(float* uv) override { uv[0] = uv[1] = 0.f; }
    void GetMaterialScale(float* uv) override { uv[0] = uv[1] = 1.f; }
    void GetReflectivity(Vector& rgb) override
    {
        if (base) rgb = base->reflectivity;
        else rgb.Init(.5f,.5f,.5f);
    }
    void GetLowResColorSample(float s, float t, float* color) const override
    {
        if (base) base->GetLowResColorSample(s,t,color);
        else std::copy_n(modulation,3,color);
    }
    int GetNumPasses() override { return IsPrecached() ? 1 : 0; }
    int GetMappingWidth() override { return base ? std::max(1,base->GetMappingWidth()) : 1; }
    int GetMappingHeight() override { return base ? std::max(1,base->GetMappingHeight()) : 1; }
    int GetTextureMemoryBytes() override { return base ? base->GetApproximateVidMemBytes() : 0; }
    float Alpha() const
    {
        const auto* v = Lookup("$alpha");
        const float declared = v && v->IsDefined() ? v->GetFloatValue() : 1.f;
        const float alpha = declared * modulation[3];
        return std::isfinite(alpha) ? std::clamp(alpha, 0.f, 1.f) : 1.f;
    }
    void DrawColor(float (&rgba)[4]) const
    {
        float color[3] = {1,1,1};
        const auto* v = Lookup("$color");
        if (v && v->IsDefined() && v->GetType() == MATERIAL_VAR_TYPE_VECTOR && v->VectorSize() >= 3)
            v->GetVecValue(color, 3);
        for (int i = 0; i < 3; ++i)
        {
            const float c = color[i]*modulation[i];
            rgba[i] = std::isfinite(c) ? std::max(0.f, c) : 1.f;
        }
        rgba[3] = Alpha();
    }
    bool IsTranslucent() override
    {
        return IsModulateDecal() || IsProjectedShadow() || GetMaterialVarFlag(MATERIAL_VAR_TRANSLUCENT) ||
            GetMaterialVarFlag(MATERIAL_VAR_ADDITIVE) || Alpha() < 1.f;
    }
    bool IsAlphaTested() override { return GetMaterialVarFlag(MATERIAL_VAR_ALPHATEST); }
    bool GetPropertyFlag(MaterialPropertyTypes_t type) override
    {
        return (type == MATERIAL_PROPERTY_NEEDS_LIGHTMAP && WorldDiffuse()) ||
            (type == MATERIAL_PROPERTY_NEEDS_BUMPED_LIGHTMAPS && BumpedWorld());
    }
    VertexFormat_t GetVertexFormat() const override
    {
        const auto light = WorldDiffuse() ? VERTEX_TEXCOORD_SIZE(1, 2) : 0;
        const bool color = IsProjectedShadow() || (flags & (MATERIAL_VAR_VERTEXCOLOR | MATERIAL_VAR_VERTEXALPHA)) != 0;
        const auto normal = (ModelDiffuse() || IsShadowBuild()) ? VERTEX_NORMAL : 0;
        return VERTEX_POSITION | VERTEX_FORMAT_VERTEX_SHADER | VERTEX_TEXCOORD_SIZE(0, 2) |
            light | normal | (color ? VERTEX_COLOR : 0);
    }
    bool UsesEnvCubemap() override
    {
        return parameters && !_stricmp(parameters->GetString("$envmap", ""), "env_cubemap");
    }
    int GetNumAnimationFrames() override { return 1; }
    int GetEnumerationID() const override { return id; }
    void IncrementReferenceCount() override;
    void DecrementReferenceCount() override { if (refs) --refs; }
};

// Handles are never reassigned within a session. Bound materials and sort
// entries own pins independently of the caller's reference count.
class MaterialLibrary : public UnsupportedIMaterialSystem
{
    friend struct Material;
protected:
    std::map<std::string, Texture> textures;
private:
    std::multimap<std::string, Material> materials;
    std::map<std::string, std::string> aliases;
    std::string TextureKey(const char* name) const
    {
        auto key = AssetKey(name, ".vtf");
        for (size_t i = 0; i <= aliases.size(); ++i)
        {
            auto a = aliases.find(key);
            if (a == aliases.end()) return key;
            key = a->second;
        }
        return {};
    }
    std::vector<Material*> order;
    unsigned streamingPauses = 0;
    struct Request
    {
        std::string name, group;
        IAsyncTextureOperationReceiver* receiver;
        void* args;
        bool complain;
        int flags;
    };
    std::vector<Request> requests;
    Texture missingTexture;
    Material missingMaterial;

    void Erase(Material& mat)
    {
        const auto range = materials.equal_range(mat.name);
        for (auto it=range.first; it!=range.second; ++it)
        {
            if (&it->second != &mat) continue;
            order[mat.id] = nullptr;
            materials.erase(it);
            return;
        }
    }

    MaterialHandle_t NextLive(size_t i) const
    {
        while (i < order.size() && !order[i]) ++i;
        return i < order.size() ? static_cast<MaterialHandle_t>(i) : InvalidMaterial();
    }

protected:
    void PrepareErrorMaterial()
    {
        if (missingMaterial.base) return;
        auto& checker = textures["__native_error"];
        checker.name = "__native_error";
        checker.w = checker.h = 32; checker.levels = 1; checker.bytes = 32*32*4;
        checker.format = IMAGE_FORMAT_RGBA8888;
        checker.handle = api->CreateTexture(32,32,1,checker.format,1,1,0,checker.name.c_str(),"Other textures");
        if (checker.IsError()) return;
        unsigned data[32*32];
        for (int i = 0; i < 32*32; ++i) data[i] = ((i ^ (i/32)) & 16) ? 0xffff00ff : 0xff000000;
        api->ModifyTexture(checker.handle);
        api->TexImage2D(0,0,checker.format,0,32,32,checker.format,false,data);
        missingMaterial.base = &checker;
        missingMaterial.shader = "UnlitGeneric";
        missingMaterial.name = "__error";
    }
    Texture* OptionalTexture(Material& mat, const char* parameter)
    {
        auto* v=mat.Lookup(parameter);
        if (!v || !v->IsDefined()) return nullptr;
        if (v->IsTexture())
        {
            auto* t=dynamic_cast<Texture*>(v->GetTextureValue());
            return t && !t->IsError() ? t : nullptr;
        }
        const char* name=v->GetStringValue();
        if (!name || !*name || !_stricmp(name,"env_cubemap")) return nullptr;
        auto* t=FindTexture(name,mat.group.c_str(),false,0);
        v->SetTextureValue(t);
        return t && !t->IsError() ? t : nullptr;
    }
    void Prepare(Material& mat)
    {
        if (!mat.parameters) return;
        mat.InitVars();
        if (!api) return;
        if (mat.baseVar->IsTexture())
        {
            mat.base = dynamic_cast<Texture*>(mat.baseVar->GetTextureValue());
            if (mat.base) return;
        }
        const char* name = mat.baseVar->GetStringValue();
        if (*name)
        {
            mat.base = FindTexture(name, mat.group.c_str(), false, 0);
            if (!mat.base->IsError()) mat.baseVar->SetTextureValue(mat.base);
            return;
        }
        // Solid-color procedural passes have no file-backed base texture.
        auto& white = textures["__native_white"];
        if (white.IsError())
        {
            white.w = white.h = white.levels = 1;
            white.bytes = 4;
            white.name = "__native_white";
            white.format = IMAGE_FORMAT_RGBA8888;
            white.handle = api->CreateTexture(1,1,1,white.format,1,1,0,white.name.c_str(),"Other textures");
            if (!white.IsError())
            {
                unsigned pixel = 0xffffffff;
                api->ModifyTexture(white.handle);
                api->TexImage2D(0,0,white.format,0,1,1,white.format,false,&pixel);
            }
        }
        mat.base = &white;
    }

    bool Read(const std::string& path, CUtlBuffer& bytes)
    {
        constexpr int maxBytes = 256 * 1024 * 1024;
        if (files)
        {
            // Allocate the buffer in the same module that will destroy it.
            auto handle = files->Open(path.c_str(), "rb", "GAME");
            if (!handle) return false;
            const auto size = files->Size(handle);
            const bool ok = size && size <= maxBytes &&
                files->Read(bytes.AccessForDirectRead(size), size, handle) == static_cast<int>(size);
            files->Close(handle);
            return ok;
        }
        // Standalone probe without an engine filesystem.
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        const auto size = stream.tellg();
        if (size <= 0 || size > maxBytes) return false;
        stream.seekg(0);
        auto* dst = static_cast<char*>(bytes.AccessForDirectRead(static_cast<int>(size)));
        return !!stream.read(dst, size);
    }

    // Merge into a private tree. Two BSP surfaces may override the same
    // parent with different reflection cubemaps.
    static void Patch(KeyValues& base, KeyValues* changes, bool replace)
    {
        if (!changes) return;
        for (auto* item = changes->GetFirstSubKey(); item; item = item->GetNextKey())
        {
            auto* old = base.FindKey(item->GetName());
            if (old && old->GetDataType() == KeyValues::TYPE_NONE &&
                item->GetDataType() == KeyValues::TYPE_NONE)
            {
                Patch(*old, item, replace);
                continue;
            }
            if (replace != (old != nullptr)) continue;
            if (old)
            {
                base.RemoveSubKey(old);
                old->deleteThis();
            }
            base.AddSubKey(item->MakeCopy());
        }
    }

    MaterialKeys Resolve(const std::string& key, std::vector<std::string>& chain)
    {
        if (key.empty() || chain.size() >= 32 ||
            std::find(chain.begin(), chain.end(), key) != chain.end()) return {};
        chain.push_back(key);
        const auto path = "materials/" + key + ".vmt";
        CUtlBuffer bytes(0, 0, CUtlBuffer::TEXT_BUFFER);
        MaterialKeys vmt(new KeyValues("material"));
        if (!Read(path, bytes) || !vmt->LoadFromBuffer(path.c_str(), bytes)) return {};
        if (_stricmp(vmt->GetName(), "patch")) return vmt;
        auto base = Resolve(AssetKey(vmt->GetString("include", ""), ".vmt"), chain);
        if (!base) return {};
        Patch(*base, vmt->FindKey("insert"), false);
        Patch(*base, vmt->FindKey("replace"), true);
        return base;
    }

protected:
    int mipLevel = 0, filterAniso = 1;
    bool filterTrilinear = true;
    void SampleFile(const Texture& t)
    {
        if (!api || !t.fileBacked || t.IsError()) return;
        const bool point = (t.flags & TEXTUREFLAGS_POINTSAMPLE) != 0;
        const bool mip = t.levels > 1 && !(t.flags & TEXTUREFLAGS_NOMIP);
        const bool linear = filterTrilinear || (t.flags & TEXTUREFLAGS_TRILINEAR);
        const auto min = !mip ? (point ? SHADER_TEXFILTERMODE_NEAREST : SHADER_TEXFILTERMODE_LINEAR) :
            point ? SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST :
            filterAniso>1 ? SHADER_TEXFILTERMODE_ANISOTROPIC :
            linear ? SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR : SHADER_TEXFILTERMODE_LINEAR_MIPMAP_NEAREST;
        api->ModifyTexture(t.handle);
        api->TexMinFilter(min);
        api->TexMagFilter(point ? SHADER_TEXFILTERMODE_NEAREST : SHADER_TEXFILTERMODE_LINEAR);
        api->TexLodClamp(mip && !(t.flags & TEXTUREFLAGS_NOLOD) ? std::min(t.levels-1,mipLevel) : 0);
        if (t.flags & TEXTUREFLAGS_CLAMPS) api->TexWrap(SHADER_TEXCOORD_S, SHADER_TEXWRAPMODE_CLAMP);
        if (t.flags & TEXTUREFLAGS_CLAMPT) api->TexWrap(SHADER_TEXCOORD_T, SHADER_TEXWRAPMODE_CLAMP);
    }
    void ApplyFileSampling(const MaterialSystem_Config_t& config)
    {
        const int lod = std::clamp(config.skipMipLevels,0,4);
        const int aniso = std::clamp(config.m_nForceAnisotropicLevel,1,16);
        const bool tri = config.ForceTrilinear();
        if (lod==mipLevel && aniso==filterAniso && tri==filterTrilinear) return;
        if (api && aniso!=filterAniso) api->SetAnisotropicLevel(aniso);
        mipLevel=lod; filterAniso=aniso; filterTrilinear=tri;
        for (auto& it : textures) SampleFile(it.second);
    }
    IShaderAPI* api = nullptr;
    IFileSystem* files = nullptr;
    void ClearAssets()
    {
        for (auto& r : requests) r.receiver->Release();
        requests.clear();
        missingMaterial.base = nullptr;
        // The missing-var sentinel can be written by callers even though its
        // material is not part of the level map. Drop texture owners first.
        if (missingMaterial.missingVar) missingMaterial.missingVar->SetUndefined();
        for (auto& v : missingMaterial.vars) if (v->IsTexture()) v->SetUndefined();
        streamingPauses = 0;
        order.clear();
        aliases.clear();
        materials.clear();
        for (auto& entry : textures)
        {
            auto& t = entry.second;
            t.SetTextureRegenerator(nullptr);
            if (t.depth > 0 && t.depth != t.handle) api->DeleteTexture(t.depth);
            if (!t.IsError()) api->DeleteTexture(t.handle);
        }
        textures.clear();
    }

public:
    // Explicit FindTexture and Bind still load synchronously during level load.
    // Defer speculative precaching from reference changes until the last resume.
    void SuspendTextureStreaming() override
    {
        if (!streamingPauses++) MaterialTrace("SuspendTextureStreaming");
    }
    void ResumeTextureStreaming() override
    {
        if (streamingPauses && !--streamingPauses)
        {
            MaterialTrace("ResumeTextureStreaming");
            CacheUsedMaterials();
        }
    }
    void CacheUsedMaterials() override
    {
        for (auto* mat : order) if (mat && (mat->refs || mat->pins)) Prepare(*mat);
    }
    // A caller-owned filesystem cache is only a speculative prefetch hint.
    // Native FindTexture reads through the normal search paths at the next
    // BeginFrame. Avoid retaining a borrowed cache across a level transition.
    void SetAsyncTextureLoadCache(void*) override { MaterialTrace("AsyncTexturePrefetchHint"); }
    void AsyncFindTexture(const char* name, const char* group, IAsyncTextureOperationReceiver* receiver,
                          void* args, bool complain, int flags) override
    {
        if (!receiver) return;
        receiver->AddRef();
        requests.push_back({name ? name : "",group ? group : "",receiver,args,complain,flags});
        MaterialTrace("AsyncTextureQueued", name);
    }
    void CompleteRequests()
    {
        std::vector<Request> queue;
        queue.swap(requests);
        for (auto& r : queue)
        {
            auto* t = FindTexture(r.name.c_str(),r.group.c_str(),r.complain,r.flags);
            r.receiver->OnAsyncFindComplete(t,r.args);
            r.receiver->Release();
        }
    }
    void ReloadMaterials(const char* filter) override
    {
        MaterialTrace("Reload", filter);
        for (auto& entry : materials)
        {
            auto& mat = entry.second;
            if (filter && *filter && !V_stristr(mat.name.c_str(),filter)) continue;
            if (!mat.procedural)
            {
                std::vector<std::string> chain;
                if (auto kv = Resolve(mat.name, chain)) mat.SetShaderAndParams(kv.get());
            }
            else mat.RefreshPreservingMaterialVars();
            Prepare(mat);
        }
    }
    void UncacheAllMaterials() override
    {
        // The engine calls this while client.dll still owns its proxy code.
        // By ModShutdown even the last bound material's proxy can be invalid.
        // Detach all sets before destructors can re-enter the material cache.
        std::vector<std::shared_ptr<Material::ProxySet>> retired;
        for (auto* mat : order)
        {
            if (!mat) continue;
            if (mat->proxies) retired.push_back(std::move(mat->proxies));
            if (!mat->pins) mat->base = nullptr;
        }
    }
    void CompactMemory() override { order.shrink_to_fit(); }
    void UncacheUnusedMaterials(bool recompute) override
    {
        for (auto* mat : order)
        {
            if (!mat) continue;
            if (!mat->refs && !mat->pins) mat->base = nullptr;
            else if (recompute) mat->RefreshPreservingMaterialVars();
        }
    }
    IMaterial* FindProceduralMaterial(const char* name, const char* group, KeyValues* values) override
    {
        return Procedural(name, group, values, true);
    }
    IMaterial* Procedural(const char* name, const char* group, KeyValues* values, bool findExisting)
    {
        MaterialTrace(findExisting ? "FindProcedural" : "CreateProcedural", name);
        MaterialKeys keys(values);
        const auto key = AssetKey(name, ".vmt");
        if (key.empty()) return &missingMaterial;
        if (findExisting)
        {
            const auto it = materials.find(key);
            if (it != materials.end()) return &it->second;
        }
        if (!keys || order.size() >= InvalidMaterial()) return &missingMaterial;
        // Explicit creation returns an independent object even with a repeated
        // display name. VGUI uses one such instance per texture atlas page.
        auto& mat = materials.emplace(key,Material{})->second;
        mat.library = this;
        mat.procedural = true;
        mat.name = key;
        mat.group = group ? group : "";
        mat.shader = keys->GetName();
        mat.parameters = std::move(keys);
        mat.Refresh();
        mat.id = static_cast<int>(order.size());
        order.push_back(&mat);
        Prepare(mat);
        return &mat;
    }
    IMaterial* CreateMaterial(const char* name, KeyValues* values) override
    {
        auto* mat = Procedural(name, "Other textures", values, false);
        if (!mat->IsErrorMaterial()) mat->IncrementReferenceCount();
        return mat;
    }
    void AddTextureAlias(const char* name, const char* target) override
    {
        auto key = AssetKey(name, ".vtf"), real = AssetKey(target, ".vtf");
        if (!key.empty() && !real.empty() && key != real) aliases[key] = real;
    }
    void RemoveTextureAlias(const char* name) override { aliases.erase(AssetKey(name, ".vtf")); }
    bool IsTextureLoaded(const char* name) const override { return textures.count(TextureKey(name)) != 0; }
    bool IsMaterialLoaded(const char* name) override { return materials.count(AssetKey(name, ".vmt")) != 0; }

    ITexture* CreateProceduralTexture(const char* name, const char* group, int w, int h,
                                      ImageFormat format, int flags) override
    {
        MaterialTrace("ProceduralTexture", name);
        const auto key = AssetKey(name, ".vtf");
        if (!api || key.empty() || w <= 0 || h <= 0 || w > 16384 || h > 16384 ||
            (flags & TEXTUREFLAGS_ENVMAP)) return &missingTexture;
        auto found = textures.find(key);
        if (found != textures.end())
        {
            if (!found->second.IsError()) found->second.IncrementReferenceCount();
            return &found->second;
        }
        Texture t;
        t.owner = api;
        t.name = key;
        t.flags = flags | TEXTUREFLAGS_PROCEDURAL;
        t.w = w; t.h = h; t.format = format;
        t.pixels.reset(CreateVTFTexture());
        if (!t.pixels || !t.pixels->Init(w,h,1,format,t.flags,1,(flags & TEXTUREFLAGS_NOMIP) ? 1 : -1))
            return &missingTexture;
        t.levels = t.pixels->MipCount();
        t.bytes = t.pixels->ComputeTotalSize();
        std::memset(t.pixels->ImageData(), 0, t.bytes);
        t.handle = api->CreateTexture(w,h,1,format,t.levels,1,0,key.c_str(),group);
        if (t.IsError()) return &missingTexture;
        t.Download(nullptr,0);
        // CTextureReference::InitProceduralTexture adopts the caller's
        // initial reference; it does not increment a borrowed pointer.
        t.IncrementReferenceCount();
        return &textures.emplace(key,std::move(t)).first->second;
    }
    Texture* FindTexture(const char* name, const char* group, bool complain, int extra) override
    {
        const auto key = TextureKey(name);
        if (!api || key.empty() || extra) return &missingTexture;
        auto found = textures.find(key);
        if (found != textures.end()) return &found->second;
        CUtlBuffer data;
        std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)> src(CreateVTFTexture(), DestroyVTFTexture);
        if (!src || !Read("materials/" + key + ".vtf", data) || !src->Unserialize(data)
            || src->Depth() != 1 || (src->FaceCount() != 1 && src->FaceCount() < 6) || src->FrameCount() < 1)
        {
            if (complain) std::fprintf(stderr, "Unsupported or missing VTF %s\n", key.c_str());
            return &missingTexture;
        }
        Texture t;
        t.name = key;
        t.w = src->Width();
        t.h = src->Height();
        t.format = src->Format();
        t.fileBacked = true;
        t.flags = src->Flags();
        t.reflectivity = src->Reflectivity();
        t.lowWidth = src->LowResWidth();
        t.lowHeight = src->LowResHeight();
        if (t.lowWidth > 0 && t.lowHeight > 0 && src->LowResImageData())
        {
            t.lowRes.resize(t.lowWidth*t.lowHeight*4);
            if (!ImageLoader::ConvertImageFormat(src->LowResImageData(), src->LowResFormat(),
                t.lowRes.data(), IMAGE_FORMAT_RGBA8888, t.lowWidth, t.lowHeight)) t.lowRes.clear();
        }
        uint32 types[32];
        auto count = src->GetResourceTypes(types,32);
        for (unsigned i = 0; i < std::min(count,32u); ++i)
        {
            if (types[i] == VTF_LEGACY_RSRC_LOW_RES_IMAGE || types[i] == VTF_LEGACY_RSRC_IMAGE) continue;
            size_t bytes = 0;
            auto* p = static_cast<unsigned char*>(src->GetResourceData(types[i],&bytes));
            if (p && bytes) t.resources[types[i]].assign(p,p+bytes);
        }
        t.levels = src->MipCount();
        t.bytes = src->ComputeTotalSize();
        t.handle = api->CreateTexture(t.w, t.h, 1, t.format, t.levels, 1,
                                      t.IsCubeMap() ? TEXTURE_CREATE_CUBEMAP : 0, key.c_str(), group);
        if (t.IsError())
        {
            if (complain) std::fprintf(stderr, "CreateTexture failed for %s (%dx%d format=%d)\n", key.c_str(), t.w, t.h, t.format);
            return &missingTexture;
        }
        api->ModifyTexture(t.handle);
        api->TexImageFromVTF(src.get(), 0);
        if (!api->IsTextureResident(t.handle))
        {
            api->DeleteTexture(t.handle);
            return &missingTexture;
        }
        SampleFile(t);
        return &textures.emplace(key, std::move(t)).first->second;
    }

    IMaterial* FindMaterial(const char* name, const char* group, bool complain, const char*) override
    {
        const auto key = AssetKey(name, ".vmt");
        if (key.empty()) return &missingMaterial;
        auto found = materials.find(key);
        if (found != materials.end())
        {
            Prepare(found->second);
            return &found->second;
        }
        if (order.size() >= InvalidMaterial()) return &missingMaterial;
        std::vector<std::string> chain;
        auto vmt = Resolve(key, chain);
        if (!vmt)
        {
            if (complain) std::fprintf(stderr, "Cannot resolve material %s\n", key.c_str());
            return &missingMaterial;
        }
        Material mat;
        mat.library = this;
        mat.name = key;
        mat.group = group ? group : "";
        mat.shader = vmt->GetName();
        mat.parameters = std::move(vmt);
        mat.Refresh();
        mat.id = static_cast<int>(order.size());
        auto inserted = materials.emplace(key, std::move(mat));
        auto* entry = &inserted->second;
        Prepare(*entry);
        if (entry->IsErrorMaterial()) { materials.erase(inserted); return &missingMaterial; }
        order.push_back(entry);
        return entry;
    }
    IMaterial* FindMaterialEx(const char* name, const char* group, int, bool complain, const char* prefix) override
    {
        return FindMaterial(name, group, complain, prefix);
    }
    MaterialHandle_t InvalidMaterial() const override { return static_cast<MaterialHandle_t>(-1); }
    MaterialHandle_t FirstMaterial() const override { return NextLive(0); }
    MaterialHandle_t NextMaterial(MaterialHandle_t h) const override
    {
        return NextLive(size_t(h) + 1);
    }
    IMaterial* GetMaterial(MaterialHandle_t h) const override { return h < order.size() ? order[h] : nullptr; }
    int GetNumMaterials() const override { return static_cast<int>(materials.size()); }
};

void Material::CallBindProxy(void* data)
{
    if (!library || bindingProxy) return;
    auto* config = parameters ? parameters->FindKey("Proxies") : nullptr;
    auto* factory = library->GetMaterialProxyFactory();
    if (!config || !factory) return;
    // The host may bind this material again from inside a callback. Keep
    // both the material and this invocation's proxy set alive until return.
    Pin();
    bindingProxy = true;
    struct Scope {
        Material& m;
        ~Scope() { m.bindingProxy = false; m.Unpin(); }
    } scope{*this};
    if (!proxies)
    {
        InitVars();
        auto created = std::make_shared<ProxySet>();
        for (auto* kv = config->GetFirstTrueSubKey(); kv; kv = kv->GetNextTrueSubKey())
        {
            OwnedProxy proxy(factory->CreateProxy(kv->GetName()), ReturnProxy{factory});
            if (proxy && proxy->Init(this, kv)) created->instances.emplace_back(std::move(proxy));
        }
        proxies = std::move(created);
    }
    auto active = proxies;
    for (auto& proxy : active->instances)
    {
        if (proxies != active) break;
        proxy->OnBind(data);
    }
}

void Material::IncrementReferenceCount()
{
    pendingDelete = false;
    if (++refs == 1 && !base && library && !library->streamingPauses) library->Prepare(*this);
}

void Material::DeleteIfUnreferenced()
{
    if (refs || !library) return;
    if (pins) pendingDelete = true;
    else library->Erase(*this);
}
}
