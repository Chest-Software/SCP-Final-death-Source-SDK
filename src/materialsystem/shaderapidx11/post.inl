// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include <vector>
#include "post_bytecode.inc"
namespace scp::dx11 {
static double PostTime() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void PostTrace(const char *event,UINT frame,double value=0) {
    static const char *path=std::getenv("SCP_POST_LOG");
    static FILE *file=path?std::fopen(path,"a"):nullptr;
    if(file) {
        std::fprintf(file,"%.6f %s %u %.6f\n",PostTime(),event,frame,value);
        if(frame%60==0) std::fflush(file);
    }
}
#include "reflex.inl"
bool ScreenFX::Image::Init(ID3D11Device *d,UINT w,UINT h) {
    D3D11_TEXTURE2D_DESC t{};
    t.Width=w; t.Height=h; t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    return SUCCEEDED(d->CreateTexture2D(&t,nullptr,&tex)) &&
        SUCCEEDED(d->CreateShaderResourceView(tex.Get(),nullptr,&view));
}
bool ScreenFX::InitPost() {
    UINT w=device.Width(),h=device.Height();
    if(post.ctx && w==post.width && h==post.height) return true;
    post={}; fg={};
    auto *d=device.GetDevice();
    if(!d || !w || !h || d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0) return false;
    Post p;
    p.width=w; p.height=h;
    D3D11_BUFFER_DESC b{};
    b.ByteWidth=16; b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SAMPLER_DESC s{};
    s.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxAnisotropy=1; s.ComparisonFunc=D3D11_COMPARISON_NEVER;
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0]={TRUE,D3D11_BLEND_ONE,D3D11_BLEND_ONE,D3D11_BLEND_OP_ADD,
        D3D11_BLEND_ZERO,D3D11_BLEND_ONE,D3D11_BLEND_OP_ADD,7};
    if(FAILED(d->CreateDeferredContext(0,&p.ctx)) ||
       FAILED(d->CreateVertexShader(fxVS,sizeof(fxVS),nullptr,&p.vs)) ||
       FAILED(d->CreatePixelShader(fxExtract,sizeof(fxExtract),nullptr,&p.extract)) ||
       FAILED(d->CreatePixelShader(fxTent,sizeof(fxTent),nullptr,&p.tent)) ||
       FAILED(d->CreateBuffer(&b,nullptr,&p.params)) ||
       FAILED(d->CreateSamplerState(&s,&p.sample)) ||
       FAILED(d->CreateBlendState(&blend,&p.add))) return false;
    post=std::move(p);
    return true;
}
void ScreenFX::Quad(ID3D11PixelShader *shader,ID3D11RenderTargetView *target,UINT w,UINT h) {
    auto *c=post.ctx.Get();
    D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
    c->RSSetViewports(1,&vp);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(post.vs.Get(),nullptr,0);
    c->PSSetShader(shader,nullptr,0);
    c->PSSetConstantBuffers(1,1,post.params.GetAddressOf());
    c->PSSetSamplers(1,1,post.sample.GetAddressOf());
    c->OMSetRenderTargets(1,&target,nullptr);
    if(device.stats.enabled) ++device.stats.draws;
    c->Draw(3,0);
    c->OMSetRenderTargets(0,nullptr,nullptr);
}
bool ScreenFX::SubmitPost() {
    Ptr<ID3D11CommandList> list;
    if(FAILED(post.ctx->FinishCommandList(FALSE,&list))) return false;
    device.GetContext()->ExecuteCommandList(list.Get(),TRUE);
    return true;
}
// Extract clamps its reads to the viewport and Grade loads the current pixel.
static void CopyPostScene(ID3D11DeviceContext *ctx,ID3D11Texture2D *dst,ID3D11Texture2D *src,
                          UINT w,UINT h,UINT fullW,UINT fullH) {
    if(w==fullW && h==fullH) {
        ctx->CopyResource(dst,src);
        return;
    }
    const D3D11_BOX box{0,0,0,w,h,1};
    ctx->CopySubresourceRegion(dst,0,0,0,0,src,0,&box);
}
void ScreenFX::Bloom(int width,int height,float strength,float exposure) {
    if(color!=SHADER_RENDERTARGET_BACKBUFFER || !InitPost() || width<32 || height<32 ||
       UINT(width)>post.width || UINT(height)>post.height) return;
    auto *d=device.GetDevice();
    if(!post.scene.view && !post.scene.Init(d,post.width,post.height)) return;
    UINT w=width,h=height;
    if(post.bw!=w || post.bh!=h) {
        post.bw=0;
        for(UINT i=0;i<5;i++) {
            post.level[i]={};
            if(!post.level[i].Create(d,w>>(i+1),h>>(i+1),DXGI_FORMAT_R11G11B10_FLOAT)) return;
        }
        post.bw=w; post.bh=h;
    }
    device.ResolveScene(true);
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(color,&back))) return;
    auto *c=post.ctx.Get();
    auto *hdr=device.BloomSource();
    c->PSSetShaderResources(17,1,&hdr);
    CopyPostScene(c,post.scene.tex.Get(),back.Get(),w,h,post.width,post.height);
    auto pass=[&](int level,int source,float scale) {
        UINT x=w>>level,y=h>>level;
        float params[]={float(source<0?w:x),float(source<0?h:y),scale,exposure};
        c->UpdateSubresource(post.params.Get(),0,nullptr,params,0,0);
        auto *input=source<0?post.scene.view.Get():post.level[source].in.Get();
        c->PSSetShaderResources(13,1,&input);
        Quad(source<0?post.extract.Get():post.tent.Get(),
             level?post.level[level-1].out.Get():device.SceneSRGB(),x,y);
    };
    for(int i=1;i<=5;i++) pass(i,i-2,1);
    c->OMSetBlendState(post.add.Get(),nullptr,~0u);
    for(int i=4;i>0;i--) pass(i,i,.64f);
    pass(0,0,std::min(2.f,strength)*.14f);
    if(activeTimer && activeTimer->verbose) Stamp(ScpBloomPass,device.GetContext());
    bool submitted=SubmitPost();
    if(activeTimer && activeTimer->verbose) Stamp(-ScpBloomPass,device.GetContext());
    if(submitted) PostTrace(hdr?"hdr":"bloom",frame,strength);
}
// Display-referred .cube, R varies fastest. Only unit input domains are supported.
static UINT LoadCube(ID3D11Device *d,const char *path,ID3D11ShaderResourceView **out) {
    FILE *file=std::fopen(path,"rb");
    if(!file) return 0;
    struct Close { FILE *f; ~Close(){ std::fclose(f); } } close{file};
    struct RGB { float r,g,b,a; };
    std::vector<RGB> values;
    UINT n=0;
    char line[1024];
    for(UINT lines=0;std::fgets(line,sizeof(line),file);++lines) {
        if(lines>270000 || (!std::strchr(line,'\n') && !std::feof(file))) return 0;
        if(auto *comment=std::strchr(line,'#')) *comment=0;
        char key[64],extra;
        if(std::sscanf(line,"%63s",key)!=1 || !std::strcmp(key,"TITLE")) continue;
        if(!std::strcmp(key,"LUT_3D_SIZE")) {
            if(n || std::sscanf(line,"%*s %u %c",&n,&extra)!=1 || n<2 || n>64) return 0;
            values.reserve(n*n*n);
            continue;
        }
        RGB v{0,0,0,1};
        if(!std::strcmp(key,"DOMAIN_MIN") || !std::strcmp(key,"DOMAIN_MAX")) {
            float expected=!std::strcmp(key,"DOMAIN_MAX")?1.f:0.f;
            if(std::sscanf(line,"%*s %f %f %f %c",&v.r,&v.g,&v.b,&extra)!=3 ||
               v.r!=expected || v.g!=expected || v.b!=expected) return 0;
            continue;
        }
        if(values.size()>=n*n*n || std::sscanf(line,"%f %f %f %c",&v.r,&v.g,&v.b,&extra)!=3 ||
           !std::isfinite(v.r) || !std::isfinite(v.g) || !std::isfinite(v.b)) return 0;
        values.push_back(v);
    }
    if(!n || values.size()!=n*n*n || std::ferror(file)) return 0;
    D3D11_TEXTURE3D_DESC t{};
    t.Width=t.Height=t.Depth=n; t.MipLevels=1; t.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
    t.Usage=D3D11_USAGE_IMMUTABLE; t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{values.data(),UINT(n*sizeof(RGB)),UINT(n*n*sizeof(RGB))};
    Microsoft::WRL::ComPtr<ID3D11Texture3D> tex;
    return SUCCEEDED(d->CreateTexture3D(&t,&init,&tex)) &&
        SUCCEEDED(d->CreateShaderResourceView(tex.Get(),nullptr,out))?n:0;
}
// One immutable tile for scene sampling and optional SDR dithering. Keep
// its lifetime independent of both the viewport and the grading pipeline.
ID3D11ShaderResourceView* ScreenFX::NoiseTile() {
    if(!noiseTile) {
        auto *d=device.GetDevice();
        static constexpr BYTE tile[]={
#include "blue64.inc"
        };
        static_assert(sizeof(tile)==64*64);
        D3D11_TEXTURE2D_DESC t{};
        t.Width=t.Height=64; t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
        t.Usage=D3D11_USAGE_IMMUTABLE; t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        t.Format=DXGI_FORMAT_R8_UNORM;
        D3D11_SUBRESOURCE_DATA init{tile,64,0};
        Ptr<ID3D11Texture2D> tex;
        if(SUCCEEDED(d->CreateTexture2D(&t,&init,&tex)))
            d->CreateShaderResourceView(tex.Get(),nullptr,&noiseTile);
    }
    return noiseTile.Get();
}
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
static ConVar glossySSR("r_scp_reflections","1.35",FCVAR_ARCHIVE,
    "Screen-space highlights on world materials (requires r_hdr, r_aces and GTAO)",true,0,true,3);
