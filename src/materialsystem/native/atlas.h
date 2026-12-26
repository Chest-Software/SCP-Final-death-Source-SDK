// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "library.h"

namespace
{
// One sort ID per (material, page). Keep offsets stable until the next map.
class WorldLighting : public MaterialLibrary
{
    static constexpr int side = 512;
    struct Page
    {
        ShaderAPITextureHandle_t handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
        ShaderAPITextureHandle_t directions[3]{INVALID_SHADERAPI_TEXTURE_HANDLE, INVALID_SHADERAPI_TEXTURE_HANDLE, INVALID_SHADERAPI_TEXTURE_HANDLE};
        int x = 0, y = 0, row = 0;
        bool place(int w, int h, int* offset)
        {
            const bool wrap = x + w > side;
            const int nextY = wrap ? y + row : y;
            if (nextY + h > side) return false;
            if (wrap) { x = 0; y = nextY; row = 0; }
            offset[0] = x;
            offset[1] = y;
            x += w;
            row = std::max(row, h);
            return true;
        }
    };
    std::vector<Page> pages;
    // Keep distinct physical storage for the current and recent frames.
    // The returned integer is a page, never a material sort id.
    static constexpr int dynamicCount = 3;
    Page dynamicPages[dynamicCount]{};
    int dynamicSlot = -1, dynamicFrame = 0;
    bool committed = false;
    bool CreatePage(Page& p, const char* name)
    {
        p.handle = api->CreateTexture(side,side,1,IMAGE_FORMAT_RGBA32323232F,1,1,0,name,"Lightmaps");
        if (p.handle == INVALID_SHADERAPI_TEXTURE_HANDLE) return false;
        api->ModifyTexture(p.handle);
        api->TexWrap(SHADER_TEXCOORD_S, SHADER_TEXWRAPMODE_CLAMP);
        api->TexWrap(SHADER_TEXCOORD_T, SHADER_TEXWRAPMODE_CLAMP);
        return true;
    }
    void ReleasePage(Page& p)
    {
        if (p.handle!=INVALID_SHADERAPI_TEXTURE_HANDLE) api->DeleteTexture(p.handle);
        for (auto h:p.directions) if (h!=INVALID_SHADERAPI_TEXTURE_HANDLE) api->DeleteTexture(h);
        p=Page{};
    }
    bool EnsureDirections(Page& p)
    {
        if (p.directions[2]!=INVALID_SHADERAPI_TEXTURE_HANDLE) return true;
        static std::vector<float> clear(side*side*4,0.f); // SDK upload signature takes void*.
        for (auto& h:p.directions)
        {
            if (h!=INVALID_SHADERAPI_TEXTURE_HANDLE) continue;
            Page layer;
            if (!CreatePage(layer,"Directional lightmap")) return false;
            h=layer.handle;
            api->TexImage2D(0,0,IMAGE_FORMAT_RGBA32323232F,0,side,side,IMAGE_FORMAT_RGBA32323232F,false,clear.data());
        }
        return true;
    }
    Page* ResolvePage(int id)
    {
        if (id<0) return nullptr;
        if (size_t(id)<pages.size()) return &pages[id];
        const size_t slot=size_t(id)-pages.size();
        return slot<dynamicCount ? &dynamicPages[slot] : nullptr;
    }
    std::vector<MaterialSystem_SortInfo_t> sorts;
    std::map<IMaterial*, std::map<int,int>> lookup;
    bool allocating = false;

