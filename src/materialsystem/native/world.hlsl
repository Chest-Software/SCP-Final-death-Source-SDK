// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Match ShaderAPI's five-register Source vertex-light packing. The native
// model pass uses c57 for ranges and to distinguish a black ambient cube
// supplied by the engine from the neutral pre-level fallback.
struct ModelLight
{
    float4 colorAndDirectional;
    float4 directionAndSpot;
    float4 position;
    float4 cone;
    float4 attenuation;
};

cbuffer VertexConstants : register(b0)
{
    float4 cameraWorld : packoffset(c2);
    row_major float4x4 modelViewProjection : packoffset(c4);
    row_major float4x4 modelViewProjectionWithoutModel : packoffset(c8);
    float4 modelAmbientCube[6] : packoffset(c21);
    ModelLight modelLights[2] : packoffset(c27);
    float4 modelLighting : packoffset(c57);
    float4 modelPalette[159] : packoffset(c58);
};

struct Vertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 lightUV : TEXCOORD1;
    float3 worldPos : TEXCOORD2;
    float3 toEye : TEXCOORD3;
};

Vertex world_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float2 lightUV : TEXCOORD1)
{
    Vertex v;
    v.position = mul(modelViewProjection, float4(pos, 1));
    v.uv = uv;
    v.lightUV = lightUV;
    float4 p=float4(pos,1);
    v.worldPos=float3(dot(modelPalette[0],p),dot(modelPalette[1],p),dot(modelPalette[2],p));
    v.toEye=cameraWorld.xyz-v.worldPos;
    return v;
}

Texture2D base : register(t0);
Texture2D lighting : register(t1);
SamplerState baseSampler : register(s0);
SamplerState lightSampler : register(s1);

Texture2D normalTex:register(t2), mraoTex:register(t3), dirA:register(t4), dirB:register(t5), dirC:register(t6);
// Shared filter state. Match WorldLighting::probeCount and use t7..t15.
static const int ProbeCount = 9;
TextureCube reflectTex[ProbeCount] : register(t7);
SamplerState normalSam:register(s2), mraoSam:register(s3), reflectSam:register(s7);
struct Probe { float4 origin, center, invFade; };


float ProbeWeight(Probe p, float3 position)
{
    float3 delta = position - p.origin.xyz;
    float radial = saturate(1 - dot(delta, delta) * p.center.w);
    radial = p.origin.w > 0 ? radial : 0;
    // Fade over the outer fifth of the volume. The half-width is 2.5
    // fade widths. Include 16 units beyond the box for shared BSP edges.
    float3 d = abs(position - p.center.xyz);
    float3 border = smoothstep(0, 1, 2.5 + (16 - d) * p.invFade.xyz);
    return radial * radial * border.x * border.y * border.z;
}

// Intersect the reflected ray with the room in world space before
// looking up the captured direction. Infinite-distance sampling makes
// nearby ceiling lamps travel with the eye across a rough floor.
float3 RoomRay(Probe p, float3 position, float3 ray)
{
    float3 halfSize = 2.5 / max(p.invFade.xyz, 1e-6);
    float3 delta = clamp(position - p.center.xyz, -halfSize, halfSize);
    float3 t = (halfSize - delta * sign(ray)) / max(abs(ray), 1e-5);
    float travel = min(t.x, min(t.y, t.z));
    return p.center.xyz - p.origin.xyz + delta + ray * travel;
}

