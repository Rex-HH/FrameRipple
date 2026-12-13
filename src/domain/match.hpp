#pragma once
#include "frames.hpp"
#include <array>
#include <deque>
#include <limits>

namespace ripple {
constexpr double absent=-1;
// 帧事件与硬件样本都以同一单调时钟计时。负数表示缺失，零是有效测量。
enum Field { Gpu,Power,Temp,ClockMHz,Vram,Cpu,Peak,Used,Available,Commit,Headroom,
             Read,ReadDelay,Write,Queue,PageIn,PageOut,ClockFlags,Fields };
struct Hardware {
    double at{};
    std::array<double,Fields> value;
    explicit Hardware(double time=0):at(time){value.fill(absent);}
};
struct RawFrame {
    double submit{},shown=absent,api=absent,busy=absent,wait=absent;
    uint32_t section{};
};
struct Batch {
    double at{};
    uint64_t segment{},chain{},lost{};
    int fps=-1;
    std::vector<RawFrame> frames;
};
enum class End { Lobby,Idle,Closed,Manual,Capacity };
struct Match {
    std::deque<RawFrame> frames;
    std::deque<Hardware> samples;
    uint64_t losses{};
    End reason=End::Closed;
};
struct Moment {
    double at{},duration{},cpu=absent,busy=absent,wait=absent;
    int sample=-1;
    uint32_t section{};
};
struct Analysis {
    Stats display,present;
    std::vector<Moment> moments;
    size_t cuts{},slow{},severe{},submits{};
};
Analysis analyzeMatch(Match& data);

// 使用真实的段号隔离 ETW 丢失、重新聚焦与交换链变化。窗口刷新率不参与判定。
class MatchBuilder {
    Match pending;
    std::optional<Match> finished;
    double lastFrame=-1,high=-1,low=-1,lastHigh=-1;
    bool recording=false,forced=false;
    uint64_t segment{},chain{},lastLoss{};
    uint32_t section=0;
public:
    void sample(Hardware sample);
    void consume(Batch batch);
    void tick(double now);
    void finish(End end);
    void manual();
    bool active()const{return recording;}
    std::optional<Match> take();
};
}
