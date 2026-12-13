#include "match.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace ripple {
void MatchBuilder::sample(Hardware h){
    if(!pending.samples.empty() && pending.samples.back().at>=h.at)return;
    pending.samples.push_back(h);
    if(!recording)while(!pending.samples.empty() && pending.samples.front().at<h.at-12000)
        pending.samples.pop_front();
    if(pending.samples.size()>10000)finish(End::Capacity);
}
void MatchBuilder::tick(double now){
    if(lastFrame>=0 && now-lastFrame>=45000)finish(End::Idle);
}
void MatchBuilder::manual(){
    if(recording)finish(End::Manual);
    else{recording=forced=true;pending.frames.clear();}
}
void MatchBuilder::finish(End end){
    if(recording && !pending.frames.empty()){
        pending.reason=end;
        finished.emplace(std::move(pending));
    }
    pending={};recording=forced=false;
    lastFrame=high=low=lastHigh=-1;
    section=0;segment=chain=0;
}
std::optional<Match> MatchBuilder::take(){return std::exchange(finished,std::nullopt);}
void MatchBuilder::consume(Batch b){
    tick(b.at);
    if(b.frames.empty())return;
    if(b.segment!=segment || b.chain!=chain || (lastFrame>=0 && b.at-lastFrame>3000)){
        ++section;segment=b.segment;chain=b.chain;low=high=-1;
    }
    lastFrame=b.at;
    if(b.lost>lastLoss)pending.losses+=b.lost-lastLoss;
    lastLoss=b.lost;
    auto gpu=pending.samples.empty() || b.at-pending.samples.back().at>2500?
        absent:pending.samples.back().value[Gpu];
    bool load=b.fps>=75 || (b.fps>=30 && gpu>=85);
    bool lobby=b.fps>=57 && b.fps<=63 && gpu>=0 && gpu<78;
    double begin=b.frames.front().submit;
    if(load){
        if(high<0)high=begin;
        lastHigh=b.at;
        if(!recording && b.at-high>=4000){
            recording=true;
            while(!pending.frames.empty() && pending.frames.front().submit<high)
                pending.frames.pop_front();
        }
    }else if(!recording)high=-1;
    if(lobby && recording && !forced){
        if(low<0)low=begin;
        if(b.at-low>=12000){
            // 大厅前短暂的黑屏或加载不计入局内。没有可信负载边界时只移除大厅片段。
            double end=lastHigh>=0 && low-lastHigh<15000?std::min(low,lastHigh):low;
            std::erase_if(pending.frames,[&](const RawFrame& f){return f.submit>=end;});
            finish(End::Lobby);
            return;
        }
    }else low=-1;
    for(auto& f:b.frames){
        f.section=section;
        pending.frames.push_back(f);
    }
    if(!recording){
        while(!pending.frames.empty() && (pending.frames.front().submit<b.at-8000 || pending.frames.size()>32000))
            pending.frames.pop_front();
    }
    if(pending.frames.size()>=800000)finish(End::Capacity);
}
Analysis analyzeMatch(Match& m){
    Analysis out;
    auto& f=m.frames;
    std::sort(f.begin(),f.end(),[](auto& a,auto& b){
        return std::tie(a.section,a.submit,a.shown)<std::tie(b.section,b.submit,b.shown);
    });
    std::vector<double> submits,display;
    std::vector<Moment> shown;
    shown.reserve(f.size());submits.reserve(f.size());
    const RawFrame* prev=nullptr;
    double cpu=absent;
    for(auto& frame:f){
        if(!prev || prev->section!=frame.section || prev->submit!=frame.submit){
            cpu=absent;
            if(prev && prev->section==frame.section){
                auto dt=frame.submit-prev->submit;
                submits.push_back(dt);
                if(prev->api>=0 && prev->api<=dt)cpu=dt-prev->api;
            }else if(prev)++out.cuts;
            prev=&frame;
        }
        if(frame.shown>=0){
            bool first=prev==&frame;
            shown.push_back({frame.shown,0,first?cpu:absent,first?frame.busy:absent,
                             first?frame.wait:absent,-1,frame.section});
        }
    }
    auto byDisplay=[](auto& a,auto& b){return std::tie(a.section,a.at)<std::tie(b.section,b.at);};
    if(!std::is_sorted(shown.begin(),shown.end(),byDisplay))
        std::stable_sort(shown.begin(),shown.end(),byDisplay);
    out.submits=submits.size();
    out.present=summary(std::move(submits));
    display.reserve(shown.size());
    size_t used=0;
    for(size_t i=1;i<shown.size();i++){
        auto& from=shown[i-1];
        auto event=shown[i];
        if(from.section!=event.section || event.at<=from.at)continue;
        // 停顿起点是前一帧开始显示，CPU/GPU 字段属于终止这次停顿的新帧。
        event.duration=event.at-from.at;
        event.at=from.at;
        auto it=std::upper_bound(m.samples.begin(),m.samples.end(),event.at,
            [](double t,const Hardware& h){return t<h.at;});
        if(it!=m.samples.begin() && event.at-std::prev(it)->at<=2500)
            event.sample=int(it-m.samples.begin()-1);
        display.push_back(event.duration);
        out.slow+=event.duration>1000./60;
        out.severe+=event.duration>1000./30;
        // 写入位置始终落在当前读取位置之前，复用显示时间数组限制峰值内存。
        shown[used++]=event;
    }
    shown.resize(used);
    out.moments=std::move(shown);
    out.display=summary(std::move(display));
    return out;
}
}
