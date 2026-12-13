#include "scene.hpp"
#include <format>
#include <algorithm>
#include <cmath>

namespace ripple {
void Scene::drawGame(Canvas& c,bool light,const Capture& data,bool display,int target,
                     const Record* past,double offset)const{
    unsigned bg=light?0xE5EEEF:0x08141B,tile=light?0xFAFDFE:0x10232C;
    unsigned ink=light?0x142D37:0xF2F8FA,muted=light?0x48616C:0xACC4CE;
    unsigned sea=light?0x007665:0x60E3CE,grid=light?0xCCDDDF:0x29434E;
    unsigned gold=light?0xA14D13:0xFFC078;
    auto& f=data.frame;
    auto& t=display?f.display:f.present;
    bool ready=t.fps>=0 && t.count>0;
    double budget=1000./target;
    auto value=[&](const std::string& key,int digits){
        std::optional<double> result;
        if(!past)result=read(key);
        else if(past->hardware){
            auto& m=past->hardware->values;
            if(auto it=m.find(key);it!=m.end()) result=it->second.value;
        }
        return result?std::format(L"{:.{}f}",*result,digits):std::wstring(L"—");
    };
    c.begin(bg);
    for(int i=0;i<5;i++){
        int h=22+(2-std::abs(i-2))*17;
        c.box(50+i*15,68-h/2,8,h,sea);
    }
    c.text(146,32,44,L"微澜",ink,true);
    c.text(274,44,31,L"FRAME RIPPLE",muted,true);
    auto mode=data.manual?std::format(L"指定进程  {}",data.pid):L"三角洲行动";
    c.text(610,38,38,past?std::format(L"回看    −{:.1f} s    /    ← →  移动",offset):mode,sea,true);
    std::wstring status;
    if(t.age>=1500)status=L"等待下一帧";
    else if(!t.count)status=display?L"无显示数据   Tab 切换":L"等待游戏提交";
    else if(data.lost && t.events.empty())status=std::format(L"采集缺口  {}    已分段",data.lost);
    else if(t.events.empty())status=std::format(L"样本延迟   {:.0f} ms",t.age);
    else status=std::format(L"长帧   {:.1f} ms    ·   {:.0f} s 前",t.events.back().peak,
                            (f.at-t.events.back().last)/1000);
    c.text(1350,40,35,status,data.lost || !t.events.empty()?gold:muted,true);
    c.box(48,128,574,474,tile);
    c.text(94,171,44,display?L"显示帧率":L"提交帧率",muted);
    c.text(94,220,t.fps>=1000?150:184,ready?std::to_wstring(t.fps):L"—",sea,true);
    c.text(473,355,49,L"FPS",muted);
    c.text(94,495,36,std::format(L"目标 {}   /   {:.2f} ms",target,budget),muted);
    c.box(646,128,1226,474,tile);
    c.text(696,166,42,L"帧间隔   /   ms",ink,true);
    c.text(1430,176,34,std::format(L"有效窗口   {:.1f} s",t.coverage/1000),muted);
    double limit=std::clamp(std::ceil(t.stats.worst/10.)*10.,20.,120.);
    auto y=[&](double v){return 506-int(std::clamp(v/limit,0.,1.)*234);};
    for(double level:{0.,.5,1.}){
        int yy=y(level*limit);
        c.box(700,yy,1050,2,grid);
        c.text(1770,yy-20,30,std::format(L"{:.0f}",level*limit),muted);
    }
    if(budget<limit)for(int x=700;x<1740;x+=26)c.box(x,y(budget),13,2,muted);
    for(int i=0;i<120;i++){
        auto v=t.buckets[i];
        if(!v)continue;
        int x=700+1040*i/119,top=y(v);
        c.box(x,top,4,508-top,grid);
        if(i && t.buckets[i-1])
            c.line(700+1040*(i-1)/119,y(t.buckets[i-1]),x,top,5,sea);
        if(v>=limit)c.box(x-4,top-4,11,11,gold);
    }
    for(auto& e:t.events){
        int x=1740-int(std::clamp((f.at-t.age-e.last)/30000.,0.,1.)*1040);
        c.box(x-4,y(e.peak),8,507-y(e.peak),gold);
    }
    c.text(696,526,30,L"−30 s",muted);
    c.text(1150,526,30,L"−15 s",muted);
    c.text(1650,526,30,L"最新",muted);
    auto tileValue=[&](int x,int top,int width,const wchar_t* label,const std::wstring& number,
                       const wchar_t* unit,unsigned color){
        c.box(x,top,width,251,tile);
        c.text(x+34,top+26,39,label,muted);
        c.text(x+32,top+80,number.size()>6?62:82,number,color,true);
        c.text(x+38,top+188,31,unit,muted);
    };
    tileValue(48,626,574,L"1% Low",t.stats.low?std::format(L"{:.1f}",t.stats.low):L"—",L"FPS",ink);
    tileValue(646,626,601,L"最长帧",t.count?std::format(L"{:.1f}",t.stats.worst):L"—",L"ms",t.events.empty()?ink:gold);
    tileValue(1271,626,601,L"长帧事件",t.coverage<2000 || t.count<30?L"—":std::to_wstring(t.events.size()),L"次",ink);
    tileValue(48,901,438,L"GPU 负载",value(gpu+"busy",0),L"%",ink);
    tileValue(510,901,438,L"核心温度",value(gpu+"temperature",0),L"°C",ink);
    tileValue(972,901,438,L"CPU 忙碌",value("cpu.busy",0),L"%",ink);
    tileValue(1434,901,438,L"内存已用",value("ram.used",1),L"GiB",ink);
}
}
