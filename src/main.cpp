#include "config/settings.hpp"
#include "providers/sensors.hpp"
#include "domain/frames.hpp"
#include "render/window.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <iostream>
#include <thread>
#include <format>

using namespace ripple;
namespace {
int parse(const wchar_t* arg,int min,int max) {
    size_t end{};
    auto v=std::stoi(arg,&end);
    if(arg[end] || v<min || v>max) throw std::invalid_argument("参数超出范围");
    return v;
}
int probe(int count) {
    using namespace std::chrono;
    auto displays=screens();
    for(size_t i=0;i<displays.size();i++) {
        const auto& s=displays[i];
        std::cout<<std::format("屏幕 {} {} {}x{} 约 {:.0f} Hz | {}\n",i,s.primary?"主屏":"副屏",
                               s.width,s.height,s.hz,s.adapter);
    }
    if(displays.size()<2) std::cout<<"未检测到第二块活动屏幕\n";
    Sensors sensors;
    for(size_t i=0;i<sensors.devices.size();i++)
        std::cout<<std::format("NVML {} | {}\n",i,sensors.devices[i]);
    std::vector<double> costs;
    for(int i=0;i<count;i++){
        auto start=steady_clock::now();
        auto data=sensors.sample();
        costs.push_back(duration<double,std::milli>(steady_clock::now()-start).count());
        if(i==0 || i==count-1) {
            std::cout<<std::format("--- {}/{} ---\n",i+1,count);
            for(auto& [key,m]:data){
                auto value=m.value?std::format("{:.3f}",*m.value):"["+m.status+"]";
                std::cout<<std::format("{:<24} {:>16} {}\n",key,value,m.unit);
            }
        }
        if(i+1<count) std::this_thread::sleep_until(start+seconds(1));
    }
    std::cout<<std::format("整组采样耗时 n={} median={:.3f} ms P95={:.3f} ms\n",count,
                           percentile(costs,.5),percentile(costs,.95));
    return 0;
}
int analyze(const wchar_t* path) {
    std::ifstream file{std::filesystem::path(path)};
    if(!file) throw std::runtime_error("无法打开 CSV 文件");
    auto r=readV1(file);
    std::cout<<"无效或重复记录 "<<r.invalid<<"\n";
    auto print=[](const char* name,const auto& ms) {
        if(ms.empty()){std::cout<<name<<" 无有效间隔\n";return;}
        auto s=summary(ms);
        std::cout<<std::format("{} n={} FPS={:.2f} P99={:.3f} ms max={:.3f} ms 1% Low={}\n",
            name,ms.size(),s.fps,s.p99,s.worst,s.low>0?std::format("{:.2f}",s.low):"--");
    };
    bool any=false;
    for(auto& [key,t]:r.tracks) {
        std::cout<<std::format("PID/链 {} 记录={} 晚到={} 原始零间隔={} 未显示={} 缺显示间隔={}\n",
            key,t.rows,t.reordered,t.zeroPresent,t.dropped,t.missing);
        print("提交",t.present);print("显示",t.display);
        any|=!t.present.empty() || !t.display.empty();
    }
    if(!any) throw std::runtime_error("没有有效帧，检查目标和权限");
    return r.invalid?2:0;
}
}
int wmain(int argc,wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    try {
        std::wstring cmd=argc<2?L"live":argv[1];
        if(cmd==L"check-settings" && argc==3){loadSettings(argv[2]);return 0;}
        if(cmd==L"probe" && argc<=3) return probe(argc==3?parse(argv[2],2,3600):3);
        if(cmd==L"analyze" && argc==3) return analyze(argv[2]);
        if(cmd==L"live" || cmd==L"bench" || cmd==L"pulse") {
            WindowOptions o;
            o.preferences=argc==1;
            if(argc==1) {
                DWORD names[2]{};
                if(GetConsoleProcessList(names,2)==1) FreeConsole();
            }
            o.live=cmd==L"live";o.pulse=cmd==L"pulse";
            o.seconds=o.live?0:10;
            for(int i=2;i<argc;i++) {
                std::wstring k=argv[i];
                if(k==L"--gdi" && !o.pulse) o.gdi=true;
                else if(k==L"--record-dir" && o.live && i+1<argc)o.reportDir=argv[++i];
                else if(k==L"--config" && o.live && i+1<argc) o.path=argv[++i];
                else if(k==L"--light") o.light=true;
                else if(k==L"--hardware" && o.live) o.hardware=true;
                else if(k==L"--pid" && o.live && i+1<argc) o.pid=parse(argv[++i],1,INT_MAX);
                else if(k==L"--target" && o.live && i+1<argc) o.target=parse(argv[++i],1,1000);
                else if(k==L"--seconds" && i+1<argc) o.seconds=parse(argv[++i],1,3600);
                else if(k==L"--screen" && i+1<argc) o.screen=parse(argv[++i],0,63);
                else if(k==L"--gpu" && i+1<argc && o.live) o.gpu=parse(argv[++i],0,63);
                else if(k==L"--hz" && i+1<argc && !o.pulse) o.hz=parse(argv[++i],0,10);
                else throw std::invalid_argument("未知或不适用的选项，运行 help 查看");
            }
            if(o.live && !o.hz) throw std::invalid_argument("实时刷新率须大于零");
            return window(o);
        }
        std::cout<<"FrameRipple | 微澜 游戏预览\nprobe [2..3600] | analyze <v1.csv>\n"
                   "live [--gpu N] [--hardware] [--pid N] [--target FPS] [--config 文件] [--record-dir 目录] | bench | pulse\n"
                   "选项 --screen N --seconds N --light --gdi --hz 0..10\n";
        return cmd==L"help"?0:1;
    } catch(const std::exception& e) {std::cerr<<"错误 "<<e.what()<<"\n";return 1;}
}
