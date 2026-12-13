#include "scene.hpp"
#include <format>
#include <cmath>
#include <algorithm>

namespace ripple {
Scene::Scene(int index):gpu(std::format("gpu.{}.",index)){}
std::optional<double> Scene::read(const std::string& key) const {
    auto it=values.find(key);
    return it==values.end()?std::nullopt:it->second.value;
}
void Scene::update(Snapshot next) {
    values=std::move(next);
    history.push_back(read(gpu+"busy"));
    if(history.size()>60) history.pop_front();
}
void Scene::replay(int tick) {
    // 仅供基准与节拍窗口，固定输入保证两个后端相同。
    Snapshot s;
    auto wave=[](int t){return 68+17*std::sin(t*.23)+10*std::cos(t*.43);};
    s[gpu+"busy"].value=wave(tick);
    s["cpu.busy"].value=36+11*std::sin(tick*.53);
    s[gpu+"temperature"].value=68+2*std::cos(tick*.51);
    s[gpu+"power"].value=260+32*std::cos(tick*.28);
    s[gpu+"vram.used"].value=10+std::sin(tick*.14);
    s["ram.used"].value=17.2+.2*std::sin(tick*.13);
    s["disk.read"].value=42+37*std::cos(tick*.46);
    s[gpu+"fan.target"].value=52+5*std::cos(tick*.24);
    values=std::move(s);history.clear();
    for(int t=tick-59;t<=tick;t++) history.push_back(wave(t));
}
void Scene::draw(Canvas& c,bool light,bool live,bool pulse,const std::wstring& hint) const {
    unsigned bg=light?0xE5EEEF:0x08141B, tile=light?0xFAFDFE:0x10232C;
    unsigned ink=light?0x142D37:0xF2F8FA, muted=light?0x48616C:0xACC4CE;
    unsigned sea=light?0x007665:0x60E3CE, grid=light?0xCCDDDF:0x29434E;
    auto label=[&](const std::string& key,int precision=0){
        auto v=read(key);
        return v?std::format(L"{:.{}f}",*v,precision):std::wstring(L"—");
    };
    c.begin(bg);
    for(int i=0;i<5;i++) {
        int h=22+(2-std::abs(i-2))*17;
        c.box(50+i*15,68-h/2,8,h,sea);
    }
    c.text(146,32,44,L"微澜",ink,true);
    c.text(270,44,32,L"FRAME RIPPLE",muted,true);
    if(!hint.empty())c.text(616,42,32,hint,muted);
    c.text(1460,40,36,live?L"实时硬件   /   1 Hz":pulse?L"节拍测试   /   模拟数据":L"绘制基准   /   模拟数据",sea,true);
    c.box(48,128,574,474,tile);
    c.text(94,171,44,L"GPU 负载",muted);
    c.text(83,221,188,label(gpu+"busy"),sea,true);
    c.text(482,356,60,L"%",muted);
    c.text(94,493,39,read(gpu+"busy")?L"NVIDIA   /   NVML":L"设备或指标不可用",muted);
    c.box(646,128,1226,474,tile);
    c.text(696,173,43,L"GPU 负载趋势",ink,true);
    c.text(1530,180,34,live?L"最近 60 个样本":L"基准回放",muted);
    for(int i=0;i<3;i++) {
        int y=282+125*i;
        c.box(700,y,1010,2,grid);
        c.text(1734,y-21,30,std::to_wstring(100-50*i)+L"%",muted);
    }
    auto y=[](double v){return 532-int(std::clamp(v,0.,100.)*2.5);};
    for(size_t i=0;i<history.size();i++) {
        int x=1705-17*int(history.size()-1-i);
        if(!history[i]) continue;
        int top=y(*history[i]);
        c.box(x-2,top,5,533-top,grid);
        if(i && history[i-1]) c.line(x-17,y(*history[i-1]),x,top,6,sea);
        if(i+1==history.size()) c.box(x-6,top-6,12,12,sea);
    }
    auto tileValue=[&](int x,int top,int width,int height,const wchar_t* title,
                       const std::string& key,const wchar_t* unit,int precision=0){
        c.box(x,top,width,height,tile);
        c.text(x+38,top+29,40,title,muted);
        c.text(x+34,top+78,width>500?84:68,label(key,precision),ink,true);
        c.text(x+38,top+height-64,32,unit,muted);
    };
    tileValue(48,626,574,262,L"GPU 核心温度",gpu+"temperature",L"°C");
    tileValue(646,626,601,262,L"显卡功耗",gpu+"power",L"W");
    tileValue(1271,626,601,262,L"CPU 忙碌时间","cpu.busy",L"%");
    tileValue(48,912,438,240,L"显存已用",gpu+"vram.used",L"GiB",1);
    tileValue(510,912,438,240,L"内存已用","ram.used",L"GiB",1);
    tileValue(972,912,438,240,L"磁盘读取","disk.read",L"MiB/s",1);
    tileValue(1434,912,438,240,L"显卡风扇目标",gpu+"fan.target",L"%");
}
}