float ProbeLod(float levels, float roughness, float mipOffset)
{
    float last = levels - 1;
    return min(last, max(roughness * last, last + mipOffset));
}
float3 SafeUnit(float3 x, float3 fallback)
{
    float l=dot(x,x); return l>1e-8 ? x*rsqrt(max(l,1e-8)) : fallback;
}
// Match the PBR material's GGX variance filter. The length lost before
// normalizing contains information about subpixel normals in the selected mip.
float FilterRoughness(float roughness, float3 meanNormal, float3 normal)
{
    roughness = max(0.09, roughness);
    float2 dr = float2(ddx(roughness), ddy(roughness));
    float alpha = saturate(roughness * roughness + dot(dr, dr) / 12);
    float3 dx = ddx(normal), dy = ddy(normal);
    float variance = max(0, 0.98 - dot(meanNormal, meanNormal));
    float kernel = (dot(dx, dx) + dot(dy, dy)) / 12 + variance * 0.125;
    return sqrt(sqrt(saturate(alpha * alpha + min(kernel, 0.0225))));
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Target 0 retains the normal sRGB scene. When bound, the floating-point
// second target preserves pre-clamp light for the photographic pass.
struct LitPixel {
    float4 scene : SV_Target0;
    float4 radiance : SV_Target1;
    float4 gloss : SV_Target2;
};
LitPixel litPixel(float4 c) {
    LitPixel p;
    p.scene=c;
    p.gloss=float4(0,0,0,c.a);
    p.radiance=float4(clamp(c.rgb,0,64),c.a);
    return p;
}

struct LocalLight {
    float4 position,energy,axis,lo,hi,extra;
};
cbuffer LocalLights : register(b0)
{
// ---> Chest-Software

    float4 uiModulation : packoffset(c0);
    // x bits select vertex RGB (1) and alpha-only texture (2),
    // y selects vertex alpha, z is alpha-test reference (-1 to skip),
    // w selects source alpha rather than opaque output.
    float4 uiOptions : packoffset(c1);

    float4 brushOpts : packoffset(c2);
    Probe probes[ProbeCount] : packoffset(c3);
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
};
struct ShadowBody {float4 center,extent;};
cbuffer ForwardGrid : register(b3) {
    float4 localInfo,gridViewport,options;
    LocalLight localLamps[96];
    uint4 tileList[144];
    ShadowBody bodies[16];
    float4 lightTint[96];
    uint4 lightCells[3072];
};

// Analytic, soft visibility against moving bounds. Use a vertical capsule
// for characters and a slab intersection with a penumbra for moving props.
float BodyVisibility(float3 p,float3 ray,float lengthRay,LocalLight l,bool model){
    uint bits=(uint)l.extra.x;
    float visibility=1;
    [loop] while(bits){
        uint j=firstbitlow(bits);bits&=bits-1;
        ShadowBody b=bodies[j];
        float3 offset=b.center.xyz-p;
        float3 size=b.extent.xyz;
        if(model && all(abs(offset)<size+2))continue;
        float t=dot(offset,ray);
        if(t<=0 || t>=lengthRay)continue;
        float blur=1.7+min(.46,(5+l.hi.w*.36)/max(12,lengthRay-t))*t;
        float edge;
        if(b.center.w>0){
            float radius=max(2,min(size.x,size.y)*.68);
            float height=max(0,size.z-radius);
            float h=clamp((ray.z*t-offset.z)/max(.0001,1-ray.z*ray.z),-height,height);
            offset.z+=h;
            edge=length(offset-ray*clamp(dot(offset,ray),0,lengthRay))-radius;
        }else{
            float3 inv=rcp(lerp(-1.,1.,step(0,ray))*max(.00001,abs(ray)));
            float3 mid=offset*inv,rad=size*abs(inv);
            float3 lo=mid-rad,hi=mid+rad;
            float enter=max(max(lo.x,lo.y),lo.z),leave=min(min(hi.x,hi.y),hi.z);
            float3 q=abs(offset-ray*clamp((enter+leave)*.5,0,lengthRay))-size;
            edge=max(q.x,max(q.y,q.z));
        }
        visibility=min(visibility,.19+.81*smoothstep(-blur,blur,edge));
    }
    return visibility;
}
void AccumulateLamp(float3 normal,float3 eye,float3 energy,float gloss,bool model,
                    float3 L,float d2,float fade,float invRange2,
                    inout float3 direct,inout float3 shine){
    float nl=saturate(dot(normal,L));
    float fall=fade*fade/(.16+7*d2*invRange2);
    direct+=energy*(fall*(.045+.955*nl)+.024*fade*fade);
    if(nl<=0)return;
    float3 H=(L+eye)*rsqrt(max(1e-7,dot(L+eye,L+eye)));
    float spec=pow(saturate(dot(normal,H)),36+225*gloss);
    float f=1-saturate(dot(eye,H));
    float F=.042+.88*(f*f)*(f*f)*f;
    shine+=energy*(spec*F*fall*(.56+5.2*gloss)*saturate(nl*4));
    if(!model && d2<1024)shine+=energy*(.56*exp2(-.008*d2)*nl);
}
float3 ShadeLocal(float3 p,float3 normal,float3 eye,float3 albedo,float rough,float3 original,bool model,float2 pixel,float floorMask){
    const bool baked=localInfo.x<.5;
    float3 ambient=float3(.005,.008,.011);
    float3 fill=min(original,albedo*1.15)*(localInfo.z>.5?.115:.65);
    if(options.w>0){
        fill*=.014;
        ambient*=.24;
    }
    float3 rgb=albedo*ambient+fill;
    float3 direct=0,shine=0;
    float gloss=1-rough;
    float nv=saturate(dot(eye,normal));
    float floorF=floorMask*(.045+.65*pow(1-nv,5));
    int2 tile=clamp(int2((pixel-gridViewport.xy)*gridViewport.zw),0,int2(15,8));
    uint4 bin=tileList[tile.x+16*tile.y];
    // Same 16 x 16 x 12 grid as BinLights. Edge cells include distant geometry.
    [branch]if(localLamps[1].extra.y>0){
        float3 relative=p-localLamps[0].extra.yzw;
        uint3 cell=uint3(clamp(float3(8,8,6)+relative*float3(1./64,1./64,1./40),0,float3(15,15,11)));
        bin.xyz&=lightCells[cell.x+16*cell.y+256*cell.z].xyz;
    }
    [loop]for(uint bank=0;bank<(baked?1u:3u);bank++){
      uint bits=bin[bank];
      [loop]while(bits){
        uint i=bank*32+firstbitlow(bits);bits&=bits-1;
        LocalLight l=localLamps[i];
        float3 center=l.position.xyz-p;
        float range2=l.position.w*l.position.w;
        float center2=dot(center,center);
        float3 outside=max(l.lo.xyz-p,p-l.hi.xyz);
        float boundary=max(outside.x,max(outside.y,outside.z));
        if(center2>=range2 || boundary>12 || ((int)l.lo.w & (model?2:1)))continue;
        float invDist=rsqrt(max(.0001,center2));
        float3 direction=center*invDist;
        float cone=1;
        if(l.energy.w>=-1){
            float cosAngle=dot(-direction,l.axis.xyz);
            cone=smoothstep(l.energy.w,max(l.energy.w+.001,l.axis.w),cosAngle);
        }
        if(cone<=0)continue;
        float trans=cone*(1-smoothstep(1,12,boundary));
        if(localInfo.w>0 && l.extra.x>0)trans*=BodyVisibility(p,direction,rcp(invDist),l,model);
        float3 energy=lightTint[i].rgb;
        // The polished floor still reflects light sources with SSR off.
        // Share the existing light bins, room bounds and cone attenuation.
        // The tight core follows the normal map, the shoulder softens at
        // grazing angles. No screen trace or change to baked diffuse light.
        if(floorMask>0 && center.z>12){
            float3 H=SafeUnit(direction+eye,normal);
            float nh=saturate(dot(normal,H));
            float fade=saturate(4*(1-center2/range2));
            float lobe=pow(nh,42+125*gloss);
            float glint=lobe*(1.2+5.5*lobe*lobe*lobe);
            shine+=energy*(trans*fade*fade*floorF*glint*saturate(direction.z*5));
        }
        if(baked)continue;
        float angular=l.hi.w*invDist;
        // Point bulbs and small projected strips need just one evaluation.
        // Reuse the cone direction and distance for the centre sample.
        [branch]if(angular<=.135){
            float invRange2=lightTint[i].w;
            float3 L=center2>=.001?direction:center*rsqrt(.001);
            AccumulateLamp(normal,eye,energy*trans,gloss,model,L,center2,
                           saturate(1-center2*invRange2),invRange2,direct,shine);
            continue;
        }
        // Integrate an elongated emitter, oriented by entity angles.
        float3 axis=l.energy.w>=-1?SafeUnit(cross(l.axis.xyz,float3(0,0,1)),float3(1,0,0)):l.axis.xyz;
        // Two Gauss nodes integrate the length of a fixture. Collapse
        // smoothly to its centre as the apparent size becomes small.
        float halfSpan=l.hi.w*.57735027*smoothstep(.135,.20,angular);
        energy*=trans*.5;
        float invRange2=lightTint[i].w;
        [unroll(2)]for(int k=0;k<2;k++){
            float3 delta=center+axis*(k?halfSpan:-halfSpan);
            float d2=dot(delta,delta);
            float3 L=delta*rsqrt(max(.001,d2));
            float fade=saturate(1-d2*invRange2);
            AccumulateLamp(normal,eye,energy,gloss,model,L,d2,fade,invRange2,direct,shine);
        }
      }
    }
    if(baked)return original+shine;
    float peak=max(direct.x,max(direct.y,direct.z));
    if(options.z>0){
        float scale=1/(1+.25*max(0,peak-1));
        scale+=.22*(1-smoothstep(.02,.24,peak));
        direct*=scale;
        shine*=rsqrt(1+.22*max(0,peak-2));
    }
    return rgb+albedo*direct+shine;
}
LitPixel world_ps(Vertex v)
// ---> Chest-Software
{
    float3 albedo=base.Sample(baseSampler,v.uv).rgb;
    float3 light=lighting.SampleLevel(lightSampler,v.lightUV,0).rgb;
    float3 meanNormal = float3(0, 0, 1);
    if (brushOpts.x > 0)
    {
        // Elongated footprints leave high-contrast normal ridges unresolved
        // at grazing angles. Widen only the normal filter by up to 0.8 mip.
        // Twice the area / squared axis lengths is 1 for a square, 0 at grazing.
        uint width, height;
        normalTex.GetDimensions(width, height);
        float2 du = ddx(v.uv) * float2(width, height);
        float2 dv = ddy(v.uv) * float2(width, height);
        float area = abs(du.x * dv.y - du.y * dv.x);
        float shape = 2 * area / max(dot(du, du) + dot(dv, dv), 1e-14);
        float bias = brushOpts.w >= 1 ? 0.8 * (1 - smoothstep(0.25, 0.8, shape)) : 0;
        meanNormal = normalTex.SampleBias(normalSam, v.uv, bias).xyz * 2 - 1;
    }
    float3 n = SafeUnit(meanNormal, float3(0, 0, 1));
    if (brushOpts.z>0 && brushOpts.x>0)
    {
        float4 a=dirA.SampleLevel(lightSampler,v.lightUV,0);
        float3 b=dirB.SampleLevel(lightSampler,v.lightUV,0).rgb;
        float3 c=dirC.SampleLevel(lightSampler,v.lightUV,0).rgb;
        float3 w=saturate(float3(dot(n,float3(.8164966,0,.5773503)),
                       dot(n,float3(-.4082483,.7071068,.5773503)),
                       dot(n,float3(-.4082483,-.7071068,.5773503))));
        w*=w; w/=max(dot(w,float3(1,1,1)),1e-5);
        light=lerp(light,a.rgb*w.x+b*w.y+c*w.z,saturate(a.a));
    }
    float3 mrao=brushOpts.y>0 ? saturate(mraoTex.Sample(mraoSam,v.uv).rgb) : float3(0,1,1);
    float3 result=albedo*light;
    // Reflections require a real map-provided or explicitly named cube. Do
    // not substitute a sky outdoors or invent a directional light indoors.
    if (brushOpts.w>=1)
    {
        // Use camera-relative positions to keep derivatives precise in large maps.
        float3 dp1 = -ddx(v.toEye), dp2 = -ddy(v.toEye);
        float2 dt1 = ddx(v.uv), dt2 = ddy(v.uv);
        float det = dt1.x * dt2.y - dt1.y * dt2.x;
        // A fixed UV-area threshold makes reflections pop with resolution.
        // Keep derivatives outside divergent control flow on degenerate UVs.
        bool valid = det * det > 1e-8 * dot(dt1, dt1) * dot(dt2, dt2);
        float invDet = valid ? rcp(det) : 0;
        float3 eye = SafeUnit(v.toEye, float3(0, 0, 1));
        float3 face = SafeUnit(cross(dp1, dp2), float3(0, 0, 1));
        if (dot(face, eye) < 0) face = -face;
        float3 tangent = SafeUnit((dp1 * dt2.y - dp2 * dt1.y) * invDet, float3(1, 0, 0));
        float3 b0 = (dp2 * dt1.x - dp1 * dt2.x) * invDet;
        float3 bitangent = SafeUnit(cross(face, tangent), float3(0, 1, 0));
        if (dot(bitangent, b0) < 0) bitangent = -bitangent;
        float3 wn = SafeUnit(tangent * n.x + bitangent * n.y + face * n.z, face);

        float roughness = FilterRoughness(mrao.g, meanNormal, wn);
        float3 f0 = lerp(float3(.04, .04, .04), albedo, mrao.r);
        // Filter the reflection normal on rough dielectrics. Sharp normal
        // changes at grout lines should not turn into tiny mirror facets.
        // Leave the normal used for directional lightmaps untouched.
        float broad = probes[0].origin.w > 0 ? roughness * roughness * (1 - mrao.r) : 0;
        float3 specNormal = SafeUnit(lerp(wn, face, saturate(1.35 * broad)), face);
        float3 fresnel = f0 + (max(1 - roughness, f0) - f0) * pow(1 - saturate(dot(specNormal, eye)), 5);
        fresnel = lerp(fresnel, f0, saturate(1.7 * broad));
        float3 ray = lerp(reflect(-eye, specNormal), specNormal, broad);
        // A roughness-only LOD undersamples moving highlights. Also cover the
        // reflected pixel's angular footprint, including normal map gradients.
        float3 rx = ddx(ray), ry = ddy(ray);
        float footprint = max(dot(rx, rx), dot(ry, ry));
        float mipOffset = 0.5 * log2(max(1e-10, 0.25 * footprint));
        float lod = ProbeLod(brushOpts.w, roughness, mipOffset);
        float3 reflected = 0;
        float coverage = 1;
        if (probes[0].origin.w > 0)
        {
            float weight = ProbeWeight(probes[0], v.worldPos);
            float3 dir = RoomRay(probes[0], v.worldPos, ray);
            float3 sum = reflectTex[0].SampleLevel(reflectSam, dir, lod).rgb * weight;
            [unroll] for (int i = 1; i < ProbeCount; ++i)
            {
                float w = ProbeWeight(probes[i], v.worldPos);
                [branch] if (w > 0)
                {
                    float level = ProbeLod(probes[i].origin.w, roughness, mipOffset);
                    float3 localRay = RoomRay(probes[i], v.worldPos, ray);
                    sum += reflectTex[i].SampleLevel(reflectSam, localRay, level).rgb * w;
                    weight += w;
                }
            }
            // At the outer edge of all volumes return smoothly to baked
            // lighting. Switching back to a face-local probe makes a hard seam.
            coverage = smoothstep(0, .025, weight);
            reflected = sum / max(1e-6, weight);
        }
        else reflected = reflectTex[0].SampleLevel(reflectSam, ray, lod).rgb;
        float3 shaded = result * (1 - fresnel) * (1 - mrao.r) + reflected * fresnel;
        if (valid) result = lerp(result, shaded, coverage);
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    float ceiling=0;
    bool relight=localInfo.x>.5 && (localInfo.y>0 || localInfo.z>.5);
    bool glints=brushOpts.y>0 && localInfo.y>0 && (localInfo.x<.5 || localInfo.x>1.5);
    if(relight || glints){
        float3 dx=-ddx(v.toEye),dy=-ddy(v.toEye);
    // ---> Chest-Software
        float3 eye=SafeUnit(v.toEye,float3(0,0,1));
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        float3 face=SafeUnit(cross(dx,dy),float3(0,0,1));
        // ---> Chest-Software
        if(dot(face,eye)<0) face=-face;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        float2 a=ddx(v.uv),b=ddy(v.uv);
        float sg=sign(a.x*b.y-b.x*a.y);
        float3 T=SafeUnit((dx*b.y-dy*a.y)*sg,float3(0,0,0));
        float3 B=SafeUnit((dy*a.x-dx*b.x)*sg,float3(0,0,0));
        float3 N=SafeUnit(face*max(.3,n.z)+.67*(T*n.x+B*n.y),face);
        float floorMask=glints?smoothstep(.84,.98,face.z)*smoothstep(.8,1,n.z)
            *smoothstep(.09,.35,1.07-mrao.g+.25*mrao.r):0;
        [branch]if(relight || floorMask>0)
            result=ShadeLocal(v.worldPos,N,eye,albedo,mrao.g,result,false,v.position.xy,floorMask);
        ceiling=step(.7,-face.z);
    }
    LitPixel output=litPixel(float4(result*mrao.b,1));
    // A material mask, independent of the map and the camera. Dampen
    // grout and steep normal detail. Models and UI never request SSR.
    float gloss=brushOpts.y>0 ? saturate(1.07-mrao.g+.25*mrao.r) : .095;
    output.gloss.x=(1-ceiling)*gloss*mrao.b*smoothstep(.74,1,n.z);
    return output;
        // ---> Chest-Software
}

// The same native pass serves VGUI glyphs, sprites, and unlit surfaces.
// Separate VS entries keep both Source mesh layouts valid.
struct UiVertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

UiVertex ui_color_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float4 color : COLOR0)
{
    UiVertex v;
    v.position = mul(modelViewProjection, float4(pos, 1));
    v.uv = uv;
    v.color = color;
    return v;
}

UiVertex ui_vs(float3 pos : POSITION, float2 uv : TEXCOORD0)
{
    return ui_color_vs(pos, uv, float4(1, 1, 1, 1));
}

// Vertex and pixel constants bind independently despite sharing slot b0.

float4 ui_ps(UiVertex v) : SV_Target
{
    const float4 texel = base.Sample(baseSampler, v.uv);
    const uint flags = (uint)uiOptions.x;
    const float3 color = (flags & 2) ? float3(1,1,1) : texel.rgb;
    const float3 rgb = color * uiModulation.rgb * ((flags & 1) ? v.color.rgb : float3(1,1,1));
    const float alpha = texel.a * uiModulation.a * lerp(1, v.color.a, uiOptions.y);
    clip(alpha - uiOptions.z);
    return float4(rgb, lerp(1, alpha, uiOptions.w));
}

float4 shadow_ps(UiVertex v) : SV_Target
{
    // The engine provides atlas UVs and a per-vertex fade amount. Sample
    // one texel along each diagonal, independent of atlas resolution.
    float coverage = base.SampleLevel(baseSampler, v.uv, 0).a;
    coverage += base.SampleLevel(baseSampler, v.uv, 0, int2( 1, 1)).a;
    coverage += base.SampleLevel(baseSampler, v.uv, 0, int2(-1, 1)).a;
    coverage += base.SampleLevel(baseSampler, v.uv, 0, int2( 1,-1)).a;
    coverage += base.SampleLevel(baseSampler, v.uv, 0, int2(-1,-1)).a;
    coverage = saturate(coverage * .2 - v.color.a) * uiModulation.a;
    return float4(lerp(float3(1,1,1), uiModulation.rgb, coverage), 1);
}

struct ModelVertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 irradiance : TEXCOORD2;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    float3 world : TEXCOORD3;
    float3 normalWS : TEXCOORD4;
    float3 toEye : TEXCOORD5;
    // ---> Chest-Software
};

