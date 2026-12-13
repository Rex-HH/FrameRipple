#include "domain/timeline.hpp"
#include <stdexcept>
#include <cmath>
#include <iostream>
#include "frames/history.hpp"
#include <sstream>
using namespace ripple;

void require(bool ok,const char* why){
    if(!ok) throw std::runtime_error(why);
}
int main()try{
    Timeline t;
    // 144 FPS 稳定两秒后出现 48 ms 长帧，提交与实际显示时间相差 3 ms。
    double now=1000;
    for(int i=0;i<440;i++){
        now+=1000./144;
        t.submit(1,now);
        t.display(1,now+3);
        if(i%4==0)t.submit(2,now);
    }
    t.submit(1,now);
    auto a=t.view(now+5);
    require(a.chain==1 && a.present.fps==144 && a.display.fps==144,"active chain");
    require(std::abs(a.present.stats.low-144)<.01,"1% low");
    t.submit(1,now+48);t.submit(1,now+54);t.submit(1,now+104);
    t.display(1,now+107);
    auto b=t.view(now+110);
    require(b.present.events.size()==1 && std::abs(b.present.events[0].peak-50)<1e-6,"merge");
    require(std::abs(b.display.stats.worst-104)<1e-6 && std::abs(b.present.stats.worst-50)<1e-6,"tracks");
    require(std::abs(b.present.buckets.back()-50)<1e-6,"retain peak");
    History history;
    auto past=std::make_shared<Sample>();
    past->at=now-50;past->values["cpu.busy"].value=37.25;
    past->values["ram.pressure"].value=91.25;
    history.add(past);
    auto future=std::make_shared<Sample>();
    future->at=now+200;future->values["cpu.busy"].value=99;
    history.add(future);
    auto append=[&](FrameView v){
        auto d=std::make_shared<Capture>();
        d->phase=Phase::Collecting;d->segment=1;d->pid=123456;
        d->frame=std::move(v);
        history.add(d);
    };
    append(a);append(b);append(b);
    require(history.entries().size()==2,"deduplicate");
    history.toggle(true);
    require(history.current() && history.current()->hardware==past,"hardware timestamp");
    history.seek(-1);
    require(history.current()->at()==a.at,"rewind");
    history.seek(1);
    require(history.current()->at()==b.at,"forward");
    std::ostringstream csv;
    writeHistory(csv,history.entries(),0);
    require(csv.str().find("37.250")!=std::string::npos &&
            csv.str().find("commit_pct")!=std::string::npos &&
            csv.str().find("91.250")!=std::string::npos &&
            csv.str().find("123456")==std::string::npos,"export");
    auto late=b;late.at+=121000;late.present.age=0;
    append(late);
    require(history.entries().size()==2,"frozen review");
    history.resume();
    require(history.entries().size()==1 && !history.entries().front().hardware,"eviction");
    require(t.view(now+3200).stale,"stale");
    t.reset();
    require(!t.view(now+3200).chain,"segment");
    // 未显示提交晚到。回补后两帧均为 7ms，不能误报 14ms。
    for(int i=0;i<301;i++) if(i!=299)t.submit(1,1000+i*7.);
    t.submit(1,1000+299*7.);
    auto c=t.view(3101);
    require(c.present.stats.worst==7 && c.display.count==0,"out of order");
    require(t.view(36000).present.count==0,"history eviction");
    for(int i=0;i<20;i++)t.submit(3,40000+i*16.);
    auto d=t.view(40305);
    require(d.chain==3 && !d.present.stats.low && d.present.fps<0,"new chain warmup");
}catch(const std::exception& e){
    std::cerr<<e.what()<<'\n';
    return 1;
}
