// Copyright (c) 2026 Chest-Software (REKISX) - original contributions only.
// LicenseRef-MITNC-1.0; ACES adaptation: see POST_LICENSES.txt.
#include "screen_fx.hlsl"
cbuffer Post : register(b1) {
    float2 size; float strength, exposure;
};
Texture2D<float3> radiance : register(t17);
Texture2D<float4> src : register(t13);
Texture2D<float4> prior : register(t14);
Texture2D<float4> finalColor : register(t15);
Texture2D<float4> motion : register(t16);
SamplerState bilinear : register(s1);
RWTexture2D<float4> vectors : register(u0);

float3 bright(int2 p) {
    p=clamp(p,0,int2(size)-1);
    float3 c=src[p].rgb;
    // Reject stale bright values behind later opaque overlays and attenuate
    // contributions seen through fog. Bound isolated spikes before reduction.
    float3 excess=clamp(radiance[p]-1,0,7);
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    c+=excess*smoothstep(.70,1,c)/(1+.65*excess);
    // ---> Chest-Software
    // Source integer HDR has exposure baked into the sRGB scene.
    float peak=max(c.x,max(c.y,c.z));
    float threshold=clamp(.72*exposure,.42,.88);
    float knee=threshold*.35;
    float soft=clamp(peak-threshold+knee,0,2*knee);
    return c*(max(peak-threshold,soft*soft/(4*knee))/max(peak,.0001));
}
float4 Extract(float4 sv:SV_Position):SV_Target {
    int2 p=int2(sv.xy)*2;
    return float4(.25*(bright(p)+bright(p+int2(1,0))+bright(p+int2(0,1))+bright(p+1)),1);
}
float4 Tent(float4 sv:SV_Position):SV_Target {
    uint w,h;
    src.GetDimensions(w,h);
    float2 uv=sv.xy/size;
    float2 d=.75/float2(w,h);
    float3 c=src.SampleLevel(bilinear,uv+d,0).rgb+src.SampleLevel(bilinear,uv-d,0).rgb
        +src.SampleLevel(bilinear,uv+float2(d.x,-d.y),0).rgb
        +src.SampleLevel(bilinear,uv+float2(-d.x,d.y),0).rgb;
    return float4(c*.25*strength,0);
}

float sad(float2 p,float2 v) {
    float cost=0;
    [unroll] for(int y=-1;y<2;y++) [unroll] for(int x=-1;x<2;x++) {
        float2 uv=(p+float2(x,y)*3)/size;
        float3 diff=src.SampleLevel(bilinear,uv,0).rgb-prior.SampleLevel(bilinear,uv+v/size,0).rgb;
        cost+=dot(abs(diff),float3(.25,.5,.25));
    }
    return cost/9;
}
float3 projectOld(float2 uv) {
    int2 p=edge(int2(uv*viewport.xy));
    float z=depth[p];
    float4 a=mul(previousVP,float4(camera.xyz+worldRay(p)*(z>0?z:camera.w),1));
    return float3(a.xy/max(.001,a.w)*float2(.5,-.5)+.5,z>0?a.w:0);
}
[numthreads(8,8,1)]
void Flow(uint3 id:SV_DispatchThreadID) {
    float2 p=id.xy*8+4;
    if(any(float2(id.xy)*8>=size)) return;
    float2 seed=projectOld(p/size).xy*size-p;
    float2 best=clamp(seed,-96,96);
    float score=sad(p,best);
    float stay=sad(p,0);
    if(stay+.003<score) { score=stay; best=0; }
    [loop] for(int stepSize=4;stepSize>0;stepSize>>=1) {
        float2 base=best;
        [unroll] for(int j=0;j<4;j++) {
            float s=(j&1)?stepSize:-stepSize;
            float2 v=base+((j&2)?float2(s,0):float2(0,s));
            float cost=sad(p,v)+.0006*length(v-seed);
            if(cost<score) { score=cost; best=v; }
        }
    }
    vectors[id.xy]=float4(best,score,0);
}
float4 Mid(float4 sv:SV_Position):SV_Target {
    int2 p=sv.xy;
    float4 hud=finalColor[p];
    if(any(abs(hud.rgb-src[p].rgb)>.001)) return hud;
    float2 uv=sv.xy/size;
    float3 flow=motion.SampleLevel(bilinear,sv.xy/(ceil(size/8)*8),0).xyz;
    float2 delta=.5*flow.xy/size;
    float2 a=uv-delta,b=uv+delta;
    if(any(min(a,b)<0)||any(max(a,b)>=1)) return hud;
    float3 proj=projectOld(a);
    float z=oldDepth[edge(int2(b*viewport.xy))];
    if(abs(z-proj.z)>max(1,.04*proj.z)) return hud;
    float4 now=src.SampleLevel(bilinear,a,0);
    float4 old=prior.SampleLevel(bilinear,b,0);
    float diff=dot(abs(now.rgb-old.rgb),float3(.25,.5,.25));
    float trust=1-smoothstep(.03,.15,max(flow.z,diff));
    return lerp(hud,(now+old)*.5,trust);
}

