// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "atlas.h"

namespace
{
class RenderTargets : public WorldLighting, public UnsupportedIMatRenderContext
{
    struct Recipe
    {
        int w, h;
        RenderTargetSizeMode_t size;
        ImageFormat format;
        MaterialRenderTargetDepth_t depth;
        unsigned flags;
    };
    struct View
    {
        Texture* color;
        Texture* depth;
        int x, y, w, h;
    };
    std::map<std::string, Recipe> targets;
    std::vector<View> stack;
    Texture *active = nullptr, *explicitDepth = nullptr;
    ITexture* copies[MAX_FB_TEXTURES]{};
    int overrideW = 0, overrideH = 0;
    unsigned allocationDepth = 0, serial = 0;
    bool forceAllocation = false;

    bool Allocate(Texture& t, const Recipe& r)
    {
        int sw, sh;
        GetRenderTargetFrameBufferDimensions(sw, sh);
        int w = r.w, h = r.h;
        switch (r.size)
        {
        case RT_SIZE_FULL_FRAME_BUFFER:
        case RT_SIZE_FULL_FRAME_BUFFER_ROUNDED_UP: w = sw; h = sh; break;
        case RT_SIZE_HDR: w = std::max(1, sw/4); h = std::max(1, sh/4); break;
        case RT_SIZE_PICMIP:
        case RT_SIZE_DEFAULT: w = std::min(w, sw); h = std::min(h, sh); break;
        default: break;
        }
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
        if (t.w == w && t.h == h && t.renderTarget) return true;
        const bool only = r.depth == MATERIAL_RT_DEPTH_ONLY;
        auto format = only ? api->GetShadowDepthTextureFormat() : api->GetNearestRenderTargetFormat(r.format);
        auto handle = only ? api->CreateDepthTexture(format, w, h, t.name.c_str(), true) :
            api->CreateTexture(w, h, 1, format, 1, 1, TEXTURE_CREATE_RENDERTARGET | TEXTURE_CREATE_SRGB,
                               t.name.c_str(), "RenderTargets");
        if (handle == INVALID_SHADERAPI_TEXTURE_HANDLE) return false;
        ShaderAPITextureHandle_t depth = SHADER_RENDERTARGET_NONE;
        if (only) depth = handle;
        else if (r.depth == MATERIAL_RT_DEPTH_SHARED && w == sw && h == sh)
            depth = SHADER_RENDERTARGET_DEPTHBUFFER;
        else if (r.depth != MATERIAL_RT_DEPTH_NONE)
        {
            depth = api->CreateDepthTexture(format, w, h, t.name.c_str(), false);
            if (depth == INVALID_SHADERAPI_TEXTURE_HANDLE)
            {
                api->DeleteTexture(handle);
                return false;
            }
        }
        if (t.depth > 0 && t.depth != t.handle) api->DeleteTexture(t.depth);
        if (!t.IsError()) api->DeleteTexture(t.handle);
        t.w = w; t.h = h; t.format = format;
        t.depth = depth; t.handle = handle; t.levels = 1;
        t.flags = r.flags | TEXTUREFLAGS_RENDERTARGET;
        t.renderTarget = true; t.depthOnly = only;
        if (!only)
        {
            api->ModifyTexture(handle);
            if (r.flags & TEXTUREFLAGS_CLAMPS) api->TexWrap(SHADER_TEXCOORD_S, SHADER_TEXWRAPMODE_CLAMP);
            if (r.flags & TEXTUREFLAGS_CLAMPT) api->TexWrap(SHADER_TEXCOORD_T, SHADER_TEXWRAPMODE_CLAMP);
        }
        return true;
    }

