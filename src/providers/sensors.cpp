#include "sensors.hpp"
#include "domain/frames.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <iphlpapi.h>
#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace ripple {
using Microsoft::WRL::ComPtr;
using namespace std::chrono;
namespace {
constexpr double GiB=1073741824.0;
uint64_t ticks(FILETIME t) {return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
std::string utf8(const wchar_t* s) {
    int n=WideCharToMultiByte(CP_UTF8,0,s,-1,nullptr,0,nullptr,nullptr);
    if(!n) return {};
    std::string str(n,'\0');
    WideCharToMultiByte(CP_UTF8,0,s,-1,str.data(),n,nullptr,nullptr);
    str.pop_back();
    return str;
}
std::string errorCode(unsigned long code) {
    return std::format("{}:0x{:08X}",code==ERROR_ACCESS_DENIED?"denied":"error",code);
}
struct CpuTimes { uint64_t idle,kernel,user; };
struct NetCounters {uint64_t rx,tx; steady_clock::time_point stamp;};
struct DiskPdh {
    PDH_HQUERY query{};
    std::array<PDH_HCOUNTER,2> counters{};
    std::array<PDH_STATUS,2> state{};
    bool warm=false;
    DiskPdh() {
        auto rc=PdhOpenQueryW(nullptr,0,&query);
        const wchar_t* paths[]={LR"(\PhysicalDisk(_Total)\Disk Read Bytes/sec)",
                                LR"(\PhysicalDisk(_Total)\Disk Write Bytes/sec)"};
        for(int i=0;i<2;i++) state[i]=rc?rc:PdhAddEnglishCounterW(query,paths[i],0,&counters[i]);
    }
    ~DiskPdh() {if(query) PdhCloseQuery(query);}
    void sample(Snapshot& out) {
        auto collect=query?PdhCollectQueryData(query):PDH_INVALID_HANDLE;
        for(int i=0;i<2;i++) {
            auto& v=out[i?"disk.write":"disk.read"];
            v.unit="MiB/s";
            auto rc=state[i]?state[i]:collect;
            if(rc) {v.status=errorCode(rc);continue;}
            if(!warm) {v.status="warmup";continue;}
            PDH_FMT_COUNTERVALUE value{};
            rc=PdhGetFormattedCounterValue(counters[i],PDH_FMT_DOUBLE,nullptr,&value);
            if(rc || value.CStatus>1) v.status=errorCode(rc?rc:value.CStatus);
            else v.value=value.doubleValue/1048576.0;
        }
        warm=collect==ERROR_SUCCESS;
    }
};
// 仅声明 x64 的稳定 C ABI。缺库、缺入口和设备不支持均保留为显式状态。
struct NvDevice;
using Device=NvDevice*;
struct NvMem {uint64_t total,free,used;};
struct NvUtil {unsigned gpu,memory;};
static_assert(sizeof(NvMem)==24 && sizeof(NvUtil)==8);
struct Nvml {
    HMODULE lib{};
    int initCode=-1;
    std::vector<Device> handles;
    template<typename... T> int call(const char* name,T... args) {
        using F=int(*)(T...);
        F f{};
        if(!lib) return -1;
        auto p=GetProcAddress(lib,name);
        static_assert(sizeof(f)==sizeof(p));
        memcpy(&f,&p,sizeof(f));
        return f?f(args...):-2;
    }
    static std::string reason(int rc) {
        switch(rc) {
          case -1:return "no-library";
          case -2:return "no-symbol";
          case 3:return "unsupported";
          case 4:return "denied";
          case 15:return "device-lost";
          default:return "nvml:"+std::to_string(rc);
        }
    }
    void close() {
        if(!initCode) call("nvmlShutdown");
        if(lib) FreeLibrary(lib);
        lib=nullptr;initCode=-1;handles.clear();
    }
    ~Nvml(){close();}
    void open(std::vector<std::string>& devices) {
        close();devices.clear();
        lib=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        initCode=call("nvmlInit_v2");
        if(initCode){devices.push_back("NVML "+reason(initCode));return;}
        unsigned n{};
        auto rc=call("nvmlDeviceGetCount_v2",&n);
        if(rc || !n){devices.push_back(rc?reason(rc):"no-device");return;}
        for(unsigned i=0;i<n;i++){
            Device d{};
            rc=call("nvmlDeviceGetHandleByIndex_v2",i,&d);
            handles.push_back(rc?nullptr:d);
            char name[128]{};
            if(!rc) rc=call("nvmlDeviceGetName",d,name,128u);
            devices.push_back(rc?reason(rc):name);
        }
    }
    bool sample(Snapshot& out) {
        bool lost=false;
        for(size_t i=0;i<handles.size();i++) {
            auto d=handles[i];
            auto prefix=std::format("gpu.{}.",i);
            if(!d){out[prefix+"status"]={{},"","unavailable"};continue;}
            auto put=[&](const char* key,int rc,double value,const char* unit){
                auto& m=out[prefix+key];
                m.unit=unit;
                if(rc) m.status=reason(rc);
                else m.value=value;
                if(rc==15 || rc==1) lost=true;
            };
            NvMem mem{};
            int rc=call("nvmlDeviceGetMemoryInfo",d,&mem);
            put("vram.used",rc,mem.used/GiB,"GiB");
            put("vram.total",rc,mem.total/GiB,"GiB");
            NvUtil u{};
            rc=call("nvmlDeviceGetUtilizationRates",d,&u);
            put("busy",rc,u.gpu,"%");
            put("memory.busy",rc,u.memory,"%");
            unsigned v{};
            rc=call("nvmlDeviceGetTemperature",d,0u,&v);
            put("temperature",rc,v,"C");
            rc=call("nvmlDeviceGetPowerUsage",d,&v);
            put("power",rc,v/1000.0,"W");
            rc=call("nvmlDeviceGetFanSpeed",d,&v);
            put("fan.target",rc,v,"%");
            rc=call("nvmlDeviceGetClockInfo",d,0u,&v);
            put("graphics",rc,v,"MHz");
            rc=call("nvmlDeviceGetClockInfo",d,2u,&v);
            put("memory.clock",rc,v,"MHz");
            unsigned long long bits{};
            rc=call("nvmlDeviceGetCurrentClocksEventReasons",d,&bits);
            if(rc==-2) rc=call("nvmlDeviceGetCurrentClocksThrottleReasons",d,&bits);
            put("clock.reasons",rc,static_cast<double>(bits),"mask");
        }
        return lost;
    }
};
}

std::vector<Screen> screens() {
    std::vector<Screen> result;
    ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return result;
    for(UINT i=0;;i++) {
        ComPtr<IDXGIAdapter1> a;
        if(FAILED(factory->EnumAdapters1(i,&a))) break;
        DXGI_ADAPTER_DESC1 info{};
        a->GetDesc1(&info);
        for(UINT j=0;;j++) {
            ComPtr<IDXGIOutput> o;
            if(FAILED(a->EnumOutputs(j,&o))) break;
            DXGI_OUTPUT_DESC desc{};
            if(FAILED(o->GetDesc(&desc)) || !desc.AttachedToDesktop) continue;
            auto rect=desc.DesktopCoordinates;
            MONITORINFO mi{sizeof(MONITORINFO)};
            GetMonitorInfoW(desc.Monitor,&mi);
            DEVMODEW mode{};mode.dmSize=sizeof(mode);
            EnumDisplaySettingsW(desc.DeviceName,ENUM_CURRENT_SETTINGS,&mode);
            result.push_back({rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,
                bool(mi.dwFlags&MONITORINFOF_PRIMARY),utf8(info.Description),double(mode.dmDisplayFrequency)});
        }
    }
    return result;
}

struct Sensors::Impl {
    std::optional<CpuTimes> previous;
    std::map<uint64_t,NetCounters> net;
    DiskPdh disk;
    Nvml nv;
    bool retry=false;
    steady_clock::time_point retryAt{};
    void cpu(Snapshot& out) {
        FILETIME i{},k{},u{};
        auto& m=out["cpu.busy"];m.unit="%";
        if(!GetSystemTimes(&i,&k,&u)) {
            m.status=errorCode(GetLastError());previous.reset();return;
        }
        CpuTimes now{ticks(i),ticks(k),ticks(u)};
        if(!previous) m.status="warmup";
        else {
            auto p=*previous;
            if(now.idle>=p.idle && now.kernel>=p.kernel && now.user>=p.user)
                m.value=deltaPercent(now.idle-p.idle,(now.kernel-p.kernel)+(now.user-p.user));
            if(!m.value) m.status="reset";
        }
        previous=now;
    }
    void network(Snapshot& out) {
        MIB_IF_TABLE2* table{};
        auto rc=GetIfTable2(&table);
        if(rc){out["net.status"]={{},"",errorCode(rc)};net.clear();return;}
        std::unique_ptr<MIB_IF_TABLE2,decltype(&FreeMibTable)> guard(table,FreeMibTable);
        auto now=steady_clock::now();
        std::map<uint64_t,NetCounters> next;
        for(ULONG i=0;i<table->NumEntries;i++) {
            auto& row=table->Table[i];
            if(row.OperStatus!=IfOperStatusUp || row.Type==IF_TYPE_SOFTWARE_LOOPBACK) continue;
            auto id=row.InterfaceLuid.Value;
            auto& n=next[id];n={row.InOctets,row.OutOctets,now};
            auto prefix=std::format("net.{}.",row.InterfaceIndex);
            auto& rx=out[prefix+"rx"];auto& tx=out[prefix+"tx"];
            rx.unit=tx.unit="Mbit/s";
            if(!net.contains(id)){rx.status=tx.status="warmup";continue;}
            auto& p=net.at(id);
            double seconds=duration<double>(now-p.stamp).count();
            if(n.rx<p.rx || n.tx<p.tx || seconds<=0){rx.status=tx.status="reset";continue;}
            rx.value=(n.rx-p.rx)*8e-6/seconds;tx.value=(n.tx-p.tx)*8e-6/seconds;
        }
        if(next.empty()) out["net.status"]={{},"","no-active-link"};
        net.swap(next);
    }
};
Sensors::Sensors():impl(std::make_unique<Impl>()){impl->nv.open(devices);}
Sensors::~Sensors()=default;
Snapshot Sensors::sample() {
    Snapshot out;
    impl->cpu(out);
    MEMORYSTATUSEX mem{sizeof(MEMORYSTATUSEX)};
    if(GlobalMemoryStatusEx(&mem)) {
        out["ram.used"]={(mem.ullTotalPhys-mem.ullAvailPhys)/GiB,"GiB",{}};
        out["ram.total"]={mem.ullTotalPhys/GiB,"GiB",{}};
    } else out["ram.used"]={{},"GiB",errorCode(GetLastError())};
    impl->disk.sample(out);
    impl->network(out);
    if(impl->retry && steady_clock::now()>=impl->retryAt) {
        impl->nv.open(devices);impl->retry=false;
    }
    bool lost=impl->nv.sample(out);
    if(impl->nv.handles.empty()) out["gpu.status"]={{},"",devices.front()};
    if((lost || impl->nv.handles.empty()) && !impl->retry) {
        impl->retry=true;impl->retryAt=steady_clock::now()+seconds(15);
    }
    return out;
}
}
