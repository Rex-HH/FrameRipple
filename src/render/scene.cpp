#include "scene.hpp"
#include <format>
#include <cmath>
#include <algorithm>

namespace ripple {
Scene::Scene(int index):config(defaults()),gpu(std::format("gpu.{}.",index)){}
std::optional<double> Scene::read(const std::string& key) const {
    auto it=values.find(key);
    return it==values.end()?std::nullopt:it->second.value;
}
std::string Scene::resolve(const std::string& key)const{
    return key.starts_with("gpu.")?gpu+key.substr(4):key;
}
void Scene::layout(const Settings& settings){
    config=settings;
    // 仅丢弃不再显示的曲线，换色时保留历史。
    std::erase_if(history,[&](const auto& pair){
        return std::none_of(config.tiles.begin(),config.tiles.end(),[&](const Tile& t){
            return t.kind=="line" && t.metric.key==pair.first;
        });
    });
}
void Scene::update(Snapshot next) {
    values=std::move(next);
    std::map<std::string,bool> added;
    for(auto& item:config.tiles){
        if(item.kind!="line" || added[item.metric.key])continue;
        auto& points=history[item.metric.key];
        points.push_back(read(resolve(item.metric.key)));
        if(points.size()>60)points.pop_front();
        added[item.metric.key]=true;
    }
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
    for(int t=tick-59;t<=tick;t++) history["gpu.busy"].push_back(wave(t));
}
void Scene::draw(Canvas& c,bool light,bool live,bool pulse,const std::wstring& hint) const {
    auto p=config.colors(light);
    c.begin(p.bg);
    for(int i=0;i<5;i++){
        int h=22+(2-std::abs(i-2))*17;
        c.box(50+i*15,68-h/2,8,h,p.accent);
    }
    c.text(146,32,44,L"微澜",p.ink,true);
    c.text(270,44,32,L"FRAME RIPPLE",p.muted,true);
    if(!hint.empty())c.text(616,42,31,hint,p.muted);
    c.text(1450,40,34,live?L"实时硬件   /   S 设置":pulse?L"节拍测试   /   模拟数据":L"绘制基准   /   模拟数据",p.accent,true);
    for(auto& item:config.tiles)card(c,item,p);
}

void Scene::card(Canvas& c,const Tile& t,Palette p,const Record* past)const{
    auto& [m,kind,x,y,w,h]=t;
    auto key=resolve(m.key);
    auto current=read(key);
    if(past){
        current.reset();
        if(past->hardware){
            const auto& sample=past->hardware->values;
            if(sample.contains(key))current=sample.at(key).value;
        }
    }
    int pad=std::min({36,w/12,h/8});
    int label=std::min({42,h/6,(w-2*pad)/int(m.label.size()+1)});
    auto number=current?std::format(L"{:.{}f}",*current,m.digits):L"—";
    int width=w-2*pad;
    c.box(x,y,w,h,p.tile);
    c.text(x+pad,y+pad*2/3,label,m.label,p.muted);
    if(kind=="line"){
        auto legend=number+L" "+m.unit;
        int size=std::min({label,36,int(width*.8/legend.size())});
        bool showValue=width>=int(m.label.size())*label+int(legend.size()*size*.64)+24;
        if(showValue)c.text(x+w-pad-int(legend.size()*size*.64),y+pad*2/3,size,legend,p.accent,true);
        int top=y+pad+label*3/2,bottom=y+h-pad;
        for(int level=0;level<3;level++)c.box(x+pad,top+level*(bottom-top)/2,width,2,p.grid);
        if(!history.contains(m.key))return;
        auto& points=history.at(m.key);
        double maximum=m.limit;
        if(!maximum){
            for(auto v:points)if(v)maximum=std::max(maximum,*v);
            maximum=std::max(1.,maximum*1.12);
        }
        auto ordinate=[&](double v){return bottom-int(std::clamp(v/maximum,0.,1.)*(bottom-top));};
        auto px=[&](size_t i){return x+w-pad-(int(points.size()-i)-1)*width/59;};
        for(size_t i=0;i<points.size();i++){
            if(!points[i])continue;
            int yy=ordinate(*points[i]);
            if(i && points[i-1])c.line(px(i-1),ordinate(*points[i-1]),px(i),yy,4,p.accent);
            if(i==points.size()-1)c.box(px(i)-5,yy-5,10,10,p.accent);
        }
        return;
    }
    int numberSize=std::min({186,int(h*.395),int(width*1.43/number.size())});
    c.text(x+pad,y+int(h*.265),numberSize,number,h>350?p.accent:p.ink,true);
    int unit=std::clamp(h/8,24,38);
    c.text(x+pad,y+h-pad/2-unit*3/2,unit,m.unit,p.muted);
    if(kind=="bar" && current){
        int left=x+pad+unit*2, span=width-unit*2;
        c.box(left,y+h-pad-unit/2,span,10,p.grid);
        c.box(left,y+h-pad-unit/2,int(span*std::clamp(*current/m.limit,0.,1.)),10,p.accent);
    }
}
}