// Source packs signed XY on the octahedron and stores the hemisphere in X.
// Only the two normal bytes are needed here; Z/W encode the tangent.
float3 DecodeModelNormal(uint2 packed)
{
    float2 p = (float2)packed;
    bool2 lowerHalf = p < 128.0;
    float2 oct = abs(p - 128.0) - float2(lowerHalf);
    bool2 negative = oct < 64.0;
    float2 xy = (abs(oct - 64.0) - float2(negative)) / 63.0;
    return normalize(float3(xy * (1.0 - 2.0 * float2(negative)),
                            (1.0 - xy.x - xy.y) * (lowerHalf.x ? -1.0 : 1.0)));
}

float3 ModelAmbient(float3 normal, bool hasBakedLight)
{
    if (modelLighting.z == 0.0) return hasBakedLight ? 0.0 : float3(1.0, 1.0, 1.0);
    float3 w = normal * normal;
    float3 ambient = w.x * modelAmbientCube[normal.x < 0.0 ? 1 : 0].rgb
                   + w.y * modelAmbientCube[normal.y < 0.0 ? 3 : 2].rgb
                   + w.z * modelAmbientCube[normal.z < 0.0 ? 5 : 4].rgb;
    return max(ambient, 0.0);
}

float3 ModelUnitVector(float3 v)
{
    return v * rsqrt(max(dot(v, v), 1e-8));
}

