// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "screen_fx_bytecode.inc"
#include "post.inl"
namespace scp::dx11 {
bool ScreenFX::Target::Create(ID3D11Device *d,UINT w,UINT h,DXGI_FORMAT fmt)
{
    D3D11_TEXTURE2D_DESC t{};
    t.Width=w; t.Height=h; t.Format=fmt;
    t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
    t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    Ptr<ID3D11Texture2D> texture;
    return SUCCEEDED(d->CreateTexture2D(&t,nullptr,&texture)) &&
        SUCCEEDED(d->CreateRenderTargetView(texture.Get(),nullptr,&out)) &&
        SUCCEEDED(d->CreateShaderResourceView(texture.Get(),nullptr,&in));
}

bool ScreenFX::Timer::Ready(ID3D11Device *d,ID3D11DeviceContext *ctx)
{
    if(!disjoint) {
        D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
        if(FAILED(d->CreateQuery(&q,&disjoint))) return false;
    }
    if(!pending) return true;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT freq{};
    constexpr UINT flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
    if(ctx->GetData(disjoint.Get(),&freq,sizeof(freq),flags)!=S_OK) return false;
    if(!freq.Disjoint && freq.Frequency) {
        UINT64 t[64]{},start[ScpPassCount]{};
        double sums[ScpPassCount]{};
        for(UINT i=0;i<used;i++) {
            if(ctx->GetData(stamp[i].Get(),&t[i],sizeof(UINT64),flags)!=S_OK) return false;
            int k=tags[i];
            if(k>0) start[k]=t[i];
            else if(start[-k] && t[i]>=start[-k]) {
                sums[-k]+=(t[i]-start[-k])*(1000.0/freq.Frequency);
                start[-k]=0;
            }
        }
        if(sums[ScpFrameGPU]>0 && sums[ScpFrameGPU]<1000)
            sample=unsigned(sums[ScpFrameGPU]*1000);
        for(int i=1;i<ScpPassCount;i++) info.ms[i]=float(sums[i]);
    }
    pending=false;
    return true;
}
void ScreenFX::Publish(const ScpMetrics &m) {
    {
        std::unique_lock<std::mutex> guard(panelLock,std::try_to_lock);
        if(guard && m.id>panel.id) panel=m;
    }
    const auto *v=m.ms;
    static const char *path=std::getenv("SCP_METRICS_CSV");
    static FILE *csv=path?std::fopen(path,"w"):nullptr;
    static bool header=false;
    if(csv) {
        if(!header) std::fprintf(csv,"frame,width,height,samples,vsync,cpu_ms,present_ms,variance_ms2,vram_MiB,budget_MiB,draws,switches,targets,shadow,depth,opaque,post,linearDepth,normals,ao,fog,composite,bloom,grade,gpu_ms,presentSpan\n");
        header=true;
        std::fprintf(csv,"%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.2f,%.2f,%u,%u,%u",
            m.id,m.width,m.height,m.samples,m.vsync,m.cpu,m.present,m.variance,m.vram,m.budget,m.draws,m.switches,m.targets);
        for(int k=1;k<ScpPassCount;k++) std::fprintf(csv,",%.4f",v[k]);
        std::fputc('\n',csv);
        if(m.id%120==0) std::fflush(csv);
    }
    if(m.id%60==0 || m.id==1)
        Msg("DX11 %ux%u %ux CPU %.2f GPU %.2f Present %.2f ms variance %.2f ms^2 VRAM %.0f/%.0f MiB RT %u draws %u switches %u\n"
            "shadow %.2f depth %.2f opaque %.2f post %.2f linearDepth %.2f normals %.2f GTAO %.2f volume %.2f composite %.2f bloom %.2f grade %.2f ms\n",
            m.width,m.height,m.samples,m.cpu,v[ScpFrameGPU],m.present,m.variance,m.vram,m.budget,m.targets,m.draws,m.switches,
            v[ScpShadow],v[ScpDepth],v[ScpForward],v[ScpPost],v[ScpLinearDepth],v[ScpNormals],v[ScpAO],v[ScpFog],v[ScpComposite],v[ScpBloomPass],v[ScpTone]);
}
void ScreenFX::Stamp(int tag,ID3D11DeviceContext *ctx) {
    auto *t=activeTimer;
    if(!t || t->used>=64 || (!t->verbose && std::abs(tag)!=ScpFrameGPU)) return;
    if(t->used>=60 && std::abs(tag)<ScpFrameGPU) return;
    t->tags[t->used]=tag;
    ctx->End(t->stamp[t->used++].Get());
}
void ScreenFX::Mark(int tag) {
    if(!activeTimer || !activeTimer->verbose || !tag || tag<=-ScpPassCount || tag>=ScpPassCount) return;
    FlushPendingDraws();
    Stamp(tag,device.GetContext());
}
void ScreenFX::PresentBoundary(bool start) {
    if(start && (requested.load()&12)) {
        double now=PostTime();
        if(previousPresent) PostTrace("frameIntervalMs",frame,(now-previousPresent)*1000);
        previousPresent=now;
    }
    if(submittedFrame) {
        if(start) {
            FlushPendingDraws();
            Latency(3,submittedFrame,1);
            Latency(4,submittedFrame,1);
        } else {
            Latency(5,submittedFrame,1);
            submittedFrame=0;
        }
    }
    if(!activeTimer) return;
    auto *ctx=device.GetContext();
    if(start) {
        FlushPendingDraws();
        if(!activeTimer->closed) Stamp(-ScpFrameGPU,ctx);
        Stamp(ScpPresent,ctx);

    } else {
        auto &m=activeTimer->info;
        m.present=float(device.stats.present);
        m.vsync=device.stats.vsync;
        m.draws=device.stats.draws; m.switches=device.stats.switches;
        m.targets=device.SceneTargets();
        for(auto &level:post.level) m.targets+=level.out?1:0;
        for(auto *target:{&r.depth[0],&r.depth[1],&r.normal,&r.rawAO,&r.filtered[0],&r.filtered[1],&r.volume[0],&r.volume[1]})
            m.targets+=target->out?1:0;
        if(last==frame && valid) { m.width=r.width; m.height=r.height; }
        Stamp(-ScpPresent,ctx);
        ctx->End(activeTimer->disjoint.Get());
        activeTimer->pending=true;
        activeTimer=nullptr;
    }
}
void ScreenFX::TickGPU() {
    if(latencyDevice.Get()!=device.GetDevice()) {
        std::lock_guard<std::mutex> guard(latencyLock);
        latencyDevice=device.GetDevice();
    }
    unsigned flags=requested.load();
    device.stats.enabled=false;
    if(!(flags&1)) { previousBegin=cursor=filled=0; vram=-1; }
    if(!(flags&3)) measurement.store(0);
    device.Pace((flags&4)!=0);
    if(!(flags&12)) previousPresent=0;
    if((flags&1) && !reported) device.ReportHDR();
    reported=(flags&1)!=0;
    if(!activeTimer && !(flags&3)) return;
    auto *ctx=device.GetContext();
    if(!ctx) { activeTimer=nullptr; return; }
    if(activeTimer) {
        ctx->End(activeTimer->disjoint.Get());
        activeTimer->pending=true;
        activeTimer=nullptr;
    }
    static bool queueProfiler=std::getenv("SCP_DX11_PROFILE")!=nullptr;
    if(!(flags&3) || queueProfiler) return;
    // Advance the CPU clock even if this slot still belongs to the GPU.
    float cpuMs=0;
    if(flags&1) {
        const double now=PostTime();
        if(previousBegin) cpuMs=float((now-previousBegin)*1000);
        previousBegin=now;
    }
    Timer &t=timers[frame%6];
    if(!t.Ready(device.GetDevice(),ctx)) return;
    // A delayed slot can complete after a newer slot. Keep DRS feedback ordered.
    const unsigned age=frame-t.info.id;
    if(t.sample && age<=12 && (!measurement.load() || age<frame-lastGpuFrame)) {
        lastGpuFrame=t.info.id;
        if(t.verbose && (flags&1)) Publish(t.info);
        measurement.store(((frame&4095)<<20)|t.sample);
        PostTrace("gpuMs",t.info.id,t.sample*.001);
    }
    t.used=t.sample=0;
    t.verbose=(flags&1)!=0;
    // DRS needs only the frame start and end. Grow on demand for pass timings.
    const UINT required=t.verbose?64u:2u;
    if(!t.stamp[required-1]) {
        D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP,0};
        for(UINT i=0;i<required;i++)
            if(!t.stamp[i] && FAILED(device.GetDevice()->CreateQuery(&q,&t.stamp[i]))) return;
    }
    t.closed=false;
    t.info={};
    auto &m=t.info;
    m.id=frame;
    if(t.verbose) {
        m.cpu=cpuMs;
        if(m.cpu>0 && m.cpu<250) {
            history[cursor++%120]=m.cpu;
            filled=std::min(filled+1,120u);
            double sum=0,squares=0;
            for(UINT i=0;i<filled;i++) { double x=history[i]; sum+=x; squares+=x*x; }
            m.variance=float(std::max(0.,(squares-sum*sum/filled)/filled));
        } else cursor=filled=0;
        if(frame%15==0 || vram<0) device.Memory(vram,budget);
        m.vram=vram; m.budget=budget;
        m.width=device.Width(); m.height=device.Height(); m.samples=device.SceneSamples();
        device.stats={};
        device.stats.enabled=true;
        for(auto &slot:device.stats.slots) slot=INVALID_SHADERAPI_TEXTURE_HANDLE;
    }
    activeTimer=&t;
    ctx->Begin(t.disjoint.Get());
    Stamp(ScpFrameGPU,ctx);
}

