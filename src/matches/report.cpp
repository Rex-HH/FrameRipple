#include "report.hpp"
#include "report_page.hpp"
#include <algorithm>
#include <ctime>
#include <format>
#include <fstream>
#include <stdexcept>
#include <numeric>

namespace ripple {
namespace {
namespace fs=std::filesystem;
struct Second {
    int count=0,slow=0,sample=-1;
    double sum=0,worst=0,busy=0;
    int busyCount=0;
};
std::string number(double v){
    return v>=0?std::format("{:.4f}",v):"";
}
std::string js(double v){return v>=0?std::format("{:.3f}",v):"null";}
std::string clockAt(int64_t epoch,double time,bool file=false){
    auto ms=epoch+int64_t(time);
    auto raw=std::time_t(ms/1000);
    std::tm t{};
#ifdef _WIN32
    localtime_s(&t,&raw);
#else
    localtime_r(&raw,&t);
#endif
    char text[32]{};
    std::strftime(text,sizeof(text),file?"%Y%m%d-%H%M%S":"%H:%M:%S",&t);
    return std::format("{}{}{:03}",text,file?"-":".",ms%1000);
}
std::ofstream create(const fs::path& path){
    std::ofstream out;
    out.exceptions(std::ios::badbit|std::ios::failbit);
    out.open(path,std::ios::binary);
    return out;
}
constexpr auto fields="gpu_pct,power_w,temp_c,graphics_mhz,vram_gib,cpu_pct,peak_pct,ram_gib,available_gib,"
    "commit_pct,headroom_gib,read_mib_s,read_ms,write_mib_s,disk_queue,pages_in_s,pages_out_s,clock_mask";
void hardware(std::ostream& out,const Hardware* h){
    for(int k=0;k<Fields;k++){
        out<<',';
        if(h)out<<number(h->value[k]);
    }
}
const char* reason(End e){
    switch(e){
        case End::Idle:return "前台帧中断 45 秒";
        case End::Manual:return "手动结束";
        case End::Lobby:return "推测已回大厅";
        case End::Capacity:return "达到分卷上限";
        default:return "监控或采集结束";
    }
}
}
fs::path saveMatch(const fs::path& root,Match& m,int target,int64_t epoch){
    auto a=analyzeMatch(m);
    if(m.frames.empty())throw std::runtime_error("没有采集到帧");
    auto start=m.frames.front().submit;
    auto end=std::max(m.frames.back().submit,m.frames.back().shown);
    fs::create_directories(root);
    // 仅限制自动报告，不删除用户的历史文件。预留临时输出和系统空间。
    uintmax_t used=0;
    for(const auto& f:fs::directory_iterator(root)){
        if(!f.is_directory() || f.is_symlink() || !f.path().filename().wstring().starts_with(L"match-"))continue;
        for(const auto& item:fs::directory_iterator(f))if(item.is_regular_file())used+=item.file_size();
    }
    if(!canStore(used,fs::space(root).available,m.frames.size(),a.slow))
        throw std::runtime_error("对局目录达到限额或磁盘空间不足");
    auto name="match-"+clockAt(epoch,start,true);
    fs::path dir,tmp;
    for(int i=0;;++i){
        dir=root/(i?name+"-"+std::to_string(i):name);
        tmp=dir;tmp+=".partial";
        if(!fs::exists(dir) && fs::create_directory(tmp))break;
    }
    auto frames=create(tmp/"frames.csv");
    frames<<"section,submit_ms,shown_ms,present_api_ms,gpu_busy_ms,gpu_wait_ms\n";
    for(auto& f:m.frames)frames<<std::format("{},{:.4f},{},{},{},{}\n",f.section,f.submit-start,
        number(f.shown<0?absent:f.shown-start),number(f.api),number(f.busy),number(f.wait));
    frames.close();
    unsigned masks=0,powerLimit=0,thermal=0;
    double minFree=absent;
    auto samples=create(tmp/"hardware.csv");
    samples<<"elapsed_ms,"<<fields<<'\n';
    for(auto& h:m.samples)if(h.at>=start-2500 && h.at<=end){
        if(h.at>=start){
            if(h.value[ClockFlags]>=0){
                // NVML 时钟限制掩码。只统计实际返回原因的采样点。
                auto flags=static_cast<uint64_t>(h.value[ClockFlags]);
                ++masks;powerLimit+=(flags&4)!=0;thermal+=(flags&0x60)!=0;
            }
            double free=h.value[Headroom];
            if(free>=0 && (minFree<0 || free<minFree))minFree=free;
        }
        samples<<std::format("{:.3f}",h.at-start);hardware(samples,&h);samples<<'\n';
    }
    samples.close();
    auto spikes=create(tmp/"spikes.csv");
    spikes<<"local_time,elapsed_ms,section,display_ms,cpu_side_ms,gpu_busy_ms,gpu_wait_ms,sensor_age_ms,"<<fields<<'\n';
    std::map<int,Second> bins;
    std::vector<const Moment*> top;
    int busyCount=0,over=0,waitCount=0;
    double busy=0;
    for(auto& x:a.moments){
        auto& b=bins[int((x.at-start)/1000)];
        ++b.count;b.sum+=x.duration;b.worst=std::max(b.worst,x.duration);
        if(x.sample>=0)b.sample=x.sample;
        if(x.busy>=0){
            ++b.busyCount;b.busy+=x.busy;
            ++busyCount;busy+=x.busy;over+=x.busy>1000./target;
        }
        if(x.duration<=1000./60)continue;
        ++b.slow;
        if(x.wait>x.duration*.5 && x.cpu>1000./60)++waitCount;
        auto h=x.sample>=0?&m.samples[x.sample]:nullptr;
        spikes<<std::format("{},{:.3f},{},{:.4f},{},{},{},{}",clockAt(epoch,x.at),x.at-start,
            x.section,x.duration,number(x.cpu),number(x.busy),number(x.wait),h?number(x.at-h->at):"");
        hardware(spikes,h);spikes<<'\n';
        top.push_back(&x);
    }
    spikes.close();
    auto n=std::min(size_t(24),top.size());
    std::partial_sort(top.begin(),top.begin()+n,top.end(),[](auto a,auto b){return a->duration>b->duration;});
    auto page=create(tmp/"report.html");
    // 只把序列化的数值、程序生成的日期和固定枚举放入离线页面。
    page<<"<!doctype html><html lang=\"zh-CN\"><meta charset=\"utf-8\"><script>const report={";
    page<<std::format("date:'{}',start:'{}',end:'{}',reason:'{}',target:{},n:{},cuts:{},lost:{},slow:{},severe:{},",
        name.substr(6,8),clockAt(epoch,start),clockAt(epoch,end),reason(m.reason),target,
        a.moments.size(),a.cuts,m.losses,a.slow,a.severe);
    page<<std::format("fps:{},low:{},p99:{},worst:{},submit:{},busy:{},measured:{},over:{},wait:{},",
        js(a.moments.empty()?absent:a.display.fps),js(a.display.low>0?a.display.low:absent),
        js(a.moments.empty()?absent:a.display.p99),js(a.moments.empty()?absent:a.display.worst),
        js(a.submits?a.present.fps:absent),js(busyCount?busy/busyCount:absent),busyCount,over,waitCount);
    page<<std::format("masks:{},powerLimit:{},thermal:{},minFree:{},",masks,powerLimit,thermal,js(minFree));
    page<<"top:[";
    for(size_t i=0;i<n;i++){
        const auto& x=*top[i];
        auto val=[&](Field k){return js(x.sample>=0?m.samples[x.sample].value[k]:absent);};
        page<<std::format("['{}',{},{},{},{},{},{},{},{},{},{}],",clockAt(epoch,x.at),
            int((x.at-start)/1000),js(x.duration),js(x.cpu),js(x.busy),js(x.wait),val(Gpu),
            val(Peak),val(Commit),val(Read),val(Headroom));
    }
    page<<"],seconds:[";
    auto seconds=create(tmp/"seconds.csv");
    seconds<<"local_time,elapsed_s,intervals,fps,peak_ms,over_16ms,gpu_busy_ms,"<<fields<<'\n';
    for(auto& [i,b]:bins){
        auto h=b.sample>=0?&m.samples[b.sample]:nullptr;
        auto v=[&](Field k){return js(h?h->value[k]:absent);};
        double fps=b.sum>=750?1000*b.count/b.sum:absent;
        double cost=b.busyCount?b.busy/b.busyCount:absent;
        auto time=clockAt(epoch,start+1000.*i).substr(0,8);
        seconds<<std::format("{},{},{},{},{:.4f},{},{}",time,i,b.count,number(fps),b.worst,b.slow,number(cost));
        hardware(seconds,h);seconds<<'\n';
        page<<std::format("[{},'{}',{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}],",
            i,time,js(fps),js(b.worst),v(Gpu),v(Commit),v(Read),v(Peak),v(Power),v(Temp),v(Available),
            v(Headroom),js(cost),v(ClockMHz),v(Vram),v(ReadDelay),v(PageOut));
    }
    seconds.close();
    page<<"]};</script>"<<reportPage;
    page.close();
    auto done=create(tmp/"complete.txt");
    done<<"FrameRipple Match v1\n"<<name<<"\n"<<a.moments.size()<<" intervals\n";
    done.close();
    fs::rename(tmp,dir);
    return dir;
}
}