    void Select(ITexture* target, ITexture* z)
    {
        auto* color = dynamic_cast<Texture*>(target);
        auto* depth = dynamic_cast<Texture*>(z);
        if ((target && (!color || !color->renderTarget)) || (z && (!depth || !depth->depthOnly)))
            Unsupported("Invalid render target");
        active = color;
        explicitDepth = depth;
        ShaderAPITextureHandle_t c = SHADER_RENDERTARGET_BACKBUFFER;
        ShaderAPITextureHandle_t d = SHADER_RENDERTARGET_DEPTHBUFFER;
        if (color)
        {
            c = color->depthOnly ? SHADER_RENDERTARGET_NONE : color->handle;
            d = color->depth;
        }
        api->SetRenderTarget(c, depth ? depth->handle : d);
    }

protected:
    bool TargetsIdle() const { return !active && !explicitDepth && stack.empty(); }
    void ResetTargets()
    {
        if (api && !TargetsIdle()) Select(nullptr, nullptr);
        stack.clear();
        std::fill_n(copies, MAX_FB_TEXTURES, nullptr);
        targets.clear();
        overrideW = overrideH = 0;
        allocationDepth = serial = 0;
        forceAllocation = false;
    }
    void ResizeTargets()
    {
        for (auto& pair : targets)
            if (!Allocate(textures.at(pair.first), pair.second)) Unsupported("Resize render target");
    }

public:
    void SetFrameBufferCopyTexture(ITexture* t, int index) override
    {
        if (index >= 0 && index < MAX_FB_TEXTURES) copies[index] = t;
    }
    ITexture* GetFrameBufferCopyTexture(int index) override
    {
        return index >= 0 && index < MAX_FB_TEXTURES ? copies[index] : nullptr;
    }
    void BeginRenderTargetAllocation() override { ++allocationDepth; }
    void EndRenderTargetAllocation() override
    {
        if (allocationDepth && !--allocationDepth && !forceAllocation) CacheUsedMaterials();
    }
    void OverrideRenderTargetAllocation(bool enable) override { forceAllocation = enable; }
    void SetRenderTargetFrameBufferSizeOverrides(int w, int h) override { overrideW = w; overrideH = h; }
    void GetRenderTargetFrameBufferDimensions(int& w, int& h) override
    {
        GetBackBufferDimensions(w, h);
        if (overrideW > 0) w = overrideW;
        if (overrideH > 0) h = overrideH;
    }
    ITexture* CreateNamedRenderTargetTextureEx2(const char* name, int w, int h, RenderTargetSizeMode_t mode,
        ImageFormat fmt, MaterialRenderTargetDepth_t depth, unsigned flags, unsigned) override
    {
        if (!api) return nullptr;
        auto key = name && *name ? AssetKey(name, ".vtf") : "__native_rt" + std::to_string(++serial);
        if (key.empty()) return nullptr;
        auto [it, fresh] = textures.try_emplace(key);
        auto& target = it->second;
        if (!fresh) return target.renderTarget ? &target : nullptr;
        MaterialTrace("Target", key.c_str());
        target.name = key;
        Recipe recipe{w, h, mode, fmt, depth, flags};
        if (!Allocate(target, recipe))
        {
            MaterialTrace("TargetFailed", key.c_str());
            textures.erase(it);
            return nullptr;
        }
        targets.emplace(key, recipe);
        return &target;
    }
    ITexture* CreateNamedRenderTargetTextureEx(const char* name, int w, int h, RenderTargetSizeMode_t mode,
        ImageFormat fmt, MaterialRenderTargetDepth_t depth, unsigned flags, unsigned options) override
    {
        auto* target=CreateNamedRenderTargetTextureEx2(name,w,h,mode,fmt,depth,flags,options);
        if (target) target->IncrementReferenceCount(); // legacy Ex result is an owned reference
        return target;
    }
    ITexture* CreateNamedRenderTargetTexture(const char* name, int w, int h, RenderTargetSizeMode_t mode,
        ImageFormat fmt, MaterialRenderTargetDepth_t depth, bool clamp, bool mip) override
    {
        return CreateNamedRenderTargetTextureEx(name,w,h,mode,fmt,depth,
            clamp ? TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT : 0, mip ? CREATERENDERTARGETFLAGS_AUTOMIPMAP : 0);
    }
    ITexture* CreateRenderTargetTexture(int w, int h, RenderTargetSizeMode_t mode, ImageFormat fmt,
                                        MaterialRenderTargetDepth_t depth) override
    {
        return CreateNamedRenderTargetTexture(nullptr,w,h,mode,fmt,depth,true,false);
    }
    void SetRenderTarget(ITexture* target) override { Select(target, nullptr); }
    ITexture* GetRenderTarget() override { return active; }
    void GetRenderTargetDimensions(int& w, int& h) const override
    {
        if (active) { w = active->w; h = active->h; }
        else GetBackBufferDimensions(w, h);
    }
    void PushRenderTargetAndViewport() override
    {
        View view{active, explicitDepth};
        GetViewport(view.x, view.y, view.w, view.h);
        stack.push_back(view);
    }
    void PushRenderTargetAndViewport(ITexture* t, ITexture* depth, int x, int y, int w, int h) override
    {
        PushRenderTargetAndViewport();
        Select(t, depth);
        Viewport(x,y,w,h);
    }
    void PushRenderTargetAndViewport(ITexture* t, int x, int y, int w, int h) override
    {
        PushRenderTargetAndViewport(t, nullptr, x,y,w,h);
    }
    void PushRenderTargetAndViewport(ITexture* t) override
    {
        PushRenderTargetAndViewport();
        Select(t, nullptr);
        int w, h;
        GetRenderTargetDimensions(w,h);
        Viewport(0,0,w,h);
    }
    void PopRenderTargetAndViewport() override
    {
        if (stack.empty()) Unsupported("Render target stack underflow");
        auto last = stack.back();
        stack.pop_back();
        Select(last.color, last.depth);
        Viewport(last.x,last.y,last.w,last.h);
    }
};
}
