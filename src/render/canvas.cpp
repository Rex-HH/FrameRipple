#include "canvas.hpp"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <format>
#include <map>
#include <cmath>
#include <stdexcept>

namespace ripple {
namespace {
using Microsoft::WRL::ComPtr;
void check(HRESULT hr) {
    if(FAILED(hr)) throw std::runtime_error(std::format("DirectX 0x{:08X}，可改用 --gdi",unsigned(hr)));
}

class DirectCanvas final: public Canvas {
    ComPtr<ID3D11Device> device;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID2D1RenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> fill;
    ComPtr<IDWriteFactory> write;
    std::map<int,ComPtr<IDWriteTextFormat>> formats;
    ID2D1SolidColorBrush* brush(unsigned c){
        fill->SetColor(D2D1::ColorF(c));
        return fill.Get();
    }
public:
    DirectCanvas(HWND hwnd,int w,int h){
        ComPtr<IDXGIFactory2> factory;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
        // 将设备建在窗口所在输出的适配器，降低跨卡复制的机会。
        ComPtr<IDXGIAdapter1> gpu;
        auto target=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
        for(UINT i=0;!gpu;i++){
            ComPtr<IDXGIAdapter1> a;
            if(FAILED(factory->EnumAdapters1(i,&a))) break;
            for(UINT j=0;;j++){
                ComPtr<IDXGIOutput> o;
                if(FAILED(a->EnumOutputs(j,&o))) break;
                DXGI_OUTPUT_DESC desc{};
                if(SUCCEEDED(o->GetDesc(&desc)) && desc.Monitor==target) {gpu=a;break;}
            }
        }
        check(D3D11CreateDevice(gpu.Get(),gpu?D3D_DRIVER_TYPE_UNKNOWN:D3D_DRIVER_TYPE_HARDWARE,
            nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,nullptr));
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width=w;d.Height=h;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count=1;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount=2;d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        d.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        check(factory->CreateSwapChainForHwnd(device.Get(),hwnd,&d,nullptr,nullptr,&swap));
        factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
        ComPtr<ID2D1Factory> d2d;
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d2d.GetAddressOf()));
        ComPtr<IDXGISurface> surface;
        check(swap->GetBuffer(0,IID_PPV_ARGS(&surface)));
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(d.Format,D2D1_ALPHA_MODE_IGNORE),96.f,96.f);
        check(d2d->CreateDxgiSurfaceRenderTarget(surface.Get(),&props,&rt));
        rt->SetTransform(D2D1::Matrix3x2F::Scale(w/1920.f,h/1200.f));
        check(rt->CreateSolidColorBrush(D2D1::ColorF(0u),&fill));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(write.GetAddressOf())));
    }
    void begin(unsigned c) override {rt->BeginDraw();rt->Clear(D2D1::ColorF(c));}
    void box(int x,int y,int w,int h,unsigned c) override {
        rt->FillRectangle(D2D1::RectF(float(x),float(y),float(x+w),float(y+h)),brush(c));
    }
    void line(int x,int y,int x2,int y2,int width,unsigned c) override {
        rt->DrawLine({float(x),float(y)},{float(x2),float(y2)},brush(c),float(width));
    }
    void text(int x,int y,int size,const std::wstring& value,unsigned c,bool bold) override {
        auto& f=formats[2*size+int(bold)];
        if(!f){
            check(write->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:
                DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
                float(size),L"zh-CN",&f));
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        rt->DrawText(value.c_str(),UINT32(value.size()),f.Get(),
                     D2D1::RectF(float(x),float(y),1920.f,1200.f),brush(c));
    }
    void present() override {
        check(rt->EndDraw());
        DXGI_PRESENT_PARAMETERS params{};
        check(swap->Present1(1,0,&params));
    }
};

class BitmapCanvas final:public Canvas {
    HWND hwnd;
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;
    int width,height;
    std::map<int,HFONT> fonts;
    std::map<std::pair<int,unsigned>,HPEN> pens;
    int px(int x) const {return MulDiv(x,width,1920);}
    static COLORREF rgb(unsigned c){return RGB(c>>16,c>>8,c);}
public:
    BitmapCanvas(HWND window,int w,int h):hwnd(window),width(w),height(h){
        auto screen=GetDC(hwnd);
        dc=CreateCompatibleDC(screen);
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        void* bits{};
        bitmap=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        ReleaseDC(hwnd,screen);
        if(!dc || !bitmap) {
            if(dc) DeleteDC(dc);
            if(bitmap) DeleteObject(bitmap);
            throw std::runtime_error("GDI 位图创建失败");
        }
        previous=SelectObject(dc,bitmap);
        SetBkMode(dc,TRANSPARENT);
    }
    ~BitmapCanvas() override {
        SelectObject(dc,previous);DeleteDC(dc);DeleteObject(bitmap);
        for(auto& item:fonts) DeleteObject(item.second);
        for(auto& item:pens) DeleteObject(item.second);
    }
    void begin(unsigned c) override {box(0,0,1920,1200,c);}
    void box(int x,int y,int w,int h,unsigned c) override {
        RECT r{px(x),px(y),px(x+w),px(y+h)};
        SetDCBrushColor(dc,rgb(c));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void line(int x,int y,int x2,int y2,int weight,unsigned c) override {
        auto& pen=pens[{weight,c}];
        if(!pen) pen=CreatePen(PS_SOLID,px(weight),rgb(c));
        SelectObject(dc,pen);
        MoveToEx(dc,px(x),px(y),nullptr); LineTo(dc,px(x2),px(y2));
    }
    void text(int x,int y,int size,const std::wstring& value,unsigned c,bool bold) override {
        auto& font=fonts[2*size+int(bold)];
        if(!font) font=CreateFontW(-px(size),0,0,0,bold?600:400,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        SelectObject(dc,font);SetTextColor(dc,rgb(c));
        TextOutW(dc,px(x),px(y),value.c_str(),int(value.size()));
    }
    void present() override {
        auto screen=GetDC(hwnd);
        auto ok=BitBlt(screen,0,0,width,height,dc,0,0,SRCCOPY);
        ReleaseDC(hwnd,screen);
        if(!ok) throw std::runtime_error("GDI 绘制失败");
        GdiFlush();
    }
};
}
std::unique_ptr<Canvas> createCanvas(HWND hwnd,int w,int h,bool gdi){
    if(gdi) return std::make_unique<BitmapCanvas>(hwnd,w,h);
    return std::make_unique<DirectCanvas>(hwnd,w,h);
}
}
