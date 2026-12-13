#pragma once
#include "frames.hpp"
#include <array>
#include <set>

namespace ripple {
// 时间均为同机 QPC 换算后的毫秒。两条轨道分别统计，不根据提交推测显示。
struct Spike {
    double first{},last{},peak{},over{};
    int count{};
    bool severe{};
};
struct TrackView {
    int fps=-1;
    size_t count{};
    double coverage{},age{};
    Stats stats;
    std::vector<Spike> events;
    std::array<double,120> buckets{}; // 每 250ms 保留最高值；0 表示空桶
};
struct FrameView {
    uint64_t chain{};
    TrackView present,display;
    bool stale=true;
    size_t chains{};
    double at{};
};
class Timeline {
    using Times=std::set<double>;
    struct Lane {Times submissions,displays;};
    std::map<uint64_t,Lane> lanes;
    uint64_t active=0;
    double targetMs;
    void insert(uint64_t chain,double at,bool shown);
    TrackView collect(const Times& times,double now)const;
public:
    explicit Timeline(double target=144);
    void submit(uint64_t chain,double at){insert(chain,at,false);}
    void display(uint64_t chain,double at){insert(chain,at,true);}
    FrameView view(double now);
    void reset(){lanes.clear();active=0;}
};
}