bool ScreenFX::Prepare(ID3D11Device *d,const ScpFrame &f)
{
    static_assert(sizeof(ScpFrame)==720 && sizeof(Constants)==1248);
    if(!gpu.ctx) {
        Pipeline p;
        if(FAILED(d->CreateVertexShader(fxVS,sizeof(fxVS),nullptr,&p.vs))) return false;
        const BYTE *code[]={fxDepth,fxDepthMS,fxNormal,fxGTAO,fxFilter,fxFog,fxComposite};
        const size_t size[]={sizeof(fxDepth),sizeof(fxDepthMS),sizeof(fxNormal),sizeof(fxGTAO),
            sizeof(fxFilter),sizeof(fxFog),sizeof(fxComposite)};
        for(int i=0;i<7;i++)
            if(FAILED(d->CreatePixelShader(code[i],size[i],nullptr,&p.ps[i]))) return false;
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=sizeof(Constants); b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_BLEND_DESC blend{};
        blend.RenderTarget[0]={TRUE,D3D11_BLEND_ONE,D3D11_BLEND_SRC_ALPHA,D3D11_BLEND_OP_ADD,
            D3D11_BLEND_ZERO,D3D11_BLEND_ONE,D3D11_BLEND_OP_ADD,7};
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
        sampler.MaxAnisotropy=1;
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode=D3D11_FILL_SOLID; raster.CullMode=D3D11_CULL_NONE;
        raster.DepthClipEnable=TRUE; raster.MultisampleEnable=TRUE;
        if(FAILED(d->CreateBuffer(&b,nullptr,&p.constants)) ||
            FAILED(d->CreateBlendState(&blend,&p.blend)) ||
            FAILED(d->CreateSamplerState(&sampler,&p.cmp)) ||
            FAILED(d->CreateRasterizerState(&raster,&p.raster)) ||
            FAILED(d->CreateDeferredContext(0,&p.ctx))) return false;
        gpu=std::move(p);
    }
    UINT w=UINT(f.viewport[0]),h=UINT(f.viewport[1]),a=UINT(f.modes[0]),v=UINT(f.modes[1]);
    bool history=fg.flow || (a && f.temporal[0]) || (v && f.temporal[1]);
    if(w==r.width && h==r.height && a==r.ao && v==r.fog && history==r.temporal && r.ms==device.SceneMS())
        return true;
    valid=false;
    r={};
    Resources next;
    next.width=w; next.height=h; next.ao=a; next.fog=v; next.temporal=history; next.ms=device.SceneMS();
    auto target=[&](Target &t,UINT scale,DXGI_FORMAT format) {
        return t.Create(d,(w+scale-1)/scale,(h+scale-1)/scale,format);
    };
    if(a && (!target(next.normal,1,DXGI_FORMAT_R8G8_SNORM) ||
             !target(next.rawAO,a,DXGI_FORMAT_R8_UNORM))) return false;
    for(int i=0;i<=(history?1:0);++i) {
        if(!target(next.depth[i],1,DXGI_FORMAT_R32_FLOAT)) return false;
        if(a && !target(next.filtered[i],a,DXGI_FORMAT_R8_UNORM)) return false;
        if(v && !target(next.volume[i],v,DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    }
    r=std::move(next);
    return true;
}

void ScreenFX::Capture(ScpLight light)
{
    if(count>=4) return;
    if(light.attenuation[3]) {
        data.spots[count++]=light;
        return;
    }
    if(depth==SHADER_RENDERTARGET_DEPTHBUFFER || !device.GetTextures()) return;
    auto *srv=device.GetTextures()->ShaderView(depth,false);
    if(!srv || !device.GetTextures()->DepthTarget(depth)) return;
    maps[count]=srv;
    data.spots[count++]=light;
}

void ScreenFX::Draw(ScpFrame f)
{
    if(color!=SHADER_RENDERTARGET_BACKBUFFER || depth!=SHADER_RENDERTARGET_DEPTHBUFFER ||
        !device.GetSceneDepth() || f.viewport[0]>device.Width() || f.viewport[1]>device.Height()) {
        valid=false;
        return;
    }
    auto *d=device.GetDevice();
    auto *immediate=device.GetContext();
    if(activeTimer) activeTimer->info.samples=device.SceneSamples();
    if(!Prepare(d,f)) {
        OutputDebugStringA("ScreenFX resource initialization failed\n");
        return;
    }
    auto *ctx=gpu.ctx.Get();
    const UINT current=r.temporal?(frame&1):0, prev=1-current;
    const UINT spots=std::min(count,UINT(f.temporal[2]));
    UINT points=0;
    while(points+spots<UINT(f.temporal[2]) && f.points[points].position[3]>0) ++points;
    bool reuse=valid && frame==last+1 && r.temporal &&
        !std::memcmp(data.frame.temporal,f.temporal,sizeof(f.temporal)) &&
        !std::memcmp(data.frame.ao,f.ao,sizeof(f.ao)) &&
        !std::memcmp(data.frame.fog,f.fog,sizeof(f.fog)) &&
        !std::memcmp(data.frame.height,f.height,sizeof(f.height)) &&
        data.state[2]==spots && data.state[3]==points;
    std::memcpy(data.previous,data.frame.clip,sizeof(data.previous));
    data.frame=f;
    data.state[0]=float(frame%1024); data.state[1]=reuse?1.f:0.f;
    data.state[2]=float(spots); data.state[3]=float(points);
    ctx->UpdateSubresource(gpu.constants.Get(),0,nullptr,&data,0,0);
    ctx->PSSetConstantBuffers(0,1,gpu.constants.GetAddressOf());
    ctx->PSSetSamplers(0,1,gpu.cmp.GetAddressOf());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(gpu.vs.Get(),nullptr,0);
    ctx->RSSetState(gpu.raster.Get());
    UINT checkpoint=activeTimer?activeTimer->used:0;
    auto stamp=[&](int tag){ Stamp(tag,ctx); };
    auto bind=[&](UINT slot,ID3D11ShaderResourceView *srv){ctx->PSSetShaderResources(slot,1,&srv);};
    auto pass=[&](int id,ID3D11RenderTargetView *out,UINT scale) {
        D3D11_VIEWPORT vp{0,0,float((r.width+scale-1)/scale),float((r.height+scale-1)/scale),0,1};
        ctx->RSSetViewports(1,&vp);
        ctx->OMSetRenderTargets(1,&out,nullptr);
        ctx->PSSetShader(gpu.ps[id].Get(),nullptr,0);
        if(device.stats.enabled) ++device.stats.draws;
        ctx->Draw(3,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
    };
    stamp(ScpLinearDepth);
    if(r.ao || r.fog) bind(18,NoiseTile());
    bind(r.ms?1:0,device.GetSceneDepth());
    pass(r.ms?1:0,r.depth[current].out.Get(),1);
    stamp(-ScpLinearDepth);
    stamp(ScpNormals);
    bind(2,r.depth[current].in.Get());
    if(reuse) bind(6,r.depth[prev].in.Get());
    if(r.ao) {
        pass(2,r.normal.out.Get(),1);
        bind(3,r.normal.in.Get());
    }
    stamp(-ScpNormals);
    stamp(ScpAO);
    if(r.ao) {
        pass(3,r.rawAO.out.Get(),r.ao);
        bind(4,r.rawAO.in.Get());
        if(reuse) bind(7,r.filtered[prev].in.Get());
        pass(4,r.filtered[current].out.Get(),r.ao);
        bind(4,r.filtered[current].in.Get());
    }
    stamp(-ScpAO);
    stamp(ScpFog);
    if(r.fog) {
        if(reuse) bind(8,r.volume[prev].in.Get());
        for(UINT i=0;i<spots;++i) bind(9+i,maps[i].Get());
        pass(5,r.volume[current].out.Get(),r.fog);
        bind(5,r.volume[current].in.Get());
    }
    stamp(-ScpFog);
    stamp(ScpComposite);
    ctx->OMSetBlendState(gpu.blend.Get(),nullptr,~0u);
    pass(6,device.SceneSRGB(),1);
    stamp(-ScpComposite);

    Ptr<ID3D11CommandList> list;
    valid=SUCCEEDED(ctx->FinishCommandList(FALSE,&list));
    if(!valid && activeTimer) activeTimer->used=checkpoint;
    if(valid) {
        immediate->ExecuteCommandList(list.Get(),TRUE);

        last=frame;
        if(frame%60==0) {
            PostTrace("width",frame,r.width);
            PostTrace("spots",frame,spots);
            PostTrace("points",frame,points);
            PostTrace("msaa",frame,device.SceneSamples());
            UINT shadowed=0;
            for(UINT i=0;i<spots;++i) if(maps[i]) ++shadowed;
            PostTrace("shadowMaps",frame,shadowed);
        }
    }
}
}
