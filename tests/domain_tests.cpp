#include "domain/frames.hpp"
#include <sstream>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace ripple;
void check(bool ok, const char* name) {
    if (!ok) throw std::runtime_error(name);
}
int main() {
    for(double fps:{60.,144.}){
        std::vector<double> series(300,1000/fps);
        auto a=summary(series);
        check(std::abs(a.fps-fps)<1e-8 && std::abs(a.low-fps)<1e-8,"fixed cadence");
        series.back()=48;
        auto b=summary(series);
        check(b.worst==48 && b.low<a.low && b.p99==a.p99,"single spike");
    }
    std::vector<double> sample(990,7);
    sample.insert(sample.end(),9,14);
    sample.push_back(48);
    auto s = summary(sample);
    check(s.p99==7 && s.worst==48 && std::abs(s.low-57.471264)<0.001,"tail");
    check(summary({7,7}).low==0,"short history");
    check(percentile({4,1,3,2},.5)==2,"nearest rank");
    check(!deltaPercent(80,0) && !deltaPercent(9,8),"counter reset");
    check(deltaPercent(2,8).value()==75 && deltaPercent(8,8).value()==0,"busy");
    // 纯合成夹具，含未显示帧、多个链、重复时间戳和缺失字段。
    std::istringstream csv(
        "Application,ProcessID,SwapChainAddress,Dropped,TimeInSeconds,msBetweenPresents,msBetweenDisplayChange\r\n"
        "\"demo,1.exe\",7,0x1,0,0.1,7,7\r\n"
        "app,7,0x1,0,0.114,7,14\n"
        "app,7,0x1,1,0.107,0,0\n"
        "app,7,0x1,0,0.114,7,14\n"
        "app,7,0x2,0,0.112,7,NA\n"
        "app,8,0x1,0,0.118,48,48\n"
        "app,8,0x1,0,0.119,NaN,inf\n"
        "broken\n");
    auto r=readV1(csv);
    auto& t=r.tracks.at("7/0x1");
    check(r.tracks.size()==3 && t.present.size()==2 && t.dropped==1,"group");
    check(t.rows==3 && t.reordered==1 && t.zeroPresent==1,"late drop");
    check(std::abs(t.present[0]-7)<1e-6 && std::abs(t.present[1]-7)<1e-6,"sorted");
    check(t.display==std::vector<double>({7,14}) && r.invalid==3,"display");
    check(r.tracks.at("7/0x2").display.empty(),"no fake zeros");
    std::istringstream bad("CPUStartQPC,DisplayedTime\n");
    bool rejected=false;
    try { readV1(bad); } catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"wrong schema");
    std::cout<<"OK\n";
}
