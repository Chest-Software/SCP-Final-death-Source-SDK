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
    c+=excess*smoothstep(.70,1,c);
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
Texture3D<float4> cubeLut : register(t19);
float4 Grade(float4 sv:SV_Position):SV_Target {
    int2 p=int2(sv.xy);
    float4 base=src[p];
    float3 c=base.rgb;
    if(strength>0) {
        float3 excess=clamp(radiance[p]-1,0,64)*smoothstep(.70,1,c);
        c=filmic((c+excess)*strength);
    }
    float3 encoded=(c<=.0031308)?12.92*c:1.055*pow(abs(c),1/2.4)-.055;
    if(size.y>0) {
        float3 uv=(saturate(encoded)*(size.x-1)+.5)/size.x;
        encoded=lerp(encoded,cubeLut.SampleLevel(bilinear,uv,0).rgb,size.y);
    }
    if(exposure>0) encoded+=(blue[p&63]-.5)*(exposure/255);
    return float4(encoded,base.a);
}