// ACES fitted RRT/ODT approximation for linear Rec.709 input.
float3 filmic(float3 c) {
    float3 x=mul(float3x3(.59719,.35458,.04823, .076,.90834,.01566, .0284,.13383,.83777),c);
    float3 y=(x*(x+.0245786)-.000090537)/(x*(.983729*x+.432951)+.238081);
    float3 mapped=mul(float3x3(1.60475,-.53108,-.07367, -.10208,1.10813,-.00605, -.00327,-.07276,1.07602),y);
    return saturate(lerp(.30*c,mapped,smoothstep(.002,.04,max(c.r,max(c.g,c.b)))));
}
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// One 32x16 workgroup, 8192 stratified taps. Local estimates are built
// from this frame only. History contains global EV, never moving geometry.
// The last row holds metadata and is excluded from the bilinear footprint.
Texture2D<float> sceneEV : register(t20);
#ifdef BUILD_Meter
groupshared float4 sums[512];
groupshared float2 zones[512];
groupshared float globalEV, globalMean, flatness;
RWTexture2D<float> meterEV : register(u1);
[numthreads(32,16,1)]
void Meter(uint3 tid:SV_GroupThreadID, uint i:SV_GroupIndex) {
    float4 total=0;
    [loop] for(uint k=0;k<16;++k) {
        float2 uv=(tid.xy*4+uint2(k&3,k>>2)+.5)/float2(128,64);
        int2 p=min(int2(size)-1,int2(uv*size));
// ---> Chest-Software
        float3 c=src[p].rgb;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        c+=clamp(radiance[p]-1,0,15)*smoothstep(.70,1,c);
        float y=dot(c,float3(.2126,.7152,.0722));
        float2 q=uv*2-1;
        // Black bars, unlit voids and isolated glints should not drive exposure.
        float w=(1.2-.43*dot(q,q))*smoothstep(.00015,.002,y);
        float l=log2(clamp(y,.0015,8));
        total+=w*float4(l,l*l,smoothstep(.87,1.25,y),1);
    }
    zones[i]=float2(total.x/max(.0001,total.w),saturate(total.w/4));
    sums[i]=total;
    GroupMemoryBarrierWithGroupSync();
    [unroll] for(uint stride=256;stride>0;stride>>=1) {
        if(i<stride) sums[i]+=sums[i+stride];
        GroupMemoryBarrierWithGroupSync();
    }
    if(!i) {
        float3 stats=sums[0].xyz/max(1e-5,sums[0].w);
        float confidence=smoothstep(0,490,sums[0].w);
        globalMean=lerp(-3.25,stats.x,confidence);
        float sigma=sqrt(max(0,stats.y-stats.x*stats.x));
        // A middle band that does not chase authored exposure.
        float target=.66*max(0,-4.45-globalMean)-.78*max(0,globalMean+2.30);
        target-=.53*smoothstep(.08,.6,stats.z);
        target=clamp(target,-3.35,2.25)*confidence;
        float old=strength<0 ? target : meterEV[uint2(0,16)];
        float speed=target<old ? 4.5 : 1.25;
        globalEV=lerp(old,target,1-exp(-speed*max(0,strength)));
        float lowContrast=(1-smoothstep(.55,1.45,sigma))*confidence;
        float follow=strength<0?1:1-exp(-4*strength);
        flatness=lerp(meterEV[uint2(3,16)],lowContrast,follow);
        meterEV[uint2(0,16)]=globalEV;
        meterEV[uint2(1,16)]=1/size.x;
        meterEV[uint2(2,16)]=1/size.y;
        meterEV[uint2(3,16)]=flatness;
        meterEV[uint2(4,16)]=lerp(meterEV[uint2(4,16)],globalMean,follow);
        meterEV[uint2(5,16)]=exposure;
    }
    GroupMemoryBarrierWithGroupSync();
    // Bilateral filter in log luminance. Suppress corrections at object
    // boundaries to keep a bright doorway from creating a dark outline.
    float2 z=zones[i];
    float2 acc=0;
    [loop] for(int y=-2;y<=2;++y) [loop] for(int x=-2;x<=2;++x) {
        int2 q=clamp(int2(tid.xy)+int2(x,y),int2(0,0),int2(31,15));
        float2 other=zones[q.x+q.y*32];
        float d=other.x-z.x;
        float w=other.y*exp2(-.30*(x*x+y*y)-.19*d*d);
        acc+=float2(other.x,1)*w;
    }
    float l=lerp(globalMean,acc.x/max(.001,acc.y),z.y);
    meterEV[tid.xy]=l;
}
#endif
float3 photographic(float3 c,int2 p) {
    float2 inv=float2(sceneEV[int2(1,16)],sceneEV[int2(2,16)]);
    float ev=sceneEV[int2(0,16)];
    float y=dot(c,float3(.2126,.7152,.0722));
    float l=log2(max(y,.0015));
    float avg=sceneEV[int2(4,16)];
    float flat=sceneEV[int2(3,16)];
    float2 uv=clamp((p+.5)*inv*float2(32,16),.5,float2(31.5,15.5))/float2(32,17);
    float zone=sceneEV.SampleLevel(bilinear,uv,0);
    float diff=l-zone;
    float trust=(1-smoothstep(1.2,3.8,abs(diff)))*saturate(inv.x*65536);
    float localEV=clamp(.35*max(0,-5.05-zone-ev)-.39*max(0,zone+ev+1.12),-.95,.92);
    // Protect shadows under negative EV and bright signage under positive EV.
    float weight=ev<0 ? .24+.76*smoothstep(-6.8,-1.4,l) : 1-smoothstep(-4.8,-.25,l);
    float detail=flat*.23*clamp(l-avg,-1.55,1.55);
    float gain=ev*weight+localEV*trust+detail;
    // On low-contrast views, use world up, existing GTAO visibility and
    // distance for restrained shape cues. Never use stale depth, sky or HUD.
    [branch] if(flat>.01 && sceneEV[int2(5,16)]>0) {
        // ---> Chest-Software
        float z=depth[p];
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        float3 n=unpack(p);
        float3 up=float3(currentVP[0].z/viewport.z,currentVP[1].z/viewport.w,currentVP[3].z);
        float vertical=clamp(dot(n,up),-1,1);
        float v=visibility[int2(p/modes.x)];
        float distanceToEye=length(viewPos(p));
        float shape=.52*vertical-.23-1.25*(1-v)-.86*smoothstep(130,1350,distanceToEye);
        gain+=flat*shape*(z>0?1:0)*(1-smoothstep(.55,1.35,y));
    }
    gain*=smoothstep(.0001,.003,y);
    c*=exp2(gain);
    // Peak-based shoulder preserves channel ratios and saturated emergency lights.
    float peak=max(c.r,max(c.g,c.b));
    float x=max(peak-.575,0);
    float mapped=min(peak,.575)+.425*x/(x+.425);
    return c*(mapped/max(peak,1e-6));
}

