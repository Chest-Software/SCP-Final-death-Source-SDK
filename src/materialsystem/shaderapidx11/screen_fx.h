// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include <atomic>
#include "flux11.h"
#include <mutex>
#include "scp_screen_fx.h"
#include "d3d11_device.h"
#include "shaderapi/ishaderapi.h"

namespace scp::dx11 {
class ScreenFX final : public IScpScreenFX {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Target {
        Ptr<ID3D11RenderTargetView> out;
        Ptr<ID3D11ShaderResourceView> in;
        bool Create(ID3D11Device*,UINT,UINT,DXGI_FORMAT);
    };
    struct Resources {
        UINT width=0,height=0,ao=0,fog=0;
        bool temporal=false,ms=false;
        Target depth[2],normal,rawAO,filtered[2],volume[2];
    } r;
    struct Timer {
        Ptr<ID3D11Query> disjoint,stamp[64];
        int tags[64]{};
        UINT used=0;
        bool verbose=false,closed=false;
        unsigned sample=0;
        ScpMetrics info{};
        bool pending=false;
        bool Ready(ID3D11Device*,ID3D11DeviceContext*);
    };
    Timer timers[6], *activeTimer=nullptr;
    std::atomic<unsigned> requested{0}, measurement{0};
    void TickGPU();
    void Stamp(int,ID3D11DeviceContext*);
    double previousPresent=0,previousBegin=0;
    float history[120]{},vram=-1,budget=-1;
    UINT cursor=0,filled=0,lastGpuFrame=0;
    std::mutex panelLock;
    ScpMetrics panel{};
    void Publish(const ScpMetrics &info);
    bool reported=false;
    struct Pipeline {
        Ptr<ID3D11DeviceContext> ctx;
        Ptr<ID3D11VertexShader> vs;
        Ptr<ID3D11PixelShader> ps[7];
        Ptr<ID3D11Buffer> constants;
        Ptr<ID3D11BlendState> blend;
        Ptr<ID3D11SamplerState> cmp;
        Ptr<ID3D11RasterizerState> raster;

    } gpu;
    struct Constants {
        ScpFrame frame;
        float previous[16],state[4];
        ScpLight spots[4];
    } data{};
    struct Image {
        Ptr<ID3D11Texture2D> tex;
        Ptr<ID3D11ShaderResourceView> view;
        bool Init(ID3D11Device*,UINT,UINT);
    };
    struct Post {
        Ptr<ID3D11DeviceContext> ctx;
        Ptr<ID3D11VertexShader> vs;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        Ptr<ID3D11PixelShader> extract,tent,grade,reflectScene,vhs;
        Target reflected;
        Ptr<ID3D11ComputeShader> meter;
        Ptr<ID3D11ShaderResourceView> ev;
        Ptr<ID3D11UnorderedAccessView> evOut;
        double meteredAt=0;
        UINT meteredFrame=0;
        // ---> Chest-Software
        Ptr<ID3D11Buffer> params;
        Ptr<ID3D11SamplerState> sample;
        Ptr<ID3D11BlendState> add;
        Ptr<ID3D11ShaderResourceView> lut;
        char path[512]{};
        UINT side=0;
        Image scene;
        Target level[5];
        UINT width=0,height=0,bw=0,bh=0;
    } post;
    struct Generation {
        Ptr<ID3D11ComputeShader> flow;
        Ptr<ID3D11PixelShader> mid;
        Ptr<ID3D11ShaderResourceView> motion;
        Ptr<ID3D11UnorderedAccessView> out;
        Image world[2],complete;
        UINT captured=0;
        bool pending=false,canUse=false;
        double time=0;
        float eye[3]{},turn=1;
        Ptr<ID3D11Texture2D> check[2];
        bool checked=false;
    } fg;
    Ptr<ID3D11ShaderResourceView> noiseTile;
    ID3D11ShaderResourceView* NoiseTile();
    bool InitPost();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    bool InitMeter();
    // ---> Chest-Software
    bool InitGeneration();
    void Quad(ID3D11PixelShader*,ID3D11RenderTargetView*,UINT,UINT);
    bool SubmitPost();
    Device &device;
    const ShaderAPITextureHandle_t &color,&depth;
    Ptr<ID3D11ShaderResourceView> maps[4];
    UINT count=0,frame=0,last=0;
    bool valid=false;
    bool Prepare(ID3D11Device*,const ScpFrame&);
public:
    ScreenFX(Device &d,const ShaderAPITextureHandle_t &c,const ShaderAPITextureHandle_t &z)
        :device(d),color(c),depth(z){}
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void InvalidateHistory() { valid=false; fg={}; post.meteredAt=0; }
    // ---> Chest-Software
    void Bloom(int,int,float,float) override;
    std::mutex latencyLock;
    Ptr<ID3D11Device> latencyDevice;
    unsigned submittedFrame=0;
    void Latency(int,unsigned,int) override;
    void Mark(int) override;
    unsigned Timing(unsigned flags) override { requested.store(flags); return measurement.load(); }
    bool Metrics(ScpMetrics *out) override {
        std::unique_lock<std::mutex> guard(panelLock,std::try_to_lock);
        if(!guard || !out || !panel.id) return false;
        *out=panel;
        return true;
    }
    void PresentBoundary(bool start);
    void Grade(ScpGrade) override;
    void VHS(int,int,float,float) override;
    flux11::Engine fluxScale,fluxFrames;
    bool NeuralScale(UINT,UINT);
    void BeforeHUD() override;
    void CheckPair(ID3D11Texture2D*);
    void Interpolate(bool);
    void BeginFrame() {
        for(auto &map:maps) map.Reset();
        count=0;
        ++frame;
        TickGPU();
    }
    void Capture(ScpLight light) override;
    void Draw(ScpFrame f) override;
    void ReleaseFX() override {
        submittedFrame=0;
        requested.store(0);
        BeginFrame();
        { std::lock_guard<std::mutex> guard(latencyLock); latencyDevice.Reset(); }
        for(auto &t:timers) t={};
        measurement.store(0);
        previousBegin=cursor=filled=0;
        vram=budget=-1;
        activeTimer=nullptr;
        { std::lock_guard<std::mutex> guard(panelLock); panel={}; }
        noiseTile.Reset();
        gpu={}; r={}; post={}; fg={}; valid=false;
    }
};
}
