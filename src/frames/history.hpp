#pragma once
#include "source.hpp"
#include "providers/sensors.hpp"
#include <deque>
#include <algorithm>
#include <cmath>
#include <iosfwd>

namespace ripple {
struct Sample {
    double at{};
    Snapshot values;
};
struct Record {
    std::shared_ptr<const Capture> data;
    std::shared_ptr<const Sample> hardware;
    double at()const{return data->frame.at;}
};
void writeHistory(std::ostream& out,const std::deque<Record>& rows,int gpu);

// 只存已发布的指标快照。传感器与帧按 QPC 的测量时刻关联，不把采集延迟当成硬件变化。
class History {
    std::deque<std::shared_ptr<const Sample>> samples;
    std::deque<Record> records;
    std::deque<Record> frozen;
    size_t selected=0;
    static constexpr double duration=120000;
    static double endOf(const Capture& data) {
        return data.frame.at-data.frame.present.age;
    }
public:
    void add(std::shared_ptr<const Sample> sample){
        samples.push_back(sample);
        while(samples.size()>128 || samples.front()->at<sample->at-duration) samples.pop_front();
    }
    void add(std::shared_ptr<const Capture> data){
        if(!data || data->phase!=Phase::Collecting || !data->frame.present.count || data->frame.stale) return;
        double end=endOf(*data);
        if(!records.empty() && records.back().data->segment==data->segment &&
           endOf(*records.back().data)==end && records.back().data->shown==data->shown &&
           records.back().data->accepted==data->accepted)return;
        std::shared_ptr<const Sample> match;
        for(auto it=samples.rbegin();it!=samples.rend();++it){
            if((*it)->at>end)continue;
            if(end-(*it)->at<2500)match=*it;
            break;
        }
        records.push_back({data,match});
        while(records.size()>640 || records.front().at()<data->frame.at-duration)records.pop_front();
    }
    bool available()const{return !records.empty();}
    bool reviewing()const{return !frozen.empty();}
    const Record* current()const{return reviewing()?&frozen[selected]:nullptr;}
    double offset()const{return reviewing()?(frozen.back().at()-frozen[selected].at())/1000.:0;}
    void resume(){frozen.clear();selected=0;}
    void toggle(bool display){
        if(reviewing()){resume();return;}
        if(!available())return;
        frozen=records;
        selected=frozen.size()-1;
        for(size_t i=frozen.size();i-->0;){
            const auto& f=frozen[i].data->frame;
            auto& events=display?f.display.events:f.present.events;
            if(events.empty()) continue;
            double time=events.back().last;
            selected=i;
            while(selected && frozen[selected-1].data->segment==frozen[i].data->segment &&
                  frozen[selected-1].data->frame.chain==f.chain){
                const auto& other=frozen[selected-1].data->frame;
                auto& prev=display?other.display.events:other.present.events;
                if(prev.empty() || prev.back().last!=time)break;
                --selected;
            }
            break;
        }
    }
    void seek(int seconds){
        if(!reviewing())return;
        double to=frozen[selected].at()+seconds*1000.;
        if(seconds>0)while(selected+1<frozen.size() && frozen[selected].at()<to)++selected;
        if(seconds<0)while(selected && frozen[selected].at()>to)--selected;
    }
    const std::deque<Record>& entries()const{return reviewing()?frozen:records;}
};
}