static ConVar adaptiveLight("r_adaptive_light","1",FCVAR_ARCHIVE|FCVAR_MATERIAL_SYSTEM_THREAD,
    "When r_aces > 0 use photographic mapping (1) or the original ACES fit (0)");
bool ScreenFX::InitMeter() {
    if(post.evOut) return true;
// ---> Chest-Software
    auto *d=device.GetDevice();
    D3D11_TEXTURE2D_DESC t{};
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    t.Width=32; t.Height=17; t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R32_FLOAT;
    // ---> Chest-Software
    t.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    Ptr<ID3D11Texture2D> tex;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const float zero[32*17]{};
    D3D11_SUBRESOURCE_DATA initial{zero,32*sizeof(float),0};
    return SUCCEEDED(d->CreateComputeShader(fxMeter,sizeof(fxMeter),nullptr,post.meter.ReleaseAndGetAddressOf())) &&
        SUCCEEDED(d->CreateTexture2D(&t,&initial,&tex)) &&
        SUCCEEDED(d->CreateShaderResourceView(tex.Get(),nullptr,post.ev.ReleaseAndGetAddressOf())) &&
        SUCCEEDED(d->CreateUnorderedAccessView(tex.Get(),nullptr,&post.evOut));
}
    // ---> Chest-Software
