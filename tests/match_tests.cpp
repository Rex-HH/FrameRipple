#include "domain/match.hpp"
#include "matches/report.hpp"
#include "matches/recorder.hpp"
#include <iostream>
#include <stdexcept>
#include <fstream>
#include <algorithm>
using namespace ripple;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
}
int main(int argc,char** argv)try{
    // 测试专用的脱敏数值回放文件。只读相对时间、帧量和硬件列。
    if(argc==4 && std::string(argv[1])=="--replay"){
        std::ifstream file(argv[2]);
        file.exceptions(std::ios::failbit|std::ios::badbit);
        int64_t epoch;
        size_t frames,samples;
        file>>epoch>>frames>>samples;
        check(frames>0 && frames<=800000 && samples<=10000,"size");
        Match replay;
        for(size_t i=0;i<frames;i++){
            RawFrame f;
            file>>f.submit>>f.shown>>f.api>>f.busy>>f.wait>>f.section;
            replay.frames.push_back(f);
        }
        for(size_t i=0;i<samples;i++){
            Hardware h;file>>h.at;
            for(auto& v:h.value)file>>v;
            replay.samples.push_back(h);
        }
        std::cout<<saveMatch(argv[3],replay,144,epoch)<<'\n';
        return 0;
    }
    check(!canStore(512ULL*1024*1024,UINT64_MAX,100,0),"archive quota");
    check(!canStore(0,128ULL*1024*1024,100,0),"disk pressure");
    MatchBuilder recorder;
    double t=10000;
    auto seconds=[&](int seconds,int hz,int gpu,int segment=1){
        for(int s=0;s<seconds;s++){
            Hardware h{t};h.value[Gpu]=gpu;h.value[Commit]=94;
            recorder.sample(h);
            Batch b;b.at=t+1000;b.fps=hz;b.segment=segment;b.chain=42;
            for(int i=0;i<hz;i++){
                auto now=t+i*1000./hz;
                b.frames.push_back({now,now+10,0.25,6,1});
            }
            recorder.consume(std::move(b));t+=1000;
        }
    };
    seconds(18,60,40);
    check(!recorder.active(),"lobby");
    seconds(12,144,98);
    check(recorder.active(),"activation");
    t+=6000;
    seconds(6,144,98,2);
    seconds(16,60,40,2);
    auto game=recorder.take();
    check(game && !recorder.active(),"automatic finish");
    auto result=analyzeMatch(*game);
    check(result.display.worst<7 && result.display.fps>143.9 && result.cuts==1,"gap not a frame");
    check(result.moments.size()==18*144-2,"full pre-roll, no lobby");
    check(!recorder.take(),"duplicate report");
    seconds(7,120,98,3);
    recorder.tick(t+46000);
    check(recorder.take().has_value(),"timeout");
    // 晚到的提交和重复显示不能形成尖峰。关联时绝不取未来的硬件样本。
    Match m;
    m.frames={{0,10,0.3,6,0,1},{7,17,0.4,6,1,1},{116,130,0.3,8,99,1},
              {12,-1,0.5,4,0,1},{116,130,0.3,8,99,1},{130,140,0.3,7,0,1}};
    Hardware v{5};v.value[Gpu]=95;m.samples.push_back(v);
    v.at=100;v.value[Gpu]=50;m.samples.push_back(v);
    auto a=analyzeMatch(m);
    check(a.moments.size()==3 && a.display.worst==113 && a.slow==1,"chronology");
    check(a.moments[1].sample==0 && a.moments[1].cpu==103.5 && a.moments[1].wait==99,"attribution");
    check(a.display.low==0 && a.present.worst==104,"separate tracks");
    Match missing;
    missing.frames={{1,-1},{9,-1}};
    auto empty=analyzeMatch(missing);
    check(empty.moments.empty() && empty.submits==1,"missing display track");
    MatchBuilder changed;
    changed.manual();
    changed.consume({10,1,3,0,60,{{1,2},{8,9}}});
    changed.consume({400,1,4,0,60,{{300,305},{307,312}}});
    changed.manual();
    auto hand=changed.take();
    check(hand && hand->reason==End::Manual && analyzeMatch(*hand).display.worst==7,"manual chain");
    if(argc>1){
        auto root=std::filesystem::path(argv[1]);
        auto folder=saveMatch(root,m,144,1700000000000LL);
        for(auto name:{"report.html","frames.csv","seconds.csv","spikes.csv","hardware.csv","complete.txt"})
            check(std::filesystem::file_size(folder/name)>0,"file");
        auto noDisplay=saveMatch(root,missing,144,1700000000000LL);
        check(folder!=noDisplay,"collision");
        // 模拟归档队列尚未排空时退出，最后一个批次也须落盘。
        {
            Recorder writer(root/"shutdown",144,0,1700000000000LL);
            writer.manual();writer.frames({150,1,4,0,90,{{1,5},{8,12},{15,19}}});
        }
        check(std::filesystem::exists(std::filesystem::directory_iterator(root/"shutdown")->path()/"complete.txt"),"drain");
        bool denied=false;
        try{saveMatch(folder/"frames.csv",m,144,1700000000000LL);}catch(const std::exception&){denied=true;}
        check(denied,"unwritable path");
        std::ifstream file(folder/"report.html");
        std::string html((std::istreambuf_iterator<char>(file)),{});
        check(html.find("113.0")!=std::string::npos && html.find("nan")==std::string::npos,"offline report");
        check(html.find("http:")==std::string::npos && html.find("https:")==std::string::npos,"offline only");
    }
    std::cout<<"OK\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
