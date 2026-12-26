// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#define A_GPU 1
#define A_HLSL 1
#include "../../thirdparty/fsr1/ffx_a.h"
#define FSR_EASU_F 1
#define FSR_RCAS_F 1
#include "../../thirdparty/fsr1/ffx_fsr1.h"
Texture2D<float4> src : register(t0);
SamplerState edge : register(s0);
RWTexture2D<float4> dest : register(u0);
cbuffer Sizes : register(b0) { uint2 low; uint2 high; };
float4 FsrEasuRF(float2 p){return src.GatherRed(edge,p);}
float4 FsrEasuGF(float2 p){return src.GatherGreen(edge,p);}
float4 FsrEasuBF(float2 p){return src.GatherBlue(edge,p);}
float4 FsrRcasLoadF(int2 p){return src.Load(int3(clamp(p,0,int2(high)-1),0));}
void FsrRcasInputF(inout float r,inout float g,inout float b){}
[numthreads(8,8,1)]
void Easu(uint3 tid:SV_DispatchThreadID){
 if(any(tid.xy>=high))return;
 uint4 a,b,c,d; float3 rgb;
 FsrEasuCon(a,b,c,d,low.x,low.y,low.x,low.y,high.x,high.y);
 FsrEasuF(rgb,tid.xy,a,b,c,d);
 dest[tid.xy]=float4(rgb,1);
}
[numthreads(8,8,1)]
void Rcas(uint3 tid:SV_DispatchThreadID){
 if(any(tid.xy>=high))return;
 uint4 a; float3 rgb;
 FsrRcasCon(a,0.5);
 FsrRcasF(rgb.r,rgb.g,rgb.b,tid.xy,a);
 dest[tid.xy]=float4(rgb,1);
}
