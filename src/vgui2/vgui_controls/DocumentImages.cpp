// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Decode local files in memory. No URL resolver or external resources.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d2d1_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>
#include <algorithm>
#include "DocumentScript.inl"
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
using Microsoft::WRL::ComPtr;
namespace {
struct ComScope {
    HRESULT status=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~ComScope(){if(SUCCEEDED(status)) CoUninitialize();}
};
bool vectorImage(const void* data,unsigned size,int& w,int& h,std::vector<unsigned char>& rgba) {
    ComPtr<IStream> stream;
    ULONG written=0;
    LARGE_INTEGER start={};
    if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)) ||
       FAILED(stream->Write(data,size,&written)) || written!=size || FAILED(stream->Seek(start,STREAM_SEEK_SET,nullptr))) return false;
    // WARP is used only on cache misses, with no access to the engine's device state.
    ComPtr<ID3D11Device> gpu;
    ComPtr<IDXGIDevice> dx;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> base;
    ComPtr<ID2D1DeviceContext5> dc;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,
        D3D11_SDK_VERSION,&gpu,nullptr,nullptr)) || FAILED(gpu.As(&dx)) ||
        FAILED(D2D1CreateDevice(dx.Get(),nullptr,&device)) ||
        FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&base)) || FAILED(base.As(&dc))) return false;
    ComPtr<ID2D1SvgDocument> doc;
    if(FAILED(dc->CreateSvgDocument(stream.Get(),D2D1::SizeF(float(w),float(h)),&doc))) return false;
    ComPtr<ID2D1SvgElement> root;
    doc->GetRoot(&root);
    if(!root) return false;
    D2D1_SVG_VIEWBOX vb{};
    if(SUCCEEDED(root->GetAttributeValue(L"viewBox",D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX,&vb,sizeof(vb))) && vb.width>0 && vb.height>0){
        float scale=std::min(w/vb.width,h/vb.height);
        w=std::max(1,int(vb.width*scale+.5f)); h=std::max(1,int(vb.height*scale+.5f));
        doc->SetViewportSize(D2D1::SizeF(float(w),float(h)));
    }
    root->SetAttributeValue(L"width",D2D1_SVG_ATTRIBUTE_STRING_TYPE_SVG,L"100%");
    root->SetAttributeValue(L"height",D2D1_SVG_ATTRIBUTE_STRING_TYPE_SVG,L"100%");
    ComPtr<ID2D1Bitmap1> bitmap,cpu;
    auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    if(FAILED(dc->CreateBitmap(D2D1::SizeU(w,h),nullptr,0,&props,&bitmap))) return false;
    props.bitmapOptions=D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    if(FAILED(dc->CreateBitmap(D2D1::SizeU(w,h),nullptr,0,&props,&cpu))) return false;
    dc->SetTarget(bitmap.Get());
    dc->BeginDraw(); dc->Clear(D2D1::ColorF(0,0,0,0)); dc->DrawSvgDocument(doc.Get());
    if(FAILED(dc->EndDraw()) || FAILED(cpu->CopyFromBitmap(nullptr,bitmap.Get(),nullptr))) return false;
    D2D1_MAPPED_RECT map={};
    if(FAILED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map))) return false;
    rgba.resize(w*h*4);
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
        auto src=map.bits+y*map.pitch+4*x;
        auto dst=rgba.data()+4*(y*w+x);
        dst[3]=src[3];
        for(int c=0;c<3;c++) dst[c]=static_cast<unsigned char>(src[3]?std::min(255,int(src[2-c])*255/src[3]):0);
    }
    cpu->Unmap();
    return true;
}
}
bool SourceDocumentDecode(const void* data,unsigned size,bool svg,int& w,int& h,std::vector<unsigned char>& rgba) {
    ComScope com;
    if(svg) return vectorImage(data,size,w,h,rgba);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    UINT x=0,y=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory((BYTE*)data,size)) ||
       FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&x,&y)) || !x || !y || x>4096 || y>4096 ||
       FAILED(factory->CreateFormatConverter(&converter)) || FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,
          WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    w=x; h=y; rgba.resize(x*y*4);
    return SUCCEEDED(converter->CopyPixels(nullptr,4*x,UINT(rgba.size()),rgba.data()));
}
#endif
// ---> Chest-Software
