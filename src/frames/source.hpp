#pragma once
#include "domain/timeline.hpp"
#include <memory>
#include <atomic>
#include <thread>
#include <string>

namespace ripple {
enum class Phase {Idle,Starting,Collecting,Failed,Exited,Paused};
struct Capture {
    FrameView frame;
    Phase phase=Phase::Idle;
    unsigned pid{},error{};
    uint64_t accepted{},shown{},lost{},segment{};
    bool manual=false;
};
double nowMs();
class Recorder;
class Source {
    Recorder* recorder;
    std::atomic<std::shared_ptr<const Capture>> latest;
    std::atomic<bool> enabled{true};
    std::jthread worker;
    void run(std::stop_token stop,unsigned pid,int target);
public:
    Source(unsigned pid,int target,Recorder* archive=nullptr);
    auto snapshot()const{return latest.load();}
    void toggle(){enabled.store(!enabled.load());}
    bool active()const{return enabled.load();}
};
}
