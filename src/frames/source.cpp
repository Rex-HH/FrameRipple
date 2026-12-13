#include "source.hpp"
#include "matches/recorder.hpp"
#include <windows.h>
#include <tlhelp32.h>
#include <format>
#include <chrono>
#include <iostream>
#include <memory>
#include <PresentMonTraceConsumer.hpp>
#include <PresentMonTraceSession.hpp>

// 上游仅用于打印调试时间戳，当前实时构建不启用跟踪日志。
void InitializeTimestampInfo(LARGE_INTEGER*,LARGE_INTEGER const&){}
int PrintTime(uint64_t){return 0;}
int PrintTimeDelta(uint64_t){return 0;}

namespace ripple {
namespace {
using namespace std::chrono_literals;
double scale(){
    static const double k=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return 1000./f.QuadPart;}();
    return k;
}
unsigned foreground(){
    DWORD id=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&id);
    return id;
}
// 只在前台进程变更时按文件名识别目标。不读取窗口标题、命令行和游戏内存。
bool deltaForce(unsigned pid){
    HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize=sizeof(entry);
    bool result=false;
    if(Process32FirstW(h,&entry)) do{
        if(entry.th32ProcessID!=pid) continue;
        result=_wcsicmp(entry.szExeFile,L"DeltaForceClient-Win64-Shipping.exe")==0;
        break;
    }while(Process32NextW(h,&entry));
    CloseHandle(h);
    return result;
}
struct Session {
    PMTraceConsumer consumer;
    PMTraceSession trace;
    std::atomic<bool> ended=false;
    std::thread pump;
    HANDLE process=nullptr;
    void flush(){
        // 只提交当前实例的缓冲。负载低时等缓冲自然写满会造成秒级延迟。
        struct Props {EVENT_TRACE_PROPERTIES p; wchar_t name[1025];} props{};
        props.p.Wnode.BufferSize=sizeof(props);
        props.p.Wnode.Guid=trace.mSessionGuid;
        props.p.LoggerNameOffset=offsetof(Props,name);
        ControlTraceW(trace.mSessionHandle,nullptr,&props.p,EVENT_TRACE_CONTROL_FLUSH);
    }
    ~Session(){
        trace.Stop();
        if(pump.joinable())pump.join();
        if(process)CloseHandle(process);
    }
    ULONG start(unsigned pid,bool deep){
        consumer.mTrackGPU=deep;
        process=OpenProcess(SYNCHRONIZE,FALSE,pid);
        if(!process && GetLastError()==ERROR_INVALID_PARAMETER) return ERROR_INVALID_PARAMETER;
        consumer.mFilteredProcessIds=true;
        consumer.AddTrackedProcessForFiltering(pid);
        consumer.mDeferralTimeLimit=uint64_t(500./scale());
        trace.mPMConsumer=&consumer;
        auto name=std::format(L"FrameRipple-{}-{}",GetCurrentProcessId(),uint64_t(nowMs()*1000));
        ULONG status=trace.Start(nullptr,name.c_str());
        if(status!=ERROR_SUCCESS) return status;
        if(trace.mTimestampType!=PMTraceSession::TIMESTAMP_TYPE_QPC) return ERROR_NOT_SUPPORTED;
        pump=std::thread([this,handle=trace.mTraceHandle]()mutable{
            ProcessTrace(&handle,1,nullptr,nullptr);
            ended=true;
        });
        return ERROR_SUCCESS;
    }
};
}
double nowMs(){LARGE_INTEGER q;QueryPerformanceCounter(&q);return q.QuadPart*scale();}

Source::Source(unsigned pid,int target,Recorder* archive):recorder(archive){
    worker=std::jthread([this,pid,target](std::stop_token stop){
        try {run(stop,pid,target);}
        catch(const std::exception& e){
            std::cerr<<"帧采集终止 "<<e.what()<<'\n';
            auto state=std::make_shared<Capture>();
            state->phase=Phase::Failed;state->error=ERROR_INTERNAL_ERROR;latest.store(state);
        }
    });
}

