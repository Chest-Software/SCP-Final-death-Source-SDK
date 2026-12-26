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
cbuffer BrushConstants : register(b0)
{
    float4 brushOpts : packoffset(c2);
    Probe probes[ProbeCount] : packoffset(c3);
};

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

float4 world_ps(Vertex v) : SV_Target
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
    return float4(result*mrao.b,1);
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
cbuffer UiConstants : register(b0)
{
    float4 uiModulation : packoffset(c0);
    // x bits select vertex RGB (1) and alpha-only texture (2),
    // y selects vertex alpha, z is alpha-test reference (-1 to skip),
    // w selects source alpha rather than opaque output.
    float4 uiOptions : packoffset(c1);
};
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
    v.irradiance = ModelIrradiance(ModelTransform(float4(pos, 1), 0), ModelTransform(float4(normal, 0), 0), bakedColor, hasBakedLight);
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

float4 model_ps(ModelVertex v) : SV_Target
{
    const float4 texel = base.Sample(baseSampler, v.uv);
    const float alpha = texel.a * uiModulation.a;
    clip(alpha - uiOptions.z);
    return float4(texel.rgb * uiModulation.rgb * v.irradiance, lerp(1, alpha, uiOptions.w));
}