#include "ssr.hlsl"
        // ---> Chest-Software
Texture3D<float4> cubeLut : register(t19);
float4 Grade(float4 sv:SV_Position):SV_Target {
    int2 p=int2(sv.xy);
    float4 base=src[p];
    float3 c=base.rgb;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(strength!=0) {
        float3 excess=clamp(radiance[p]-1,0,64);
        // GTAO has already darkened the clipped SDR scene. Restore the same
        // fraction of the excess or highlights break into bands at corners.
        [branch] if(strength<0 && sceneEV[int2(5,16)]>0 && any(excess>0)) {
            float vis=visibility[int2(p/modes.x)];
            float transmission=max(.25,1-ao.y*(1-vis));
            excess*=min(c,transmission)*smoothstep(.55,.93,c/transmission);
        } else excess*=smoothstep(.70,1,c);
    // ---> Chest-Software
        uint w,h;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        specBuffer.GetDimensions(w,h);
        [branch] if(w>0 && h>0 && depth[p]>0 && modes.x>0){
            // Edge-aware half-resolution reconstruction. Avoid bright leaks
            // from silhouettes into the floor or across door frames.
            float2 st=float2(p)*.5;
            int2 basePos=int2(floor(st));
            float z=depth[p];float3 n=unpack(p);
            float4 gathered=0;float weights=0;
        // ---> Chest-Software
            [unroll]for(int j=0;j<4;j++){
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                int2 q=min(basePos+int2(j&1,j>>1),int2(ceil(viewport.xy*.5))-1);
                int2 r=edge(2*q);
                float2 offset=abs(st-q);
                float weight=(1-.93*offset.x)*(1-.93*offset.y);
                weight*=saturate(1-abs(depth[r]-z)/max(2,.05*z))*saturate(4*dot(n,unpack(r))-3);
                gathered+=weight*specBuffer[q];weights+=weight;
            }
            gathered/=max(.05,weights);
            float vis=visibility[int2(p/modes.x)];
            c=c*(1-gathered.a)+gathered.rgb*vis;
        }
        c=(c+excess)*abs(strength);
        [branch] if(strength<0) c=photographic(c,p);
        else c=filmic(c);
                // ---> Chest-Software
    }
    float3 encoded=(c<=.0031308)?12.92*c:1.055*pow(abs(c),1/2.4)-.055;
    if(size.y>0) {
        float3 uv=(saturate(encoded)*(size.x-1)+.5)/size.x;
        encoded=lerp(encoded,cubeLut.SampleLevel(bilinear,uv,0).rgb,size.y);
    }
    if(exposure>0) encoded+=(blue[p&63]-.5)*(exposure/255);
    return float4(encoded,base.a);
}

#ifdef BUILD_VHS
#include "../stdshaders/scp_vhs_signal.hlsl"
#endif