void ScreenFX::VHS(int w,int h,float seconds,float amount) {
    if(amount<=0 || color!=SHADER_RENDERTARGET_BACKBUFFER || !InitPost() ||
       w<64 || h<64 || UINT(w)>post.width || UINT(h)>post.height) return;
    auto *d=device.GetDevice();
    if(!post.vhs && FAILED(d->CreatePixelShader(fxVHS,sizeof(fxVHS),nullptr,&post.vhs))) return;
    if(!post.scene.view && !post.scene.Init(d,post.width,post.height)) return;
    device.ResolveScene(true);
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(color,&back))) return;
    auto *c=post.ctx.Get();
    CopyPostScene(c,post.scene.tex.Get(),back.Get(),w,h,post.width,post.height);
    const float params[]={float(w),float(h),seconds,amount};
    c->UpdateSubresource(post.params.Get(),0,nullptr,params,0,0);
    c->PSSetShaderResources(13,1,post.scene.view.GetAddressOf());
    Quad(post.vhs.Get(),device.GetBackBufferView(),w,h);
    SubmitPost();
}

void ScreenFX::Grade(ScpGrade g) {
    if(color!=SHADER_RENDERTARGET_BACKBUFFER || !InitPost() || g.width<1 || g.height<1 ||
       UINT(g.width)>post.width || UINT(g.height)>post.height) return;
    auto *d=device.GetDevice();
    if(!post.grade && FAILED(d->CreatePixelShader(fxGrade,sizeof(fxGrade),nullptr,&post.grade))) return;
    if(!post.scene.view && !post.scene.Init(d,post.width,post.height)) return;
    device.ResolveScene(true);
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(color,&back))) return;
    auto *c=post.ctx.Get();
    auto *hdr=g.aces>0?device.BloomSource():nullptr;
    auto *tile=g.dither?NoiseTile():nullptr;
    c->PSSetShaderResources(18,1,&tile);
    g.path[sizeof(g.path)-1]=0;
    if(std::strcmp(post.path,g.path)) {
        std::strcpy(post.path,g.path);
        post.lut.Reset();
        post.side=*g.path?LoadCube(d,g.path,&post.lut):0;
        if(*g.path && !post.side) OutputDebugStringA("Cold Source: unavailable or invalid 3D LUT\n");
    }
    c->PSSetShaderResources(19,1,post.lut.GetAddressOf());
    float params[]={float(post.side),post.side?g.mix:0,std::abs(g.aces),tile?g.dither:0};
    CopyPostScene(c,post.scene.tex.Get(),back.Get(),g.width,g.height,post.width,post.height);
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Keep the public ScpGrade ABI unchanged. Its sign still controls MRT
    // recovery. Only the private shader constant selects the mapping curve.
    // Match the legacy ACES curve when the game's switch is off.
    auto *dynamicMode=g_pCVar?g_pCVar->FindVar("r_scp_dynamic_light"):nullptr;
    auto *preview=g_pCVar?g_pCVar->FindVar("scp_light_preview"):nullptr;
    const bool photo=g.aces!=0 && adaptiveLight.GetBool() && (!dynamicMode || dynamicMode->GetBool() || (preview && preview->GetBool()));
    auto *automatic=photo && g_pCVar ? g_pCVar->FindVar("r_auto_exposure") : nullptr;
    const bool measure=photo && (!automatic || automatic->GetBool()) && InitMeter();
    if(photo) params[2]=-params[2];
    bool geometry=valid && last==frame && r.ao && r.width==UINT(g.width) && r.height==UINT(g.height)
        && !data.frame.modes[2] && !data.frame.modes[3];
    if(geometry) {
        const UINT index=r.temporal?(frame&1):0;
        ID3D11ShaderResourceView *views[]={r.depth[index].in.Get(),r.normal.in.Get(),r.filtered[index].in.Get()};
        c->PSSetConstantBuffers(0,1,gpu.constants.GetAddressOf());
        c->PSSetShaderResources(2,3,views);
    }
    // Request next frame's optional material target even while the current
    // frame is warming up. No map-specific bindings or CPU readback.
    const float gain=glossySSR.GetFloat();
    // SSR uses the material mask and depth with either tone curve.
    auto *gloss=g.aces>0 && gain>0 ? device.GlossSource() : nullptr;
    if(geometry && (gloss || (photo && device.lightGrid))) {
        c->PSSetConstantBuffers(3,1,device.lightGrid.GetAddressOf());
        if(!post.reflectScene)
            d->CreatePixelShader(fxTraceGloss,sizeof(fxTraceGloss),nullptr,&post.reflectScene);
        if(!post.reflected.in) {
            Target target;
            if(target.Create(d,(post.width+1)/2,(post.height+1)/2,DXGI_FORMAT_R16G16B16A16_FLOAT))
                post.reflected=std::move(target);
        }
        if(post.reflectScene && post.reflected.in) {
            float args[]={float(g.width),float(g.height),gloss?gain:0,0};
            c->UpdateSubresource(post.params.Get(),0,nullptr,args,0,0);
    // ---> Chest-Software
            c->PSSetShaderResources(13,1,post.scene.view.GetAddressOf());
            c->PSSetShaderResources(17,1,&hdr);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            c->PSSetShaderResources(21,1,&gloss);
            Quad(post.reflectScene.Get(),post.reflected.out.Get(),(g.width+1)/2,(g.height+1)/2);
            c->PSSetShaderResources(22,1,post.reflected.in.GetAddressOf());
        }
    }
    double now=0;
    if(measure) {
        now=PostTime();
        double delta=now-post.meteredAt;
        bool reset=!post.meteredAt || frame-post.meteredFrame>1 || delta>.5;
        float meterParams[]={float(g.width),float(g.height),reset?-1.f:float(std::min(delta,.1)),geometry?1.f:0.f};
        c->UpdateSubresource(post.params.Get(),0,nullptr,meterParams,0,0);
        c->CSSetConstantBuffers(1,1,post.params.GetAddressOf());
        c->CSSetShaderResources(13,1,post.scene.view.GetAddressOf());
        c->CSSetShaderResources(17,1,&hdr);
        c->CSSetUnorderedAccessViews(1,1,post.evOut.GetAddressOf(),nullptr);
        c->CSSetShader(post.meter.Get(),nullptr,0);
        c->Dispatch(1,1,1);
            // ---> Chest-Software
        ID3D11UnorderedAccessView *none=nullptr;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        c->CSSetUnorderedAccessViews(1,1,&none,nullptr);
        c->PSSetShaderResources(20,1,post.ev.GetAddressOf());
    }
        // ---> Chest-Software
    c->UpdateSubresource(post.params.Get(),0,nullptr,params,0,0);
    c->PSSetShaderResources(13,1,post.scene.view.GetAddressOf());
    c->PSSetShaderResources(17,1,&hdr);
    Quad(post.grade.Get(),device.GetBackBufferView(),g.width,g.height);
    if(activeTimer && activeTimer->verbose) Stamp(ScpTone,device.GetContext());
    bool submitted=SubmitPost();
    if(activeTimer && activeTimer->verbose) Stamp(-ScpTone,device.GetContext());
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    post.meteredAt=submitted?now:0;
    post.meteredFrame=frame;
    // ---> Chest-Software
    if(submitted) PostTrace("grade",frame,g.aces);
}
static ConVar fluxAI("r_flux_ai","0",FCVAR_ARCHIVE|FCVAR_MATERIAL_SYSTEM_THREAD,"Flux neural reconstruction instead of FSR1");
static ConVar fluxSharp("r_flux_sharp","10",FCVAR_ARCHIVE|FCVAR_MATERIAL_SYSTEM_THREAD,"Flux sharpness percent",true,0,true,100);
static ConVar fluxQuality("r_flux_quality","0",FCVAR_ARCHIVE|FCVAR_MATERIAL_SYSTEM_THREAD,"Flux 0 fast, 1 balanced, 2 quality",true,0,true,2);
bool ScreenFX::NeuralScale(UINT x,UINT y){
    if(!fluxAI.GetBool()||!x||!y||x>=device.Width()||y>=device.Height())return false;
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(SHADER_RENDERTARGET_BACKBUFFER,&back,true))||
       !fluxScale.init(device.GetDevice(),x,y,device.Width(),device.Height()))return false;
    device.ResolveScene(true);
    D3D11_BOX box{0,0,0,x,y,1};
    fluxScale.ctx->CopySubresourceRegion(fluxScale.b.tex.Get(),0,0,0,0,back.Get(),0,&box);
    fluxScale.mode=fluxQuality.GetInt(); fluxScale.sharp=fluxSharp.GetInt();
    bool ok=fluxScale.submit(device.GetContext(),back.Get(),4,false,true);
    if(ok)PostTrace("fluxSR",frame,x);
    return ok;
}
bool ScreenFX::InitGeneration() {
    if(fg.flow) return true;
    auto *d=device.GetDevice();
    Generation g;
    UINT w=post.width,h=post.height;
    D3D11_TEXTURE2D_DESC t{};
    t.Width=(w+7)/8; t.Height=(h+7)/8;
    t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    t.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    Ptr<ID3D11Texture2D> field;
    if(FAILED(d->CreateComputeShader(fxFlow,sizeof(fxFlow),nullptr,&g.flow)) ||
       FAILED(d->CreatePixelShader(fxMid,sizeof(fxMid),nullptr,&g.mid)) ||
       FAILED(d->CreateTexture2D(&t,nullptr,&field)) ||
       FAILED(d->CreateShaderResourceView(field.Get(),nullptr,&g.motion)) ||
       FAILED(d->CreateUnorderedAccessView(field.Get(),nullptr,&g.out)) ||
       !g.world[0].Init(d,w,h) || !g.world[1].Init(d,w,h) || !g.complete.Init(d,w,h)) return false;
    fg=std::move(g);
    return true;
}
void ScreenFX::BeforeHUD() {
    if(!valid || last!=frame || color!=SHADER_RENDERTARGET_BACKBUFFER ||
       !InitPost() || !InitGeneration()) return;
    device.ResolveScene(true);
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(color,&back))) return;
    float distance=0,cosine=0;
    for(int i=0;i<3;i++) {
        float delta=data.frame.camera[i]-fg.eye[i];
        fg.eye[i]=data.frame.camera[i];
        distance+=delta*delta;
        cosine+=data.frame.clip[12+i]*data.previous[12+i];
    }
    fg.turn=cosine;
    fg.canUse=fg.captured+1==frame && r.temporal && r.depth[1].in && data.state[1] && distance<128*128 && cosine>.94f;
    device.GetContext()->CopyResource(fg.world[frame&1].tex.Get(),back.Get());
    fg.pending=true;
    fg.captured=frame;
    PostTrace("world",frame,cosine);
}
// Optional validation only. Queue one moving real/interpolated pair and
// poll on later frames. Never stall the GPU or read back in normal gameplay.
void ScreenFX::CheckPair(ID3D11Texture2D *back) {
    static const char *path=std::getenv("SCP_POST_PAIR");
    if(!path || fg.checked) return;
    auto *c=device.GetContext();
    if(!fg.check[0]) {
        if(fg.turn>.99995f) return;
        D3D11_TEXTURE2D_DESC t{};
        back->GetDesc(&t);
        t.Usage=D3D11_USAGE_STAGING; t.BindFlags=t.MiscFlags=0;
        t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        for(auto &tex:fg.check) if(FAILED(device.GetDevice()->CreateTexture2D(&t,nullptr,&tex))) {
            fg.checked=true;
            return;
        }
        c->CopyResource(fg.check[0].Get(),back);
        c->CopyResource(fg.check[1].Get(),fg.complete.tex.Get());
        PostTrace("pair",frame,fg.turn);
        return;
    }
    D3D11_MAPPED_SUBRESOURCE mapped[2]{};
    for(int i=1;i>=0;i--) {
        if(c->Map(fg.check[i].Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped[i])!=S_OK) {
            if(i==0) c->Unmap(fg.check[1].Get(),0);
            return;
        }
    }
    if(auto *file=std::fopen(path,"wb")) {
        for(auto &m:mapped) for(UINT y=0;y<post.height;y++)
            std::fwrite(static_cast<BYTE*>(m.pData)+y*m.RowPitch,4,post.width,file);
        std::fclose(file);
    }
    for(auto &tex:fg.check) { c->Unmap(tex.Get(),0); tex.Reset(); }
    fg.checked=true;
}
void ScreenFX::Interpolate(bool vsync) {
    UINT displayed=0;
    static const bool profile=std::getenv("SCP_POST_LOG")!=nullptr;
    if(profile) {
        PostTrace("render",frame,device.DisplayCount(displayed)?double(displayed):-1);
    }
    if(!fg.pending || fg.captured!=frame) { if(fg.flow) fg={}; return; }
    fg.pending=false;
    double start=PostTime(),dt=start-fg.time;
    fg.time=start;
    auto* option=g_pCVar?g_pCVar->FindVar("r_framegen"):nullptr;
    int multiple=option?option->GetInt():1;
    if(!fg.canUse || dt>(multiple==4?.15:.075) || dt<.002 || !device.CanInterpolate() ||
       device.Width()!=post.width || device.Height()!=post.height) return;
    Ptr<ID3D11Texture2D> back;
    if(FAILED(device.GetColorResource(SHADER_RENDERTARGET_BACKBUFFER,&back))) return;
    auto *c=post.ctx.Get();
    UINT i=frame&1,w=post.width,h=post.height;
    if((multiple==2||multiple==4)&&fluxFrames.init(device.GetDevice(),w,h,w,h,true)){
        auto& net=fluxFrames;
        net.mode=fluxQuality.GetInt();
        auto* immediate=device.GetContext();
        net.ctx->CopyResource(net.a.tex.Get(),fg.world[1-i].tex.Get());
        net.ctx->CopyResource(net.b.tex.Get(),fg.world[i].tex.Get());
        net.ctx->CopyResource(net.hud.tex.Get(),back.Get());
        for(int n=1;n<multiple;n++){
            if(!net.submit(immediate,back.Get(),4*n/multiple,n==1,false)){
                if(n>1)immediate->CopyResource(back.Get(),net.hud.tex.Get());
                fg.time=0;return;
            }
            if(n==1&&activeTimer){Stamp(-ScpFrameGPU,immediate);activeTimer->closed=true;}
            HRESULT status=device.Present(vsync);
            PostTrace("fluxPhase",frame,double(n)/multiple);
            if(status!=S_OK){fg.time=0;break;}
            if(!vsync){
                double left=std::min(.033,dt)*n/multiple-(PostTime()-start);
                if(left>.001)Sleep(DWORD(left*1000));
            }
        }
        immediate->CopyResource(back.Get(),net.hud.tex.Get());
        return;
    }
    float params[]={float(w),float(h),0,0};
    c->UpdateSubresource(post.params.Get(),0,nullptr,params,0,0);
    c->CopyResource(fg.complete.tex.Get(),back.Get());
    ID3D11Buffer *cb[]={gpu.constants.Get(),post.params.Get()};
    ID3D11ShaderResourceView *images[]={fg.world[i].view.Get(),fg.world[1-i].view.Get(),
        fg.complete.view.Get(),fg.motion.Get()};
    c->CSSetConstantBuffers(0,2,cb);
    c->CSSetShaderResources(2,1,r.depth[i].in.GetAddressOf());
    c->CSSetShaderResources(13,2,images);
    c->CSSetSamplers(1,1,post.sample.GetAddressOf());
    c->CSSetUnorderedAccessViews(0,1,fg.out.GetAddressOf(),nullptr);
    c->CSSetShader(fg.flow.Get(),nullptr,0);
    c->Dispatch((w+63)/64,(h+63)/64,1);
    ID3D11UnorderedAccessView *none=nullptr;
    c->CSSetUnorderedAccessViews(0,1,&none,nullptr);
    c->PSSetConstantBuffers(0,2,cb);
    c->PSSetShaderResources(2,1,r.depth[i].in.GetAddressOf());
    c->PSSetShaderResources(6,1,r.depth[1-i].in.GetAddressOf());
    c->PSSetShaderResources(13,4,images);
    Quad(fg.mid.Get(),device.SceneSRGB(),w,h);
    if(!SubmitPost()) return;
    CheckPair(back.Get());
    // Exclude the intermediate Present and CPU spacing from the DRS feedback.
    if(activeTimer) {
        Stamp(-ScpFrameGPU,device.GetContext());
        activeTimer->closed=true;
    }
    HRESULT hr=device.Present(vsync);
    if(device.stats.enabled) PostTrace("midPresentMs",frame,device.stats.present);
    device.GetContext()->CopyResource(back.Get(),fg.complete.tex.Get());
    if(hr!=S_OK) { fg.canUse=false; fg.time=0; return; }
    PostTrace("mid",frame,dt);
    if(!vsync && !(requested.load()&12)) {
        double remaining=std::min(.008,dt*.5)-(PostTime()-start);
        if(remaining>.001) Sleep(DWORD(remaining*1000));
    }
    PostTrace("realReady",frame,(PostTime()-start)*1000);
}
}