    int Sort(IMaterial* material, int page)
    {
        auto [it, fresh] = lookup[material].emplace(page, static_cast<int>(sorts.size()));
        if (fresh)
        {
            sorts.push_back({material, page});
            if (auto* mat = dynamic_cast<Material*>(material)) mat->Pin();
        }
        return it->second;
    }

protected:
    // Map-local PBR cubemaps are attached to individual BSP faces. Gather
    // nearby captures once per lightmap allocation, never per draw.
    // The D3D11 world pass has slots t7 through t15 available for probes.
    static constexpr int probeCount = 9;
    struct Probe
    {
        float origin[4]{}, center[4]{}, invFade[4]{};
    };
    struct ProbeGroup
    {
        Probe probes[probeCount]{};
        Texture* textures[probeCount]{};
    };
    std::map<Texture*, ProbeGroup> reflections;
    std::map<Texture*, std::vector<Texture*>> materialProbes;
    // Some faces retain the original env_cubemap material even alongside
    // localized patches. Restrict their candidate list to captures from
    // this same base texture on this map. The shader still computes each
    // weight from the surface position, independently of the view.
    Texture* NearbyCapture(Texture* base)
    {
        const auto it = materialProbes.find(base);
        if (it == materialProbes.end()) return nullptr;
        float eye[4]{};
        api->GetWorldSpaceCameraPosition(eye);
        float best = FLT_MAX;
        Texture* nearest = nullptr;
        for (auto* tex : it->second)
        {
            const auto& origin = reflections.at(tex).probes[0].origin;
            float d = 0;
            for (int k = 0; k < 3; ++k)
                d += (origin[k]-eye[k])*(origin[k]-eye[k]);
            if (d < best) { best = d; nearest = tex; }
        }
        return nearest;
    }
    void GatherProbes()
    {
        reflections.clear();
        materialProbes.clear();
        struct Capture
        {
            Probe data;
            float lower[3]{}, upper[3]{};
        };
        std::map<Texture*, Capture> captures;
        for (const auto& entry : lookup)
        {
            auto* mat = dynamic_cast<Material*>(entry.first);
            if (!mat || mat->procedural || _stricmp(mat->GetShaderName(), "PBR")) continue;
            const auto read = [&](const char* key, float* value)
            {
                auto* var = mat->Lookup(key);
                if (!var || var->GetType()!=MATERIAL_VAR_TYPE_VECTOR || var->VectorSize()<3) return false;
                var->GetVecValue(value, 3);
                return std::isfinite(value[0]) && std::isfinite(value[1]) && std::isfinite(value[2]);
            };
            Capture p;
            if (!read("$probeorigin", p.data.origin) || !read("$probemin", p.lower) || !read("$probemax", p.upper)) continue;
            float span = 0;
            bool valid = true;
            for (int k = 0; k < 3; ++k)
            {
                valid &= p.lower[k] < p.data.origin[k] && p.data.origin[k] < p.upper[k];
                const float extent = p.upper[k] - p.lower[k];
                span = std::max(span, extent);
                p.data.center[k] = .5f * (p.lower[k] + p.upper[k]);
                p.data.invFade[k] = 5.f / std::max(1.f, extent);
            }
            if (!valid || !std::isfinite(span) || span < 1) continue;
            auto* tex = OptionalTexture(*mat, "$envmap");
            if (!tex || !tex->fileBacked || !tex->IsCubeMap()) continue;
            p.data.origin[3] = float(tex->levels);
            // Compact radial support plus a soft box boundary in world_ps.
            const float radius = .65f * span;
            p.data.center[3] = 1.f / (radius * radius);
            captures.emplace(tex, p);
            if (mat->base && mat->base->fileBacked)
            {
                auto& list = materialProbes[mat->base];
                if (std::find(list.begin(),list.end(),tex)==list.end()) list.push_back(tex);
            }
        }
        for (auto& [primary, p] : captures)
        {
            std::vector<std::pair<float,Texture*>> neighbors;
            for (auto& [other, q] : captures)
            {
                if (primary == other) continue;
                // An origin-only sort drops large adjacent volumes in dense
                // rooms. Prefer boxes covering our origin, then close centers.
                // BSP face assignments can extend past a capture's bounds.
                float center2 = 0, outside2 = 0, gap2 = 0;
                for (int k = 0; k < 3; ++k)
                {
                    const float delta = q.data.origin[k] - p.data.origin[k];
                    const float outside = std::max({0.f, q.lower[k]-p.data.origin[k], p.data.origin[k]-q.upper[k]});
                    const float gap = std::max({0.f, q.lower[k]-p.upper[k], p.lower[k]-q.upper[k]});
                    center2 += delta * delta;
                    outside2 += outside * outside;
                    gap2 += gap * gap;
                }
                if (center2 == 0 || gap2 > 512.f * 512.f) continue;
                float score = std::sqrt(outside2) + .25f*std::sqrt(center2) + 8.f*std::sqrt(gap2);
                neighbors.emplace_back(score, other);
            }
            const int count = std::min(int(neighbors.size()), probeCount - 1);
            std::partial_sort(neighbors.begin(), neighbors.begin()+count, neighbors.end(), [](const auto& a, const auto& b) {
                return a.first == b.first ? a.second->name < b.second->name : a.first < b.first;
            });
            auto& g = reflections[primary];
            g.probes[0] = p.data;
            g.textures[0] = primary;
            for (int i = 1; i <= count; ++i)
            {
                g.textures[i] = neighbors[i-1].second;
                g.probes[i] = captures.at(g.textures[i]).data;
            }
        }
    }