float3 ModelIrradiance(float3 worldPosition, float3 worldNormal, float3 bakedColor, bool hasBakedLight)
{
    const float3 normal = ModelUnitVector(worldNormal);
    float3 result = ModelAmbient(normal, hasBakedLight);
    if (hasBakedLight)
    {
        // Baked studio vertex RGB is gamma encoded and pre-divided by overbright.
        result += pow(max(bakedColor * modelLighting.w, 0.0), 2.2);
    }
    [unroll] for (int i = 0; i < 2; ++i)
    {
        const ModelLight light = modelLights[i];
        if (!any(light.colorAndDirectional.rgb > 0.0))
            continue;

        // The studio GPU path supplies a directional light's travel direction.
        float3 towardsLight = 0.0;
        float falloff = 1.0;
        if (light.colorAndDirectional.w != 0.0)
        {
            towardsLight = -ModelUnitVector(light.directionAndSpot.xyz);
        }
        else
        {
            const float3 delta = light.position.xyz - worldPosition;
            const float distanceSquared = dot(delta, delta);
            const float range = modelLighting[i];
            if (range > 0.0 && distanceSquared >= range * range)
                continue;
            const float distance = sqrt(distanceSquared);
            towardsLight = ModelUnitVector(delta);
            const float denominator = dot(light.attenuation.xyz, float3(1.0, distance, distanceSquared));
            falloff = rcp(max(0.0001, denominator));

            if (light.directionAndSpot.w != 0.0)
            {
                const float cone = dot(ModelUnitVector(light.directionAndSpot.xyz), -towardsLight);
                if (cone <= light.cone.z)
                    continue;
                const float fraction = saturate((cone - light.cone.z) * light.cone.w);
                falloff *= light.cone.x > 0.0 ? pow(fraction, light.cone.x) : fraction;
            }
        }
        result += light.colorAndDirectional.rgb * (saturate(dot(normal, towardsLight)) * falloff);
    }
    return result;
}

