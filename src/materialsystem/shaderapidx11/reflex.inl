/*********************************************************************************************************\
|*                                                                                                        *|
|* SPDX-FileCopyrightText: Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.  *|
|* SPDX-License-Identifier: MIT                                                                           *|
|*                                                                                                        *|
|* Permission is hereby granted, free of charge, to any person obtaining a                                *|
|* copy of this software and associated documentation files (the "Software"),                             *|
|* to deal in the Software without restriction, including without limitation                              *|
|* the rights to use, copy, modify, merge, publish, distribute, sublicense,                               *|
|* and/or sell copies of the Software, and to permit persons to whom the                                  *|
|* Software is furnished to do so, subject to the following conditions:                                   *|
|*                                                                                                        *|
|* The above copyright notice and this permission notice shall be included in                             *|
|* all copies or substantial portions of the Software.                                                    *|
|*                                                                                                        *|
|* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR                             *|
|* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,                               *|
|* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL                               *|
|* THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER                             *|
|* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING                                *|
|* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER                                    *|
|* DEALINGS IN THE SOFTWARE.                                                                              *|
|*                                                                                                        *|
|*                                                                                                        *|
\*********************************************************************************************************/
// V1 ABI subset from NVIDIA nvapi.h and nvapi_interface.h. Windows x64 only.
// Resolve the installed driver without installing a redistributable or interposer.
struct ReflexDriver {
    struct SleepMode {
        UINT version;
        BYTE lowLatency,boost;
        UINT interval;
        BYTE markers,queue,reserved[30];
    };
    struct Marker {
        UINT version;
        UINT64 frame;
        int type;
        UINT64 unused;
        BYTE reserved[56];
    };
    static_assert(sizeof(SleepMode)==44 && sizeof(Marker)==88);
    struct Report {
        UINT64 id,input,simBegin,simEnd,submitBegin,submitEnd,presentBegin,presentEnd;
        UINT64 driverBegin,driverEnd,queueBegin,queueEnd,gpuBegin,gpuEnd;
        UINT activeUs,frameUs;
        UINT64 camera;
        UINT copyUs,aiUs;
        BYTE reserved[104];
    };
    struct Results { UINT version; Report frames[64]; BYTE reserved[32]; };
    static_assert(sizeof(Results)==15400);
    using ReadFn=int(*)(IUnknown*,Results*);
    ReadFn read=nullptr;
    UINT64 lastReport=0;
    void reports(ID3D11Device *d,UINT id) {
        static const char *path=std::getenv("SCP_LATENCY_CSV");
        if(!path || !read || id%32) return;
        static FILE *file=std::fopen(path,"w");
        if(!file) return;
        static bool header=false;
        if(!header) std::fprintf(file,"id,input_us,simStart_us,simEnd_us,submitStart_us,submitEnd_us,presentStart_us,presentEnd_us,gpuStart_us,gpuEnd_us,active_us\n");
        header=true;
        Results result{};
        result.version=sizeof(result)|0x10000;
        int status=read(d,&result);
        PostTrace("nvReport",id,status?status:double(result.frames[63].id));
        if(status) return;
        for(const auto &r:result.frames) {
            // Ignore synthetic driver IDs returned while the marker history warms up.
            if(r.id>id || r.id<=lastReport || !r.gpuBegin || r.gpuEnd<r.gpuBegin) continue;
            lastReport=r.id;
            std::fprintf(file,"%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%u\n",
                r.id,r.input,r.simBegin,r.simEnd,r.submitBegin,r.submitEnd,r.presentBegin,r.presentEnd,r.gpuBegin,r.gpuEnd,r.activeUs);
        }
        std::fflush(file);
    }
    using Init=int(*)();
    using SleepFn=int(*)(IUnknown*);
    using ModeFn=int(*)(IUnknown*,SleepMode*);
    using MarkFn=int(*)(IUnknown*,Marker*);
    ModeFn set=nullptr;
    SleepFn sleep=nullptr;
    MarkFn mark=nullptr;
    ID3D11Device *current=nullptr;
    bool enabled=false;
    std::atomic<bool> failed{false};
    ReflexDriver() {
        HMODULE lib=LoadLibraryExW(L"nvapi64.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!lib) return;
        auto get=reinterpret_cast<void*(*)(UINT)>(GetProcAddress(lib,"nvapi_QueryInterface"));
        if(!get) return;
        auto init=reinterpret_cast<Init>(get(0x0150e828));
        if(!init || init()!=0) return;
        read=reinterpret_cast<ReadFn>(get(0x1a587f9c));
        sleep=reinterpret_cast<SleepFn>(get(0x852cd1d2));
        set=reinterpret_cast<ModeFn>(get(0xac1ca9e0));
        mark=reinterpret_cast<MarkFn>(get(0xd9984c05));
    }
    int mode(ID3D11Device *d,bool on) {
        SleepMode p{};
        p.version=sizeof(p)|0x10000;
        p.lowLatency=on;
        return set(d,&p);
    }
    void send(ID3D11Device *d,int stage,UINT id,int setting) {
        if(!set || !sleep || !mark) {
            if(!failed) Msg("DX11 Reflex: NVAPI unavailable\n");
            failed=true;
            return;
        }
        if(stage==0 && current!=d) { current=d; enabled=false; failed=false; lastReport=0; }
        int status=0;
        if(stage==0) {
            if(!setting) failed=false;
            bool on=setting==2;
            if(enabled!=on && !failed) {
                status=mode(d,on);
                if(!status) enabled=on;
            }
            if(failed && enabled) { mode(d,false); enabled=false; }
            if(enabled && !status && !failed) status=sleep(d);
        }
        if(!setting || failed) return;
        Marker p{};
        p.version=sizeof(p)|0x10000; p.frame=id; p.type=stage;
        if(!status) status=mark(d,&p);
        if(status) {
            failed=true;
            Msg("DX11 Reflex disabled, stage %d NVAPI status %d\n",stage,status);
        }
        PostTrace("nvMarker",id,status?status:stage);
        if(stage==5 && !status) reports(d,id);
    }
};
void ScreenFX::Latency(int stage,unsigned id,int mode) {
    // Never hold the device lifetime lock across driver Sleep or Present markers.
    Ptr<ID3D11Device> target;
    { std::lock_guard<std::mutex> guard(latencyLock); target=latencyDevice; }
    if(!target) return;
    static ReflexDriver nv;
    nv.send(target.Get(),stage,id,mode);
    if(stage==2) submittedFrame=mode?id:0;
}
