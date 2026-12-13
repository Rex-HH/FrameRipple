#include "frames.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace ripple {
std::optional<double> deltaPercent(uint64_t idle,uint64_t total) {
    if (!total || idle>total) return {};
    return 100.0*(total-idle)/total;
}
double percentile(std::vector<double> values,double q) {
    if(values.empty() || !(q>0 && q<=1)) throw std::invalid_argument("分位数参数无效");
    auto it=values.begin()+static_cast<ptrdiff_t>(std::ceil(q*values.size()))-1;
    std::nth_element(values.begin(),it,values.end());
    return *it;
}
Stats summary(std::vector<double> ms) {
    if(ms.empty()) return {};
    std::sort(ms.begin(),ms.end());
    auto n=ms.size(), tail=(n+99)/100;
    Stats s;
    s.fps=1000.0*n/std::accumulate(ms.begin(),ms.end(),0.0);
    s.p99=ms[n-(n/100)-1];
    s.worst=ms.back();
    if(n>=100) s.low=1000.0*tail/std::accumulate(ms.end()-tail,ms.end(),0.0);
    return s;
}

namespace {
// 固定解析 PresentMon 2.6.1 的 v1 输出，不接受日期、本地化小数或不同时间域。
std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> out(1);
    bool quoted=false;
    for(char c:line) {
        if(c=='"') quoted=!quoted;
        else if(c==',' && !quoted) out.emplace_back();
        else if(c!='\r') out.back()+=c;
    }
    if(quoted) return {};
    return out;
}
std::optional<double> number(const std::string& x) {
    double v=0;
    auto [p,ec]=std::from_chars(x.data(),x.data()+x.size(),v);
    if(ec!=std::errc{} || p!=x.data()+x.size() || !std::isfinite(v) || v<0) return {};
    return v;
}
}
Report readV1(std::istream& in) {
    Report r;
    std::string line;
    std::getline(in,line);
    if(line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
    auto h=split(line);
    auto column=[&](std::string name){
        auto it=std::find(h.begin(),h.end(),name);
        if(it==h.end()) throw std::invalid_argument("缺少 PresentMon v1 列 "+name);
        return it-h.begin();
    };
    auto pid=column("ProcessID"),chain=column("SwapChainAddress"),drop=column("Dropped");
    auto stamp=column("TimeInSeconds"),pres=column("msBetweenPresents"),disp=column("msBetweenDisplayChange");
    // M0 的有限时长离线样本。部分未显示帧可能晚到，其 msBetweenPresents 为零。
    // 先按链和 Present 时间去重，再对时间求差，保留这些真实的提交。
    struct Frame { bool dropped; double present,display; };
    std::map<std::string,std::map<double,Frame>> ordered;
    while(std::getline(in,line)) {
        if(line.empty()) continue;
        auto f=split(line);
        if(f.size()!=h.size() || f[pid].empty() || f[chain].empty() ||
           f[pid].find_first_not_of("0123456789")!=std::string::npos ||
           f[chain].find_first_not_of("0123456789abcdefABCDEFxX")!=std::string::npos ||
           (f[drop]!="0" && f[drop]!="1")) {++r.invalid;continue;}
        auto time=number(f[stamp]),p=number(f[pres]),d=number(f[disp]);
        if(!time || !p || (!d && f[disp]!="NA" && !f[disp].empty())) {++r.invalid;continue;}
        auto key=f[pid]+"/"+f[chain];
        auto& frames=ordered[key];
        bool late=!frames.empty() && frames.rbegin()->first>*time;
        if(!frames.emplace(*time,Frame{f[drop]=="1",*p,d.value_or(0)}).second) {
            ++r.invalid;continue;
        }
        if(late) ++r.tracks[key].reordered;
    }
    if(in.bad()) throw std::runtime_error("CSV 读取失败");
    for(auto& [key,frames]:ordered) {
        auto& t=r.tracks[key];
        t.rows=frames.size();
        std::optional<double> previous;
        for(auto& [time,f]:frames) {
            if(f.present==0) ++t.zeroPresent;
            if(previous) t.present.push_back((time-*previous)*1000);
            previous=time;
            if(f.dropped) ++t.dropped;
            else if(f.display>0) t.display.push_back(f.display);
            else ++t.missing;
        }
    }
    return r;
}
}