float3 ModelTransform(float4 value, uint row)
{
    return float3(dot(modelPalette[row], value), dot(modelPalette[row+1], value),
                  dot(modelPalette[row+2], value));
}

ModelVertex StaticModel(float3 pos, float2 uv, float3 normal, float3 bakedColor, bool hasBakedLight)
{
    ModelVertex v;
    v.position = mul(modelViewProjection, float4(pos, 1));
    v.uv = uv;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    v.world = ModelTransform(float4(pos,1),0);
    v.normalWS = ModelTransform(float4(normal,0),0);
    v.toEye = cameraWorld.xyz-v.world;
    v.irradiance = ModelIrradiance(v.world,v.normalWS, bakedColor, hasBakedLight);
    // ---> Chest-Software
    return v;
}

ModelVertex SkinnedModel(float3 pos, float2 uv, float3 normal, float2 explicitWeights, float4 packedIndices,
                         float3 bakedColor, bool hasBakedLight)
{
    // D3DCOLOR stream ordering is reversed by the normalized BGRA input.
    uint3 rows = min((uint3)round(packedIndices.zyx * 255.0), uint3(52,52,52)) * 3;
    float2 first = saturate(explicitWeights);
    float3 weights = float3(first, max(0.0, 1.0 - first.x - first.y));
    weights /= max(1e-6, weights.x + weights.y + weights.z);
    float3 world = 0.0, n = 0.0;
    [unroll] for (uint i = 0; i < 3; ++i)
    {
        world += ModelTransform(float4(pos, 1), rows[i]) * weights[i];
        n += ModelTransform(float4(normal, 0), rows[i]) * weights[i];
    }
    ModelVertex v;
    v.position = mul(modelViewProjectionWithoutModel, float4(world, 1));
    v.uv = uv;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    v.world = world;
    v.normalWS = n;
    v.toEye = cameraWorld.xyz-world;
    // ---> Chest-Software
    v.irradiance = ModelIrradiance(world, n, bakedColor, hasBakedLight);
    return v;
}

