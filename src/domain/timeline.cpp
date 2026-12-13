#include "timeline.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace ripple {
Timeline::Timeline(double target):targetMs(1000./target){
    if(!(target>=1 && target<=1000)) throw std::invalid_argument("目标帧率超出范围");
}

void Timeline::insert(uint64_t chain,double at,bool shown){
    if(!chain || !std::isfinite(at) || at<=0) return;
    if(!lanes.contains(chain) && lanes.size()>=16) return;
    auto& lane=lanes[chain];
    auto& times=shown?lane.displays:lane.submissions;
    times.insert(at);
    if(times.size()>32768)times.erase(times.begin());
}

TrackView Timeline::collect(const Times& times,double now)const{
    TrackView v;
    if(times.empty()) return v;
    v.age=std::max(0.,now-*times.rbegin());
    // 最近一秒从最后一次事件往前计算，避免把 ETW 批次传送时延计入帧率。
    double end=*times.rbegin(),start=end-30000.;
    v.coverage=std::min(30000.,end-*times.begin());
    if(v.coverage>=1000 && v.age<1500)
        v.fps=int(std::distance(times.upper_bound(end-1000.+1e-6),times.end()));
    std::vector<double> elapsed,prior;
    elapsed.reserve(times.size());
    size_t begin=0,visible=0;
    auto prev=*times.begin();
    auto oldest=std::next(times.begin());
    for(auto it=std::next(times.begin());it!=times.end();++it){
        double at=*it,dt=at-prev;
        if(at>start){
            auto index=std::clamp(int((at-start)/250.),0,119);
            v.buckets[index]=std::max(v.buckets[index],dt);
            // 中位数只在候选长帧出现时计算，窗口不含当前帧。
            if(dt>std::max(2*targetMs,16.67) && prev-*times.begin()>=2000 &&
               elapsed.size()-begin>=30){
                prior.assign(elapsed.begin()+begin,elapsed.end());
                auto mid=prior.begin()+(prior.size()-1)/2;
                std::nth_element(prior.begin(),mid,prior.end());
                if(dt>2.5*(*mid)){
                    if(v.events.empty() || at-v.events.back().last>500)
                        v.events.push_back({at});
                    auto& e=v.events.back();
                    e.last=at;e.peak=std::max(e.peak,dt);
                    e.over+=dt-targetMs;++e.count;
                    e.severe|=dt>=std::max({4*targetMs,3*(*mid),33.33});
                }
            }
        } else ++visible;
        elapsed.push_back(dt);
        prev=at;
        // 下轮所需的前两秒有效间隔，按右端点裁剪。
        while(*oldest<=at-2000){++oldest;++begin;}
    }
    elapsed.erase(elapsed.begin(),elapsed.begin()+visible);
    v.count=elapsed.size();
    v.stats=summary(std::move(elapsed));
    return v;
}
FrameView Timeline::view(double now){
    FrameView v;v.at=now;
    size_t best=0;
    for(auto it=lanes.begin();it!=lanes.end();){
        auto& lane=it->second;
        for(auto* t:{&lane.submissions,&lane.displays}){
            while(!t->empty() && *t->begin()<now-33000) t->erase(t->begin());
        }
        if(lane.submissions.empty() || *lane.submissions.rbegin()<=now-30000){
            it=lanes.erase(it);continue;
        }
        auto& times=lane.submissions;
        size_t count=std::distance(times.lower_bound(now-2000),times.end());
        // 交换链选择带滞后，避免帧数接近时在游戏和辅助界面之间跳动。
        auto score=count*4+(it->first==active?count:0);
        if(!v.chain || score>best){v.chain=it->first;best=score;}
        ++it;
    }
    active=v.chain;
    if(v.chain){
        auto& lane=lanes.at(v.chain);
        v.present=collect(lane.submissions,now);
        v.display=collect(lane.displays,now);
        v.stale=v.present.age>=1500;
        v.chains=lanes.size();
    }
    return v;
}
}
