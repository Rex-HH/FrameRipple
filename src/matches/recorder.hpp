#pragma once
#include "report.hpp"
#include "providers/sensors.hpp"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <variant>

namespace ripple {
// 由窗口拥有，先停帧源再析构。队列只传数值，不持有上游事件或图形对象。
class Recorder {
    enum class Control { Manual,Finish };
    using Item=std::variant<Batch,Hardware,Control>;
    std::filesystem::path root;
    int target;
    int64_t epoch;
    std::string gpu;
    std::mutex lock;
    std::condition_variable cv;
    std::deque<Item> items;
    bool closing=false;
    std::atomic<bool> failed=false,recording=false;
    std::atomic<unsigned> reports=0;
    std::thread writer;
    void post(Item item);
    void work();
public:
    Recorder(std::filesystem::path directory,int fps,int adapter,int64_t epochMs);
    ~Recorder();
    void frames(Batch b){post(std::move(b));}
    void sample(double time,const Snapshot& values);
    void manual(){post(Control::Manual);}
    void finish(){post(Control::Finish);}
    bool active()const{return recording;}
    bool error()const{return failed;}
    unsigned saved()const{return reports;}
};
}
