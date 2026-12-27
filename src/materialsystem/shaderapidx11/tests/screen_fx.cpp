// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Run against the shader API Release objects, with tier0 and vstdlib on PATH.
#include "screen_fx.h"
#include "fsr1.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <vector>

using namespace scp::dx11;
using Microsoft::WRL::ComPtr;
#define CHECK(x) do { if(!(x)) {std::printf("FAIL line %d: %s\n",__LINE__,#x); std::exit(1);} } while(0)

int main(int argc, char** argv)
{
    HWND window=CreateWindowA("STATIC","ScreenFX",WS_POPUP,0,0,1920,1080,nullptr,nullptr,nullptr,nullptr);
    Device device;
    CHECK(SUCCEEDED(device.Create(window,nullptr,1920,1080)));
    ShaderAPITextureHandle_t color=SHADER_RENDERTARGET_BACKBUFFER,depth=SHADER_RENDERTARGET_DEPTHBUFFER;
    ScreenFX fx(device,color,depth);
    auto *ctx=device.GetContext();
    ScpFrame f{};
    f.viewport[0]=1920; f.viewport[1]=1080; f.viewport[2]=.5625f; f.viewport[3]=1;
    f.inverse[0]=1/.5625f; f.inverse[5]=1; f.inverse[11]=1; f.inverse[14]=-1; f.inverse[15]=1;
    f.clip[0]=.5625f; f.clip[5]=1; f.clip[10]=1; f.clip[11]=-1; f.clip[14]=1;
    f.ao[0]=48; f.ao[1]=.55f; f.ao[2]=.6f; f.ao[3]=1;
    f.fog[0]=.001f; f.fog[1]=1800; f.fog[2]=.45f; f.fog[3]=1;
    f.height[2]=16; f.height[3]=1;
    f.temporal[0]=f.temporal[1]=f.temporal[3]=1;
    f.temporal[2]=4; f.sunColor[3]=1;
    f.modes[0]=2; f.modes[1]=4;
    ShaderAPITextureHandle_t shadow;
    CHECK(SUCCEEDED(device.GetTextures()->CreateDepth(64,64,true,shadow)));
    ScpLight spot{};
    memcpy(spot.clip,f.clip,sizeof(f.clip));
    spot.position[3]=2000;
    spot.color[0]=12;
    spot.attenuation[0]=1;
    Fsr1 fsr;
    bool upscale=false;
    auto run=[&](int samples,int ao,int fog,float raw,float shadowZ) {
        device.BeginScene(samples);
        CHECK(device.SceneMS()==(samples>1));
        CHECK(SUCCEEDED(device.SetRenderTarget(color,depth,false)));
        fx.BeginFrame();
        if(shadowZ==-3) {
            ScpLight unshadowed=spot;
            unshadowed.attenuation[3]=1;
            fx.Capture(unshadowed);
        }
        if(shadowZ>=0) {
            depth=shadow;
            ctx->ClearDepthStencilView(device.GetTextures()->DepthTarget(shadow),D3D11_CLEAR_DEPTH,shadowZ,0);
            fx.Capture(spot);
            depth=SHADER_RENDERTARGET_DEPTHBUFFER;
        }
        ComPtr<ID3D11DepthStencilView> dsv;
        ctx->OMGetRenderTargets(0,nullptr,&dsv);
        CHECK(dsv);
        ctx->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,raw,0);
        const bool inclined=shadowZ==-4;
        if(shadowZ==-2 || inclined) {
            // A foreground slab with its silhouette just to the right of the test pixel,
            // or a single continuous plane with affine device depth at a grazing angle.
            ComPtr<ID3D11Resource> target;
            dsv->GetResource(&target);
            D3D11_TEXTURE2D_DESC t{};
            t.Width=1920; t.Height=1080; t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
            t.Format=DXGI_FORMAT_R24G8_TYPELESS;
            std::vector<UINT> pixels(t.Width*t.Height);
            for(UINT i=0;i<pixels.size();i++) {
                float x=((i%1920+.5f)/960.f-1)/f.viewport[2],y=1-(i/1920+.5f)/540.f;
                float invZ=inclined ? (1+5*x+2.7f*y)/256.f : 1.f/(i%1920>966?492:512);
                pixels[i]=invZ>0 ? UINT(16777215.f*(1-invZ)+.5f) : 0xffffffu;
            }
            D3D11_SUBRESOURCE_DATA init{pixels.data(),t.Width*4,0};
            ComPtr<ID3D11Texture2D> slab;
            CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,&init,&slab)));
            ctx->OMSetRenderTargets(0,nullptr,nullptr);
            ctx->CopyResource(target.Get(),slab.Get());
            CHECK(SUCCEEDED(device.SetRenderTarget(color,depth,false)));
        }
        const float clear[]={.5f,.5f,.5f,.25f};
        ctx->ClearRenderTargetView(device.GetBackBufferView(),clear);
        f.modes[2]=float(ao); f.modes[3]=float(fog);
        fx.Draw(f);
        if(upscale) CHECK(fsr.Run(device,UINT(f.viewport[0]),UINT(f.viewport[1])));
        ComPtr<ID3D11Texture2D> back,cpu;
        CHECK(SUCCEEDED(device.GetColorResource(color,&back)));
        D3D11_TEXTURE2D_DESC t{};
        back->GetDesc(&t);
        t.Width=inclined?192:1; t.Height=inclined?128:1; t.BindFlags=0; t.MiscFlags=0;
        t.Usage=D3D11_USAGE_STAGING; t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,nullptr,&cpu)));
        UINT x=UINT(f.viewport[0])/2,y=UINT(f.viewport[1])/2;
        if(inclined) y-=t.Height/2;
        D3D11_BOX box{x,y,0,x+t.Width,y+t.Height,1};
        ctx->CopySubresourceRegion(cpu.Get(),0,0,0,0,back.Get(),0,&box);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        CHECK(SUCCEEDED(ctx->Map(cpu.Get(),0,D3D11_MAP_READ,0,&mapped)));
        auto *p=(unsigned char*)mapped.pData;
        int red=p[0];
        std::printf("%dx AO%d fog%d RGBA=%d %d %d %d\n",samples,ao,fog,red,p[1],p[2],p[3]);
        if(!upscale) CHECK(p[3]==64);
        if(ao==3) CHECK(p[2]<3);
        if(inclined) {
            // Every pixel on an unobstructed plane must remain unoccluded.
            int lowest=255, dark=0;
            for(UINT j=0;j<t.Height;++j) for(UINT i=0;i<t.Width;++i) {
                int value=p[j*mapped.RowPitch+4*i];
                lowest=std::min(lowest,value);
                if(value<254) ++dark;
            }
            std::printf("GTAO inclined plane, scale %.0f: min=%d, dark=%d/%u\n",f.modes[0],lowest,dark,t.Width*t.Height);
            CHECK(dark==0);
        }
        ctx->Unmap(cpu.Get(),0);
        return red;
    };
    float surface=1-1.f/512;
    CHECK(abs(run(1,2,0,surface,-1)-188)<=1);
    CHECK(abs(run(1,3,0,surface,-1)-188)<=1);
    CHECK(run(1,1,0,surface,-1)>250);
    CHECK(abs(run(1,0,2,surface,-1)-203)<=2);
    f.temporal[0]=0;
    CHECK(run(1,1,0,surface,-2)<250);
    CHECK(run(1,1,0,surface,-4)>=254);
    f.modes[0]=1;
    CHECK(run(1,1,0,surface,-4)>=254);
    f.modes[0]=2;
    f.temporal[1]=0;
    int lit=run(1,0,1,surface,1);
    CHECK(lit==run(1,0,1,surface,-3));
    CHECK(lit>run(1,0,1,surface,0)+10);
    f.viewport[0]=1279; f.viewport[1]=719;
    CHECK(run(4,2,0,1,-1)==0);
    CHECK(abs(run(4,2,0,surface,-1)-188)<=1);
    // Simulate resource release on task switch, including a failed first
    // ResizeBuffers while a client still owns the previous back buffer.
    ComPtr<ID3D11Texture2D> held;
    CHECK(SUCCEEDED(device.GetColorResource(color,&held)));
    device.RequestRestore();
    ctx->ClearState();
    fx.ReleaseFX();
    CHECK(FAILED(device.RestorePresentation(false)));
    CHECK(device.NeedsRestore());
    held.Reset();
    for(int cycle=0;cycle<3;++cycle) {
        device.RequestRestore();
        fx.InvalidateHistory();
        CHECK(device.RestorePresentation(false)==S_OK);
        CHECK(!device.NeedsRestore());
        CHECK(device.Width()==1920 && device.Height()==1080);
        CHECK(abs(run(cycle==1?1:4,2,0,surface,-1)-188)<=1);
        CHECK(SUCCEEDED(device.Present(false)));
    }
    std::puts("Presentation recovery: retry and three same-size restores passed");
    f.modes[1]=0; f.modes[0]=1;
    CHECK(run(1,1,0,surface,-1)>250);
    f.modes[0]=0; f.modes[1]=4;
    CHECK(abs(run(1,0,2,surface,-1)-203)<=2);
    upscale=true;
    f.modes[0]=2;
    CHECK(abs(run(4,2,0,surface,-1)-188)<=3);
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Exercise the same HDR MRT, MSAA resolve and viewport as the game.
    // Readback is confined to this test, never part of auto exposure.
    {
    // ---> Chest-Software
        fx.ReleaseFX();
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=desc.Height=desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage=D3D11_USAGE_STAGING;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> readback;
        CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&desc,nullptr,&readback)));
        auto sample=[&](float code,float light,int samples,bool reset,float gain=1.f) {
        // ---> Chest-Software
            fx.BeginFrame();
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(reset) fx.InvalidateHistory();
            device.BloomSource();
            device.GlossSource();
            // ---> Chest-Software
            device.BeginScene(samples);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            CHECK(SUCCEEDED(device.SetRenderTarget(color,depth,true)));
            ComPtr<ID3D11RenderTargetView> hdr;
            ID3D11RenderTargetView *bound[3]{};
            ctx->OMGetRenderTargets(3,bound,nullptr);
            CHECK(bound[0] && bound[1]);
            CHECK(bound[2] || samples>1);
            if(bound[2]) {
                float mask[]={.52f,0,0,1};
                ctx->ClearRenderTargetView(bound[2],mask);
                bound[2]->Release();
            }
            bound[0]->Release();
            hdr.Attach(bound[1]);
            float grey[]={code,code,code,.25f},radiance[]={light,light,light,.25f};
            ctx->ClearRenderTargetView(device.GetBackBufferView(),grey);
            ctx->ClearRenderTargetView(hdr.Get(),radiance);
            fx.Grade({1279,719,gain,0,0,{}});
            ComPtr<ID3D11Texture2D> back;
            // ---> Chest-Software
            CHECK(SUCCEEDED(device.GetColorResource(color,&back)));
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            D3D11_BOX box{512,200,0,513,201,1};
            ctx->CopySubresourceRegion(readback.Get(),0,0,0,0,back.Get(),0,&box);
            // ---> Chest-Software
            D3D11_MAPPED_SUBRESOURCE m{};
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            CHECK(SUCCEEDED(ctx->Map(readback.Get(),0,D3D11_MAP_READ,0,&m)));
            auto *px=static_cast<BYTE*>(m.pData);
            int red=px[0];
            CHECK(px[3]==64 && abs(red-px[1])<=1 && abs(red-px[2])<=1);
            ctx->Unmap(readback.Get(),0);
            // ---> Chest-Software
            return red;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        };
        CHECK(sample(0,0,1,true)==0);
        CHECK(sample(.25f,0,1,true,0)==64);
        int dark=sample(.12f,0,1,true);
        int firstBright=sample(1,1,1,false);
        int white=sample(1,1,1,true);
        int firstDark=sample(.12f,0,1,false);
        int mid=sample(1,3,1,true),high=sample(1,9,1,true);
        std::printf("Meter: dark %d -> %d, white %d -> %d, HDR 3/9 %d/%d\n",
                    firstDark,dark,firstBright,white,mid,high);
        CHECK(dark>38 && firstDark<dark && firstBright>white);
        CHECK(white<mid && mid<high && high<255);
        CHECK(abs(sample(1,3,4,true)-mid)<=1);
        if(device.SupportsSamples(8)) CHECK(abs(sample(1,3,8,true)-mid)<=1);
        CHECK(abs(sample(1,9,1,true,-1)-white)<=1);
        // ---> Chest-Software
        fx.ReleaseFX();
    }
    // Keep driver timing, latency and bandwidth benchmarks opt-in for CTest.
    if (argc == 2 && !std::strcmp(argv[1], "--check")) {
        fx.ReleaseFX();
        CHECK(device.GetDevice()->GetDeviceRemovedReason()==S_OK);
        DestroyWindow(window);
        return 0;
    }
    f.viewport[0]=1920; f.viewport[1]=1080;
    f.modes[2]=f.modes[3]=0;
    f.temporal[0]=f.temporal[1]=1; f.temporal[3]=0;
    CHECK(SUCCEEDED(device.SetRenderTarget(color,depth,false)));
    ComPtr<ID3D11DepthStencilView> plane;
    ctx->OMGetRenderTargets(0,nullptr,&plane);
    ctx->ClearDepthStencilView(plane.Get(),D3D11_CLEAR_DEPTH,surface,0);
    ComPtr<ID3D11Query> disjoint,begin,end;
    D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
    CHECK(SUCCEEDED(device.GetDevice()->CreateQuery(&query,&disjoint)));
    query.Query=D3D11_QUERY_TIMESTAMP;
    CHECK(SUCCEEDED(device.GetDevice()->CreateQuery(&query,&begin)));
    CHECK(SUCCEEDED(device.GetDevice()->CreateQuery(&query,&end)));
    for(int i=0;i<14;i++) {
        fx.BeginFrame();
        depth=shadow;
        fx.Capture(spot);
        depth=SHADER_RENDERTARGET_DEPTHBUFFER;
        if(i==2){ctx->Begin(disjoint.Get()); ctx->End(begin.Get());}
        fx.Draw(f);
    }
    ctx->End(end.Get()); ctx->End(disjoint.Get());
    ctx->Flush();
    auto read=[&](ID3D11Query *q,void *data,UINT size){
        for(int i=0;i<5000;i++) {
            HRESULT hr=ctx->GetData(q,data,size,0);
            if(hr==S_OK) return true;
            if(FAILED(hr)) return false;
            Sleep(1);
        }
        return false;
    };
    UINT64 a,b;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT freq{};
    CHECK(read(disjoint.Get(),&freq,sizeof(freq)) && !freq.Disjoint);
    CHECK(read(begin.Get(),&a,sizeof(a)) && read(end.Get(),&b,sizeof(b)));
    std::printf("1080p plane, 1 spot, 12 draws: %.3f ms/draw\n",(b-a)*1000.0/freq.Frequency/12);
    ScpGrade grade{1920,1080,1.0f,0,0,{}};
    auto pixel=[&](float value) {
        float clear[]={value,value,value,.25f};
        ctx->ClearRenderTargetView(device.GetBackBufferView(),clear);
        fx.Grade(grade);
        ComPtr<ID3D11Texture2D> back,cpu;
        CHECK(SUCCEEDED(device.GetColorResource(color,&back)));
        D3D11_TEXTURE2D_DESC t{};
        back->GetDesc(&t);
        t.Width=t.Height=1; t.BindFlags=t.MiscFlags=0;
        t.Usage=D3D11_USAGE_STAGING; t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,nullptr,&cpu)));
        D3D11_BOX box{0,0,0,1,1,1};
        ctx->CopySubresourceRegion(cpu.Get(),0,0,0,0,back.Get(),0,&box);
        D3D11_MAPPED_SUBRESOURCE m{};
        CHECK(SUCCEEDED(ctx->Map(cpu.Get(),0,D3D11_MAP_READ,0,&m)));
        auto *p=(BYTE*)m.pData;
        CHECK(p[3]==64);
        int red=p[0];
        ctx->Unmap(cpu.Get(),0);
        return red;
    };
    int last=-1;
    for(int k=0;k<=16;k++) {
        int red=pixel(k/16.f);
        std::printf(" %d",red);
        CHECK(red>last);
        last=red;
    }
    std::puts(" ACES ramp");
    grade.dither=1;
    CHECK(pixel(.5f)==pixel(.5f));
    grade.aces=grade.dither=0;
    grade.mix=1;
    char temp[MAX_PATH];
    CHECK(GetTempPathA(MAX_PATH,temp) && GetTempFileNameA(temp,"lut",0,grade.path));
    FILE *lut=std::fopen(grade.path,"wb");
    CHECK(lut);
    std::fprintf(lut,"LUT_3D_SIZE 2\n");
    for(int k=0;k<8;k++) std::fprintf(lut,"1 0 0\n");
    std::fclose(lut);
    CHECK(pixel(.25f)==255);
    grade.mix=.5f;
    CHECK(abs(pixel(.25f)-160)<=1);
    DeleteFileA(grade.path);
    grade.path[0]=0;
    CHECK(pixel(.25f)==64);
    std::puts("LUT blend, bypass, static noise and alpha passed");
    fx.Timing(5);
    ComPtr<IDXGIDevice1> dxgi;
    CHECK(SUCCEEDED(device.GetDevice()->QueryInterface(IID_PPV_ARGS(&dxgi))));
    UINT latency=0,original=0;
    CHECK(SUCCEEDED(dxgi->GetMaximumFrameLatency(&original)));
    for(int k=0;k<24;k++) {
        fx.BeginFrame();
        fx.Mark(ScpPost);
        fx.Bloom(1920,1080,.5f,1);
        grade.aces=1; grade.dither=1;
        fx.Grade(grade);
        fx.Mark(-ScpPost);
        fx.PresentBoundary(true);
        CHECK(SUCCEEDED(device.Present(false)));
        fx.PresentBoundary(false);
    }
    CHECK(SUCCEEDED(dxgi->GetMaximumFrameLatency(&latency)) && latency==1);
    ScpMetrics metrics{};
    CHECK(fx.Metrics(&metrics) && metrics.draws>=11 && metrics.targets>=6 && metrics.ms[ScpTone]>0);
    CHECK(fx.Timing(0)&0xfffff);
    fx.BeginFrame();
    CHECK(SUCCEEDED(dxgi->GetMaximumFrameLatency(&latency)) && latency==original);
    fx.Timing(1);
    for(unsigned id=1;id<=360;id++) {
        fx.BeginFrame();
        int mode=id<=180?1:2;
        fx.Latency(0,id,mode);
        fx.Latency(6,id,mode);
        fx.Latency(1,id,mode);
        fx.Latency(2,id,mode);
        fx.Bloom(1920,1080,.5f,1);
        fx.Grade(grade);
        fx.PresentBoundary(true);
        CHECK(SUCCEEDED(device.Present(((id-1)/90)%2!=0)));
        fx.PresentBoundary(false);
    }
    fx.Latency(0,361,0);
    fx.ReleaseFX();
    // Isolate storage / resolve cost. Not an HDR scene benchmark.
    for(auto fmt:{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R16G16B16A16_FLOAT}) for(UINT samples:{1u,4u}) {
        D3D11_TEXTURE2D_DESC t{};
        t.Width=1920; t.Height=1080; t.ArraySize=t.MipLevels=1; t.SampleDesc.Count=samples;
        t.Format=fmt; t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> source,dest;
        ComPtr<ID3D11RenderTargetView> view;
        CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,nullptr,&source)));
        CHECK(SUCCEEDED(device.GetDevice()->CreateRenderTargetView(source.Get(),nullptr,&view)));
        t.SampleDesc.Count=1;
        CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,nullptr,&dest)));
        ctx->Begin(disjoint.Get()); ctx->End(begin.Get());
        for(int i=0;i<64;i++) {
            float clear[]={.125f,.5f,float(i+1),.25f};
            ctx->ClearRenderTargetView(view.Get(),clear);
            if(samples>1) ctx->ResolveSubresource(dest.Get(),0,source.Get(),0,fmt);
            else ctx->CopyResource(dest.Get(),source.Get());
        }
        ctx->End(end.Get()); ctx->End(disjoint.Get()); ctx->Flush();
        CHECK(read(disjoint.Get(),&freq,sizeof(freq)) && !freq.Disjoint);
        CHECK(read(begin.Get(),&a,sizeof(a)) && read(end.Get(),&b,sizeof(b)));
        float used,budget;
        device.Memory(used,budget);
        std::printf("format=%d samples=%u clear+transfer=%.4f ms process=%.2f MiB\n",int(fmt),samples,(b-a)*1000.0/freq.Frequency/64,used);
        if(fmt==DXGI_FORMAT_R16G16B16A16_FLOAT) {
            t.Width=t.Height=1; t.BindFlags=0; t.Usage=D3D11_USAGE_STAGING; t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> staging;
            CHECK(SUCCEEDED(device.GetDevice()->CreateTexture2D(&t,nullptr,&staging)));
            D3D11_BOX box{0,0,0,1,1,1};
            ctx->CopySubresourceRegion(staging.Get(),0,0,0,0,dest.Get(),0,&box);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            CHECK(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
            auto *halfValues=static_cast<unsigned short*>(mapped.pData);
            CHECK(halfValues[2]==0x5400 && halfValues[3]==0x3400);
            ctx->Unmap(staging.Get(),0);
        }
    }
    for(int i=0;i<24;i++) {
        fx.ReleaseFX();
        UINT w=i%2?1920:1280,h=i%2?1080:720;
        CHECK(device.Resize(w,h)==S_OK);
        fx.BeginFrame();
        device.BeginScene((i/2)%2?4:1);
        CHECK(SUCCEEDED(device.SetRenderTarget(color,depth,false)));
        float clear[]={.12f,.4f,.7f,1};
        ctx->ClearRenderTargetView(device.GetBackBufferView(),clear);
        grade.width=w; grade.height=h;
        fx.Bloom(w,h,.6f,1); fx.Grade(grade);
        CHECK(SUCCEEDED(device.Present(false)));
        if(i%4==3) {
            float used,budget; device.Memory(used,budget);
            std::printf("resize cycle %d VRAM %.2f MiB\n",i+1,used);
        }
    }
    fx.ReleaseFX();
    CHECK(device.GetDevice()->GetDeviceRemovedReason()==S_OK);
    DestroyWindow(window);
}
