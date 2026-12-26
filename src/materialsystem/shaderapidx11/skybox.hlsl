// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// LDR sky faces use the same c4-c7 transform as the world geometry.
cbuffer VertexConstants : register(b0)
{
    row_major float4x4 modelViewProjection : packoffset(c4);
};

struct SkyVertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

SkyVertex SkyVS(float3 position : POSITION, float2 uv : TEXCOORD0)
{
    SkyVertex output;
    output.position = mul(modelViewProjection, float4(position, 1));
    output.uv = uv;
    return output;
}

Texture2D skyFace : register(t0);
SamplerState skySampler : register(s0);

float4 SkyPS(SkyVertex input) : SV_Target
{
    return float4(skyFace.Sample(skySampler, input.uv).rgb, 1);
}