ModelVertex model_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL)
{
    return StaticModel(pos, uv, normal, 0.0, false);
}

ModelVertex model_packed_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, uint4 normal : NORMAL)
{
    return StaticModel(pos, uv, DecodeModelNormal(normal.xy), 0.0, false);
}

ModelVertex model_skin_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL,
                          float2 weights : BLENDWEIGHT, float4 indices : BLENDINDICES)
{
    return SkinnedModel(pos, uv, normal, weights, indices, 0.0, false);
}

ModelVertex model_packed_skin_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, uint4 normal : NORMAL,
                                 int2 weights : BLENDWEIGHT, float4 indices : BLENDINDICES)
{
    return SkinnedModel(pos, uv, DecodeModelNormal(normal.xy), (float2(weights) + 1.0) / 32768.0, indices, 0.0, false);
}

ModelVertex model_baked_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL,
                            float4 baked : COLOR1)
{
    return StaticModel(pos, uv, normal, baked.rgb, true);
}

ModelVertex model_packed_baked_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, uint4 normal : NORMAL,
                                   float4 baked : COLOR1)
{
    return StaticModel(pos, uv, DecodeModelNormal(normal.xy), baked.rgb, true);
}

ModelVertex model_skin_baked_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL,
                                 float2 weights : BLENDWEIGHT, float4 indices : BLENDINDICES, float4 baked : COLOR1)
{
    return SkinnedModel(pos, uv, normal, weights, indices, baked.rgb, true);
}

ModelVertex model_packed_skin_baked_vs(float3 pos : POSITION, float2 uv : TEXCOORD0, uint4 normal : NORMAL,
                                       int2 weights : BLENDWEIGHT, float4 indices : BLENDINDICES, float4 baked : COLOR1)
{
    return SkinnedModel(pos, uv, DecodeModelNormal(normal.xy), (float2(weights) + 1.0) / 32768.0, indices,
        baked.rgb, true);
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
LitPixel model_ps(ModelVertex v)
// ---> Chest-Software
{
    const float4 texel = base.Sample(baseSampler, v.uv);
    const float alpha = texel.a * uiModulation.a;
    clip(alpha - uiOptions.z);
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    float3 albedo=texel.rgb*uiModulation.rgb;
    float3 rgb=albedo*v.irradiance;
    if(localInfo.x>.5 && (localInfo.y>0 || localInfo.z>.5))
        rgb=ShadeLocal(v.world,ModelUnitVector(v.normalWS),ModelUnitVector(v.toEye),albedo,.76,rgb,true,v.position.xy,0);
    return litPixel(float4(rgb, lerp(1, alpha, uiOptions.w)));
    // ---> Chest-Software
}
