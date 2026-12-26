// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Linked into the additive projected-light PS by DXUP. Input and output
// registers are relocated by compile_contact.ps1. Reserve b0 c240..246.
cbuffer Contact : register(b0)
{
    row_major float4x4 vp : packoffset(c240);
    float4 light : packoffset(c244); // position, distance
    float4 settings : packoffset(c245); // thickness, bias, intensity, steps
    float4 view : packoffset(c246); // viewport, depth A + B / clip.w
};
#if MULTISAMPLE
Texture2DMS<float> scene : register(t16);
#else
Texture2D<float> scene : register(t16);
#endif

float ContactPS(float3 world : TEXCOORD0) : SV_Target
{
    float3 delta = light.xyz - world;
    float d = max(length(delta), 0.001);
    float4 origin = mul(vp, float4(world,1));
    float4 segment = mul(vp, float4(delta * min(light.w / d, 0.98),0));
    float2 start = (origin.xy / max(origin.w,0.001) * float2(.5,-.5) + .5) * view.xy;
    // Compare against the local receiver plane in device depth, where planar
    // triangles are linear in screen space. Reject hits on the same slope.
    float receiver = origin.z/max(origin.w,.001);
    float2 slope = float2(ddx(receiver),ddy(receiver));
    float2 limit = view.xy - 1;
    float hit = 0;
    float stride = rcp(settings.w);
    [loop] for (int i=1; i<=int(settings.w); ++i)
    {
        float t = i * stride;
        float4 clip = origin + segment*t;
        if (clip.w <= 0.001 || clip.z < 0 || clip.z >= clip.w) break;
        float2 p = (clip.xy/clip.w * float2(.5,-.5) + .5) * view.xy;
        float2 border = min(p,limit-p);
        if (min(border.x,border.y) < 0) break;
        float2 travel = abs(p-start);
        if (max(travel.x,travel.y)<1.25) continue;
#if MULTISAMPLE
        float raw = scene.Load(int2(p),0);
#else
        float raw = scene.Load(int3(p,0));
#endif
        float plane = receiver + dot(slope, floor(p)+.5-start);
        float tolerance = 2e-7 + min(0.0001,abs(slope.x)+abs(slope.y))*.5;
        if (raw>=1 || abs(raw-plane)<tolerance) continue;
        float z = abs(view.w) / max(abs(raw-view.z),1e-8);
        float gap = clip.w-z-settings.y;
        float u = gap/settings.x;
        float weight = saturate(min(u*5,(1-u)*3)) * saturate(min(border.x,border.y)*.125);
        hit = max(hit, weight*(1-t*.65));
    }
    return 1-settings.z*hit;
}