void Source::run(std::stop_token stop,unsigned pid,int target){
    Timeline timeline(target);
    std::unique_ptr<Session> session;
    unsigned lastFocus=0,autoPid=0,blocked=0;
    uint64_t segment=0,priorLoss=0;
    double nextStatus=0,segmentStart=0;
    std::vector<double> ages;
    Capture data;
    auto publish=[&](Phase phase){
        data.phase=phase;data.manual=pid!=0;
        latest.store(std::make_shared<Capture>(data));
    };
    auto finish=[&](){
        if(!session)return;
        session.reset();
        if(!ages.empty())std::cout<<std::format("data_age_ms p50={:.2f} p95={:.2f} samples={}\n",
            percentile(ages,.5),percentile(ages,.95),ages.size());
        ages.clear();
        std::cout<<std::format("ETW segment={} error={} submitted={} displayed={} lost={} lastFPS={} low={:.1f} max_ms={:.2f} events={}\n",
            data.segment,data.error,data.accepted,data.shown,data.lost,data.frame.present.fps,
            data.frame.present.stats.low,data.frame.present.stats.worst,data.frame.present.events.size());
        timeline.reset();
    };
    while(!stop.stop_requested()){
        if(!enabled.load()){
            if(recorder && session)recorder->finish();
            finish();blocked=0;lastFocus=autoPid=0;
            if(data.phase!=Phase::Paused)publish(Phase::Paused);
            std::this_thread::sleep_for(150ms);continue;
        }
        if(!pid){
            unsigned focus=foreground();
            if(focus!=lastFocus){
                lastFocus=focus;
                autoPid=focus && focus!=GetCurrentProcessId() && deltaForce(focus)?focus:0;
            }
        }
        auto id=pid?pid:autoPid;
        if(session && id!=data.pid) finish();
        if(!id){
            blocked=0;
            if(data.phase!=Phase::Idle || !latest.load())publish(Phase::Idle);
            std::this_thread::sleep_for(250ms);continue;
        }
        if(blocked==id){std::this_thread::sleep_for(200ms);continue;}
        if(!session){
            data={};data.pid=id;data.segment=++segment;
            publish(Phase::Starting);
            session=std::make_unique<Session>();
            segmentStart=nowMs();
            data.error=session->start(id,recorder!=nullptr);
            if(data.error){
                blocked=id;finish();publish(Phase::Failed);continue;
            }
            priorLoss=0;nextStatus=0;
        }
        bool gone=session->process && WaitForSingleObject(session->process,0)==WAIT_OBJECT_0;
        session->flush();
        // 让消费线程先处理刚提交的批次，避免额外等待整轮采样周期。
        std::this_thread::sleep_for(15ms);
        std::vector<ProcessEvent> processes;
        session->consumer.DequeueProcessEvents(processes);
        for(auto& p:processes)if(p.ProcessId==id && !p.IsStartEvent)gone=true;
        if(gone || session->ended){
            if(!gone)data.error=ERROR_OPERATION_ABORTED;
            if(recorder)recorder->finish();
            blocked=id;finish();publish(gone?Phase::Exited:Phase::Failed);continue;
        }
        std::vector<std::shared_ptr<PresentEvent>> events;
        session->consumer.DequeuePresentEvents(events);
        auto now=nowMs();
        if(now>=nextStatus){
            EtwStatus status{};
            if(session->trace.QueryEtwStatus(&status)){
                uint64_t losses=uint64_t(status.mEtwEventsLost)+status.mEtwBuffersLost+status.mNumOverflowedPresents;
                if(losses>priorLoss){
                    data.lost+=losses-priorLoss;
                    timeline.reset();segmentStart=now;data.segment=++segment;
                }
                priorLoss=losses;
            }
            nextStatus=now+1000;
        }
        for(auto& e:events){
            if(e->ProcessId!=id) continue;
            auto at=e->PresentStartTime*scale();
            if(at<segmentStart || !e->SwapChainAddress) continue;
            if(e->IsLost){++data.lost;timeline.reset();segmentStart=at;data.segment=++segment;continue;}
            timeline.submit(e->SwapChainAddress,at);++data.accepted;
            if(e->FinalState!=PresentResult::Presented)continue;
            for(auto& [kind,qpc]:e->Displayed) if(qpc && qpc*scale()>=segmentStart){
                timeline.display(e->SwapChainAddress,qpc*scale());++data.shown;
            }
        }
        if(events.empty() && data.frame.stale && now-data.frame.at<1000){
            std::this_thread::sleep_for(155ms);
            continue;
        }
        data.frame=timeline.view(now);
        if(recorder && data.frame.chain && !recorder->error()){
            // 在实时快照合并之前取全部有效事件。只保留选中的交换链，不写出地址或 PID。
            Batch out;out.at=now;out.chain=data.frame.chain;out.segment=data.segment;out.lost=data.lost;
            out.fps=data.frame.display.fps>=0?data.frame.display.fps:data.frame.present.fps;
            for(const auto& e:events){
                if(e->ProcessId!=id || e->SwapChainAddress!=out.chain || e->IsLost)continue;
                auto at=e->PresentStartTime*scale();
                if(at<segmentStart)continue;
                RawFrame f{at};
                if(e->TimeInPresent)f.api=e->TimeInPresent*scale();
                if(e->GPUDuration && e->GPUStartTime && e->ReadyTime>=e->GPUStartTime){
                    f.busy=e->GPUDuration*scale();
                    auto total=(e->ReadyTime-e->GPUStartTime)*scale();
                    f.wait=std::max(0.,total-f.busy);
                }
                if(e->FinalState==PresentResult::Presented){
                    for(auto& time:e->Displayed)if(time.second && time.second*scale()>=segmentStart){
                        f.shown=time.second*scale();out.frames.push_back(f);
                    }
                }
                if(f.shown<0)out.frames.push_back(f);
            }
            if(!out.frames.empty())recorder->frames(std::move(out));
        }
        if(data.frame.present.count && ages.size()<2048)ages.push_back(data.frame.present.age);
        publish(Phase::Collecting);
        std::this_thread::sleep_for(155ms);
    }
    finish();
}
}
