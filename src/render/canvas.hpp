#pragma once
#include <windows.h>
#include <memory>
#include <string>

namespace ripple {
// 所有后端共享 1920×1200 逻辑坐标，颜色使用 0xRRGGBB。
struct Canvas {
    virtual ~Canvas()=default;
    virtual void begin(unsigned background)=0;
    virtual void box(int x,int y,int w,int h,unsigned color)=0;
    virtual void line(int x,int y,int x2,int y2,int width,unsigned color)=0;
    virtual void text(int x,int y,int size,const std::wstring& value,unsigned color,bool bold=false)=0;
    virtual void present()=0;
};
std::unique_ptr<Canvas> createCanvas(HWND hwnd,int width,int height,bool gdi);
}
