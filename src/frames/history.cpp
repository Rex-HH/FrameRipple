#include "history.hpp"
#include <ostream>
#include <format>
namespace ripple {
// 只导出结果，不写入 PID、程序路径、交换链地址及绝对系统时间。
void writeHistory(std::ostream& out,const std::deque<Record>& rows,int gpu){
    if(rows.empty())throw std::invalid_argument("没有可导出的帧历史");
    out<<"elapsed_ms,segment,track,age_ms,fps,low_1,p99_ms,max_ms,events,last_spike_ms,"
          "latest_bucket_peak_ms,gaps,sensor_age_ms,cpu_busy_pct,gpu_busy_pct,gpu_temp_c,"
          "gpu_power_w,vram_gib,ram_gib,read_mib_s,write_mib_s,"
          "cpu_peak_pct,commit_pct,ram_used_pct,read_ms,write_ms,disk_queue,rx_mbps,tx_mbps\n";
    auto prefix=std::format("gpu.{}.",gpu);
    uint64_t segment=0,chain=0;
    int group=0;
    for(const auto& row:rows) {
        auto& d=*row.data;
        if(segment!=d.segment || chain!=d.frame.chain){++group;segment=d.segment;chain=d.frame.chain;}
        auto metric=[&](const std::string& name){
            if(!row.hardware)return std::string{};
            auto& sample=row.hardware->values;
            auto it=sample.find(name);
            if(it==sample.end() || !it->second.value)return std::string{};
            return std::format("{:.3f}",*it->second.value);
        };
        for(bool show:{false,true}){
            auto& t=show?d.frame.display:d.frame.present;
            if(!t.count)continue;
            out<<std::format("{:.2f},{},{},{:.2f},",row.at()-rows.front().at(),group,
                show?"display":"present",t.age);
            if(t.fps>=0)out<<t.fps;
            out<<',';
            if(t.stats.low)out<<std::format("{:.2f}",t.stats.low);
            out<<std::format(",{:.3f},{:.3f},{},",t.stats.p99,t.stats.worst,t.events.size());
            if(!t.events.empty())out<<std::format("{:.3f}",t.events.back().peak);
            out<<std::format(",{:.3f},{},",t.buckets.back(),d.lost);
            if(row.hardware)out<<std::format("{:.2f}",row.at()-row.hardware->at);
            out<<','<<metric("cpu.busy")<<','<<metric(prefix+"busy")<<','<<metric(prefix+"temperature")
               <<','<<metric(prefix+"power")<<','<<metric(prefix+"vram.used")<<','<<metric("ram.used")
               <<','<<metric("disk.read")<<','<<metric("disk.write");
            for(auto id:{"cpu.peak","ram.pressure","ram.percent","disk.latency.read","disk.latency.write",
                         "disk.queue","net.rx","net.tx"})out<<','<<metric(id);
            out<<'\n';
        }
    }
    out.flush();
    if(!out)throw std::runtime_error("历史写入失败");
}
}
