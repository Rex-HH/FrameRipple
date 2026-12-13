#include "recorder.hpp"
#include <cmath>
#include <iostream>
namespace ripple {
Recorder::Recorder(std::filesystem::path directory,int fps,int adapter,int64_t epochMs)
    :root(std::move(directory)),target(fps),epoch(epochMs),gpu("gpu."+std::to_string(adapter)+"."){
    writer=std::thread([this]{
        try{work();}
        catch(const std::exception& ex){
            std::cerr<<"报告暂停 "<<ex.what()<<'\n';
            failed=true;recording=false;
        }
    });
}
Recorder::~Recorder(){
    {std::lock_guard guard(lock);closing=true;}
    cv.notify_one();
    writer.join();
}
void Recorder::post(Item item){
    if(failed)return;
    {
        std::lock_guard guard(lock);
        if(items.size()>=256){
            // 写入严重落后时停止收新数据，保留溢出前的连续片段。
            failed=true;closing=true;
        }else items.push_back(std::move(item));
    }
    cv.notify_one();
}
void Recorder::sample(double time,const Snapshot& values){
    Hardware h(time);
    auto get=[&](const std::string& key){
        auto it=values.find(key);
        if(it==values.end() || !it->second.value || !std::isfinite(*it->second.value))return absent;
        return *it->second.value;
    };
    auto limit=get("ram.limit"),commit=get("ram.commit");
    h.value={get(gpu+"busy"),get(gpu+"power"),get(gpu+"temperature"),get(gpu+"graphics"),
        get(gpu+"vram.used"),get("cpu.busy"),get("cpu.peak"),get("ram.used"),get("ram.available"),
        get("ram.pressure"),limit>=commit && commit>=0?limit-commit:absent,get("disk.read"),
        get("disk.latency.read"),get("disk.write"),get("disk.queue"),get("pages.in"),get("pages.out"),
        get(gpu+"clock.reasons")};
    post(h);
}
void Recorder::work(){
    MatchBuilder builder;
    for(;;){
        std::optional<Item> task;
        {
            std::unique_lock guard(lock);
            cv.wait(guard,[&]{return closing || !items.empty();});
            if(!items.empty()){task.emplace(std::move(items.front()));items.pop_front();}
        }
        if(!task)builder.finish(End::Closed);
        else if(auto b=std::get_if<Batch>(&*task))builder.consume(std::move(*b));
        else if(auto h=std::get_if<Hardware>(&*task)){
            builder.tick(h->at);builder.sample(*h);
        }else if(std::get<Control>(*task)==Control::Manual)builder.manual();
        else builder.finish(End::Closed);
        recording=builder.active();
        if(auto match=builder.take()){
            auto result=saveMatch(root,*match,target,epoch);
            std::cout<<"对局归档完成 "<<result.filename().string()<<'\n';
            ++reports;
        }
        if(!task)break;
    }
}
}