    void ClearLighting()
    {
        reflections.clear();
        materialProbes.clear();
        for (auto& p : pages) ReleasePage(p);
        pages.clear();
        for (auto& p : dynamicPages) ReleasePage(p);
        dynamicSlot = -1; committed = false;
        lookup.clear();
        for (auto& entry : sorts)
            if (auto* mat = dynamic_cast<Material*>(entry.material)) mat->Unpin();
        sorts.clear();
        allocating = false;
    }

    const ShaderAPITextureHandle_t* LightDirections(int page)
    {
        auto* p=ResolvePage(page);
        return p && p->directions[2]!=INVALID_SHADERAPI_TEXTURE_HANDLE ? p->directions : nullptr;
    }
    ShaderAPITextureHandle_t LightTexture(int page) const
    {
        if (page < 0) return INVALID_SHADERAPI_TEXTURE_HANDLE;
        if (size_t(page)<pages.size()) return pages[page].handle;
        const size_t slot=size_t(page)-pages.size();
        return slot<dynamicCount ? dynamicPages[slot].handle : INVALID_SHADERAPI_TEXTURE_HANDLE;
    }

public:
    void BeginLightmapAllocation() override
    {
        MaterialTrace("BeginLightmapAllocation");
        ClearLighting();
        allocating = true;
    }
    int AllocateLightmap(int w, int h, int* offset, IMaterial* material) override
    {
        if (!api || !allocating || !material || !offset || w <= 0 || h <= 0 || w > side || h > side)
            return -1;
        if (pages.empty() || !pages.back().place(w, h, offset))
        {
            pages.emplace_back();
            pages.back().place(w, h, offset);
        }
        return Sort(material, static_cast<int>(pages.size() - 1));
    }
    int AllocateWhiteLightmap(IMaterial* material) override
    {
        return allocating && material ? Sort(material, MATERIAL_SYSTEM_LIGHTMAP_PAGE_WHITE) : -1;
    }
    void EndLightmapAllocation() override
    {
        if (!allocating) return;
        allocating = false;
        for (auto& p : pages)
        {
            if (!CreatePage(p,"World lightmap")) Unsupported("Create lightmap");
        }
        GatherProbes();
        committed = true;
        MaterialTrace("World", (std::to_string(pages.size()) + " pages, " +
                               std::to_string(sorts.size()) + " sort groups").c_str());
    }
    void ReloadMaterials(const char* filter) override
    {
        MaterialLibrary::ReloadMaterials(filter);
        if (committed) GatherProbes();
    }
    int GetNumSortIDs() override { return static_cast<int>(sorts.size()); }
    void GetSortInfo(MaterialSystem_SortInfo_t* array) override
    {
        if (array) std::copy(sorts.begin(), sorts.end(), array);
    }
    void GetLightmapPageSize(int sortID, int* w, int* h) const override
    {
        // Unlike UpdateLightmap and BindLightmapPage, this public method takes
        // the sort ID returned by AllocateLightmap, not a physical page.
        int size = 0;
        if (sortID >= 0 && size_t(sortID) < sorts.size())
        {
            const int page = sorts[sortID].lightmapPageID;
            if (page == MATERIAL_SYSTEM_LIGHTMAP_PAGE_WHITE)
                size = 1;
            else if (page >= 0 && size_t(page) < pages.size())
                size = side;
        }
        if (w) *w = size;
        if (h) *h = size;
    }
    void ResetMaterialLightmapPageInfo() override
    {
        // There is no separate per-material page hint in this backend. The
        // live sort table and GPU pages must survive until the next level
        // allocation or ModShutdown: world meshes still name these pages.
        MaterialTrace("ResetLightmapMaterialHints");
    }
    int AllocateDynamicLightmap(int size[2], int* offset, int frameID) override
    {
        if (!api || !committed || !size || !offset || size[0]<=0 || size[1]<=0 ||
            size[0]>side || size[1]>side) return -1;
        if (dynamicSlot<0 || frameID!=dynamicFrame)
        {
            dynamicSlot=(dynamicSlot+1)%dynamicCount;
            dynamicFrame=frameID;
            auto& p=dynamicPages[dynamicSlot];
            p.x=p.y=p.row=0;
        }
        auto& p=dynamicPages[dynamicSlot];
        if (p.handle==INVALID_SHADERAPI_TEXTURE_HANDLE && !CreatePage(p,"Dynamic world lightmap")) return -1;
        return p.place(size[0],size[1],offset) ? int(pages.size())+dynamicSlot : -1;
    }
    int updates = 0;
    void BeginUpdateLightmaps() override { updates = 0; }
    void EndUpdateLightmaps() override
    {
        if (updates > 100) MaterialTrace("Uploaded lightmaps",std::to_string(updates).c_str());
    }
    void UpdateLightmap(int page, int size[2], int offset[2], float* rgba, float* a, float* b, float* c) override
    {
        const auto handle = LightTexture(page);
        if (handle == INVALID_SHADERAPI_TEXTURE_HANDLE || !size || !offset || !rgba ||
            size[0] <= 0 || size[1] <= 0 || offset[0] < 0 || offset[1] < 0 ||
            size[0] > side - offset[0] || size[1] > side - offset[1]) return;
        ++updates;
        api->ModifyTexture(handle);
        api->TexSubImage2D(0, 0, offset[0], offset[1], 0, size[0], size[1],
                           IMAGE_FORMAT_RGBA32323232F, size[0] * 16, false, rgba);
        auto* p=ResolvePage(page);
        if (!p) return;
        const size_t count=size_t(size[0])*size[1]*4;
        // Source may pass three identical white planes for a face baked
        // without SURF_BUMPLIGHT. These have no directional information.
        const bool present=a && b && c &&
            (std::memcmp(a,b,count*sizeof(float)) || std::memcmp(a,c,count*sizeof(float)));
        if (present && !EnsureDirections(*p)) return;
        if (p->directions[0]==INVALID_SHADERAPI_TEXTURE_HANDLE) return;
        // A page may mix surfaces with and without directional bake data.
        // Store coverage in layer A's alpha, including when a ring slot is reused.
        std::vector<float> data(count*(present?3:1),0.f);
        if (present)
        {
            // A flat normal gives equal weight to all three bump bases.
            // Preserve the baked RGB energy per luxel before filtering.
            // Our atlas is linear float, so no LDR gamma/overbright encoding.
            for (size_t i=0;i<count;i+=4)
            {
                for (size_t j=i;j<i+3;++j)
                {
                    const float sum=a[j]+b[j]+c[j];
                    const float scale=sum>1e-8f ? 3.f*rgba[j]/sum : 0.f;
                    data[j]         = sum>1e-8f ? a[j]*scale : rgba[j];
                    data[count+j]   = sum>1e-8f ? b[j]*scale : rgba[j];
                    data[2*count+j] = sum>1e-8f ? c[j]*scale : rgba[j];
                }
                data[i+3]=1.f;
            }
        }
        for (int i=0;i<(present?3:1);++i)
        {
            api->ModifyTexture(p->directions[i]);
            api->TexSubImage2D(0,0,offset[0],offset[1],0,size[0],size[1],IMAGE_FORMAT_RGBA32323232F,size[0]*16,false,data.data()+i*count);
        }
    }
};
}
