// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "d3d11_device.h"
#include "fsr_Easu.inc"
#include "fsr_Rcas.inc"

namespace scp::dx11
{
class Fsr1
{
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11ComputeShader> easu, rcas;
    Ptr<ID3D11Texture2D> input, temp, output;
    Ptr<ID3D11ShaderResourceView> source, upscaled;
    Ptr<ID3D11UnorderedAccessView> intermediate, result;
    Ptr<ID3D11SamplerState> sampler;
    Ptr<ID3D11Buffer> constants;
    Ptr<ID3D11DeviceContext> commands;
    UINT width = 0, height = 0, lowW = 0, lowH = 0;

    bool PrepareInput(ID3D11Device* gpu, UINT w, UINT h, UINT x, UINT y)
    {
        // Commit the new viewport only after all three allocations succeed.
        Ptr<ID3D11Texture2D> texture;
        Ptr<ID3D11ShaderResourceView> view;
        Ptr<ID3D11Buffer> buffer;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=x; t.Height=y; t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        UINT dims[]={x,y,w,h};
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=sizeof(dims); b.Usage=D3D11_USAGE_IMMUTABLE; b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA init{dims};
        if (FAILED(gpu->CreateTexture2D(&t,nullptr,&texture)) ||
            FAILED(gpu->CreateShaderResourceView(texture.Get(),nullptr,&view)) ||
            FAILED(gpu->CreateBuffer(&b,&init,&buffer))) return false;
        input.Swap(texture);
        source.Swap(view);
        constants.Swap(buffer);
        lowW=x; lowH=y;
        return true;
    }

    bool Prepare(ID3D11Device* gpu, UINT w, UINT h, UINT x, UINT y)
    {
        if (width==w && height==h)
            return (lowW==x && lowH==y) || PrepareInput(gpu,w,h,x,y);
        *this = {};
        if (!PrepareInput(gpu,w,h,x,y)) return false;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=w; t.Height=h; t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        t.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
        if (FAILED(gpu->CreateTexture2D(&t,nullptr,&temp)) ||
            FAILED(gpu->CreateTexture2D(&t,nullptr,&output)) ||
            FAILED(gpu->CreateShaderResourceView(temp.Get(),nullptr,&upscaled)) ||
            FAILED(gpu->CreateUnorderedAccessView(temp.Get(),nullptr,&intermediate)) ||
            FAILED(gpu->CreateUnorderedAccessView(output.Get(),nullptr,&result))) return false;
        D3D11_SAMPLER_DESC s{};
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        s.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        s.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if (FAILED(gpu->CreateSamplerState(&s,&sampler)) ||
            FAILED(gpu->CreateComputeShader(fsr_Easu,sizeof(fsr_Easu),nullptr,&easu)) ||
            FAILED(gpu->CreateComputeShader(fsr_Rcas,sizeof(fsr_Rcas),nullptr,&rcas)) ||
            FAILED(gpu->CreateDeferredContext(0,&commands))) return false;
        width=w; height=h;
        return true;
    }
public:
    bool Run(Device& device, UINT x, UINT y)
    {
        if (!x || !y || x>=device.Width() || y>=device.Height()) return false;
        Ptr<ID3D11Texture2D> back;
        if (FAILED(device.GetColorResource(SHADER_RENDERTARGET_BACKBUFFER,&back,true)) ||
            !Prepare(device.GetDevice(),device.Width(),device.Height(),x,y)) return false;
        // A tight copy clamps gathers at the actual viewport edge. Restore
        // engine state before Source starts rendering the full-resolution HUD.
        D3D11_BOX box{0,0,0,x,y,1};
        commands->CopySubresourceRegion(input.Get(),0,0,0,0,back.Get(),0,&box);
        commands->CSSetConstantBuffers(0,1,constants.GetAddressOf());
        commands->CSSetSamplers(0,1,sampler.GetAddressOf());
        commands->CSSetShader(easu.Get(),nullptr,0);
        commands->CSSetShaderResources(0,1,source.GetAddressOf());
        commands->CSSetUnorderedAccessViews(0,1,intermediate.GetAddressOf(),nullptr);
        commands->Dispatch((width+7)/8,(height+7)/8,1);
        commands->CSSetUnorderedAccessViews(0,1,result.GetAddressOf(),nullptr);
        commands->CSSetShaderResources(0,1,upscaled.GetAddressOf());
        commands->CSSetShader(rcas.Get(),nullptr,0);
        commands->Dispatch((width+7)/8,(height+7)/8,1);
        commands->ClearState();
        commands->CopyResource(back.Get(),output.Get());
        Ptr<ID3D11CommandList> list;
        if (FAILED(commands->FinishCommandList(FALSE,&list))) return false;
        // Resolve once, just before the recorded copy reads the back buffer.
        device.ResolveScene(true);
        device.GetContext()->ExecuteCommandList(list.Get(),TRUE);
        return true;
    }
};
}
