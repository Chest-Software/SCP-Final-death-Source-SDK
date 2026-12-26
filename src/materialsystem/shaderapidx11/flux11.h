// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
namespace flux11 {
#include "flux11.inc"
template<typename T> using Ptr=Microsoft::WRL::ComPtr<T>;
struct Image {
 Ptr<ID3D11Texture2D> tex;
 Ptr<ID3D11ShaderResourceView> srv;
 Ptr<ID3D11UnorderedAccessView> uav;
 bool make(ID3D11Device*d,UINT w,UINT h,DXGI_FORMAT fmt,bool write=false){
 D3D11_TEXTURE2D_DESC t={}; t.Width=w;t.Height=h;t.ArraySize=t.SampleDesc.Count=t.MipLevels=1;t.Format=fmt;
 t.BindFlags=D3D11_BIND_SHADER_RESOURCE|(write?D3D11_BIND_UNORDERED_ACCESS:0);
 return SUCCEEDED(d->CreateTexture2D(&t,nullptr,&tex))&&SUCCEEDED(d->CreateShaderResourceView(tex.Get(),nullptr,&srv))&&
 (!write||SUCCEEDED(d->CreateUnorderedAccessView(tex.Get(),nullptr,&uav)));
 }
};
struct Engine {
 Ptr<ID3D11DeviceContext> ctx;
 Ptr<ID3D11ComputeShader> find,warp,zoom;
 Ptr<ID3D11ShaderResourceView> fg,sr;
 Ptr<ID3D11Buffer> cb;
 Ptr<ID3D11SamplerState> sampler;
 Image a,b,flow,mid,high,hud;
 UINT w=0,h=0,ow=0,oh=0,mode=0,sharp=10;
 ID3D11Device* owner=nullptr;
 bool useHUD=false;
 bool init(ID3D11Device*d,UINT x,UINT y,UINT X,UINT Y,bool overlay=false,bool bgra=false){
 if(!d||!x||!y||!X||!Y)return false;
 if(owner==d&&x==w&&y==h&&X==ow&&Y==oh&&overlay==useHUD)return true;
 *this={};
 auto weights=[&](const void* data,Ptr<ID3D11ShaderResourceView>&view){
 D3D11_BUFFER_DESC bd={};bd.ByteWidth=784;bd.BindFlags=D3D11_BIND_SHADER_RESOURCE;bd.Usage=D3D11_USAGE_IMMUTABLE;bd.StructureByteStride=16;bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
 D3D11_SUBRESOURCE_DATA src={data};Ptr<ID3D11Buffer> buf;
 D3D11_SHADER_RESOURCE_VIEW_DESC sd={};sd.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;sd.Buffer.NumElements=49;
 return SUCCEEDED(d->CreateBuffer(&bd,&src,&buf))&&SUCCEEDED(d->CreateShaderResourceView(buf.Get(),&sd,&view));
 };
 D3D11_BUFFER_DESC bd={};bd.ByteWidth=48;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
 D3D11_SAMPLER_DESC s={};s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;s.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;s.ComparisonFunc=D3D11_COMPARISON_ALWAYS;s.MaxAnisotropy=1;
 auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM,fmt=bgra?DXGI_FORMAT_B8G8R8A8_UNORM:rgba;
 if(FAILED(d->CreateDeferredContext(0,&ctx))||FAILED(d->CreateBuffer(&bd,nullptr,&cb))||
 FAILED(d->CreateSamplerState(&s,&sampler))||!weights(modelData,fg)||!weights(scaleData,sr)||
 FAILED(d->CreateComputeShader(EstimateData,sizeof EstimateData,nullptr,&find))||
 FAILED(d->CreateComputeShader(ResolveData,sizeof ResolveData,nullptr,&warp))||
 FAILED(d->CreateComputeShader(UpscaleData,sizeof UpscaleData,nullptr,&zoom))||
 !a.make(d,x,y,fmt)||!b.make(d,x,y,fmt)||!flow.make(d,(x+3)/4,(y+3)/4,DXGI_FORMAT_R16G16B16A16_FLOAT,true)||
 !mid.make(d,x,y,rgba,true)||!high.make(d,X,Y,rgba,true)||(overlay&&!hud.make(d,x,y,rgba)))return false;
 w=x;h=y;ow=X;oh=Y;useHUD=overlay;owner=d;return true;
 }
 void pass(int stage,UINT phase){
 UINT p[]={w,h,mode,0,0,0,4+4*mode,phase,ow,oh,sharp,UINT(useHUD)};
 ctx->UpdateSubresource(cb.Get(),0,nullptr,p,0,0);
 ctx->CSSetConstantBuffers(0,1,cb.GetAddressOf());ctx->CSSetSamplers(0,1,sampler.GetAddressOf());
 ID3D11ShaderResourceView* r[]={stage==2?mid.srv.Get():a.srv.Get(),b.srv.Get(),a.srv.Get(),stage==1?flow.srv.Get():nullptr,stage==2?sr.Get():fg.Get(),hud.srv.Get()};
 ctx->CSSetShaderResources(0,6,r);
 ID3D11UnorderedAccessView* u=stage==0?flow.uav.Get():stage==1?mid.uav.Get():high.uav.Get();
 ctx->CSSetUnorderedAccessViews(stage?1:0,1,&u,nullptr);
 ctx->CSSetShader(stage==0?find.Get():stage==1?warp.Get():zoom.Get(),nullptr,0);
 UINT tile=stage?8:mode?32:64;
 ctx->Dispatch(((stage==2?ow:w)+tile-1)/tile,((stage==2?oh:h)+tile-1)/tile,1);
 ctx->ClearState();
 }
 bool submit(ID3D11DeviceContext* immediate,ID3D11Texture2D*dst,UINT phase,bool first,bool upscale){
 if(phase<4){if(first)pass(0,phase);pass(1,phase);}
 if(upscale)pass(2,phase);
 ctx->CopyResource(dst,upscale?high.tex.Get():phase==4?b.tex.Get():mid.tex.Get());
 Ptr<ID3D11CommandList> list;
 if(FAILED(ctx->FinishCommandList(FALSE,&list)))return false;
 immediate->ExecuteCommandList(list.Get(),TRUE);return true;
 }
};
}
