#include "window.hpp"
#include "scene.hpp"
#include "domain/frames.hpp"
#include <format>
#include <chrono>
#include <iostream>
#include <atomic>
#include <thread>
#include <condition_variable>

namespace ripple {
namespace {
using namespace std::chrono;
using Clock=steady_clock;
struct State {
    bool redraw=true,light=false,stop=false,toggleScreen=false;
};
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM key,LPARAM param) {
    auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        state=static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(param)->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(state) switch(msg) {
        case WM_DISPLAYCHANGE: // 先关闭，避免断屏后全屏窗口覆盖主屏。
        case WM_CLOSE: state->stop=true;return 0;
        case WM_KEYDOWN:
            if(key==VK_ESCAPE) state->stop=true;
            if(key=='L' && !(param&(1<<30))){state->light=!state->light;state->redraw=true;}
            if(key=='F' && !(param&(1<<30))) state->toggleScreen=true;
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd,&ps);EndPaint(hwnd,&ps);
            state->redraw=true;
            return 0;
        }
    }
    return DefWindowProcW(hwnd,msg,key,param);
}
double cpuSeconds() {
    FILETIME a{},b{},k{},u{};
    GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);
    auto ticks=[](FILETIME x){return (uint64_t(x.dwHighDateTime)<<32)+x.dwLowDateTime;};
    return double(ticks(k)+ticks(u))/1e7;
}
struct WindowOwner {
    HWND hwnd;
    ~WindowOwner(){if(hwnd) DestroyWindow(hwnd);}
};
// 精细等待仅给 60 Hz 节拍校验使用，不修改系统计时周期。
struct PulseTimer {
    HANDLE timer{};
    explicit PulseTimer(bool pulse) {
        if(pulse) timer=CreateWaitableTimerExW(nullptr,nullptr,
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_MODIFY_STATE|SYNCHRONIZE);
    }
    ~PulseTimer(){if(timer) CloseHandle(timer);}
    void wait(Clock::time_point until){
        auto gap=until-Clock::now();
        if(gap<=Clock::duration::zero()) return;
        LARGE_INTEGER due{};
        due.QuadPart=-std::max<long long>(1,duration_cast<nanoseconds>(gap).count()/100);
        if(timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)) {
            MsgWaitForMultipleObjectsEx(1,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        } else {
            MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(ceil<milliseconds>(gap).count()),
                QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
    }
};
}
int window(const WindowOptions& o){
    State state{true,o.light};
    auto h=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance=h;wc.lpfnWndProc=procedure;wc.lpszClassName=L"FrameRippleMonitor";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc)) throw std::runtime_error("窗口注册失败");
    auto displays=screens();
    if(o.screen>=int(displays.size())) throw std::invalid_argument("屏幕不存在，请运行 probe");
    bool fullscreen=o.screen>=0;
    int w=o.pulse?640:o.live?1152:1920;
    int height=w*5/8,x=CW_USEDEFAULT,y=CW_USEDEFAULT;
    constexpr DWORD previewStyle=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    constexpr auto title=L"微澜   /   硬件监控      F 副屏切换     L 配色     Esc 退出";
    DWORD style=previewStyle;
    if(fullscreen) {
        auto& s=displays[o.screen];
        if(s.width*5!=s.height*8) throw std::invalid_argument("全屏实验仅适用于 16:10 屏幕");
        w=s.width;height=s.height;x=s.left;y=s.top;style=WS_POPUP;
    }
    RECT rect{0,0,w,height};
    AdjustWindowRect(&rect,style,false);
    WindowOwner win{CreateWindowExW(o.live?0:WS_EX_NOACTIVATE,wc.lpszClassName,
        o.live?title:L"微澜  ·  基准实验（模拟数据）",
        style,x,y,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,h,&state)};
    if(!win.hwnd) throw std::runtime_error("窗口创建失败");
    bool useGdi=o.gdi;
    auto makeCanvas=[&]{
        try {return createCanvas(win.hwnd,w,height,useGdi);}
        catch(const std::runtime_error&){
            if(!o.live || useGdi) throw;
            useGdi=true;
            return createCanvas(win.hwnd,w,height,true);
        }
    };
    auto c=makeCanvas();
    if(o.live && !o.seconds) ShowWindow(win.hwnd,SW_SHOWNORMAL);
    else SetWindowPos(win.hwnd,HWND_BOTTOM,0,0,0,0,SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    Scene scene(o.gpu);
    RECT saved{};
    if(!fullscreen) GetWindowRect(win.hwnd,&saved);
    // 传感器独立线程仅发布最近一次快照，绘制线程不等待驱动。
    std::atomic<std::shared_ptr<const Snapshot>> latest;
    std::shared_ptr<const Snapshot> seen;
    std::jthread sampling;
    if(o.live) sampling=std::jthread([&](std::stop_token stop) {
        try {
            Sensors sensors;
            std::mutex mutex;
            std::condition_variable_any cv;
            std::unique_lock lock(mutex);
            while(!stop.stop_requested()){
                auto next=Clock::now()+seconds(1);
                latest.store(std::make_shared<const Snapshot>(sensors.sample()));
                cv.wait_until(lock,stop,next,[]{return false;});
            }
        } catch(const std::exception& e){
            std::cerr<<"采集终止 "<<e.what()<<'\n';
            latest.store(std::make_shared<const Snapshot>());
        }
    });
    // 首次绘制计入总提交，耗时分位与进程 CPU 另排除首帧资源创建。
    std::vector<double> costs;
    auto start=Clock::now(),next=start,finish=o.seconds?start+seconds(o.seconds):Clock::time_point::max();
    auto cpu=cpuSeconds();
    int submits=0,tick=0,pauses=0;
    PulseTimer timer(o.pulse);
    auto period=microseconds(o.pulse?16667:1000000/std::max(o.hz,1));
    while(!state.stop) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        auto now=Clock::now();
        if(state.stop || now>=finish) break;
        if(state.toggleScreen && o.live) {
            state.toggleScreen=false;
            if(!fullscreen){
                // 只有一个明确匹配的副屏时才切换，避免覆盖其他工作区。
                auto candidates=screens();
                std::erase_if(candidates,[](auto& s){
                    return s.primary || s.width!=1920 || s.height!=1200;
                });
                if(candidates.size()!=1){
                    SetWindowTextW(win.hwnd,L"微澜   /   未找到唯一的 1920×1200 扩展副屏，使用 probe 核对屏幕");
                    continue;
                }
                GetWindowRect(win.hwnd,&saved);
                auto& target=candidates.front();
                x=target.left;y=target.top;w=target.width;height=target.height;
                style=WS_POPUP;
            } else {
                w=1152;height=720;style=previewStyle;
                x=saved.right?saved.left:40;y=saved.right?saved.top:40;
            }
            fullscreen=!fullscreen;
            c.reset();
            rect={0,0,w,height};
            AdjustWindowRect(&rect,style,false);
            SetWindowLongPtrW(win.hwnd,GWL_STYLE,style|WS_VISIBLE);
            SetWindowPos(win.hwnd,HWND_TOP,x,y,rect.right-rect.left,rect.bottom-rect.top,
                         SWP_FRAMECHANGED|SWP_NOACTIVATE);
            RECT client{};
            GetClientRect(win.hwnd,&client);w=client.right;height=client.bottom;
            SetWindowTextW(win.hwnd,title);
            c=makeCanvas();state.redraw=true;
        }
        if(now>=next){
            if(o.live){
                auto current=latest.load();
                if(current && current!=seen) {
                    scene.update(*current);seen=current;state.redraw=true;
                }
            } else {
                scene.replay(tick++);state.redraw=true;
            }
            if(!o.hz && !o.pulse) next=finish;
            else {
                next+=period;
                if(o.pulse && tick%120==0) {next+=milliseconds(48);++pauses;}
                if(next<now) next=now+period;
            }
        }
        if(state.redraw && !IsIconic(win.hwnd)){
            auto before=Clock::now();
            scene.draw(*c,state.light,o.live,o.pulse);
            c->present();
            auto after=Clock::now();
            if(!submits) {
                start=after;cpu=cpuSeconds();
                if(o.seconds) finish=start+seconds(o.seconds);
                next=(!o.hz && !o.pulse)?finish:start+period;
            } else if(!o.live) costs.push_back(duration<double,std::milli>(after-before).count());
            submits++;state.redraw=false;
        }
        timer.wait(std::min(next,finish));
    }
    auto elapsed=duration<double>(Clock::now()-start).count();
    auto load=(cpuSeconds()-cpu)*100/std::max(0.001,elapsed)/GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    std::cout<<std::format("{} {} {}x{} hz={} seconds={:.2f} submits={} pauses={} cpu_pct={:.4f}",
        o.live?"live":o.pulse?"pulse":"bench",useGdi?"GDI":"D2D",w,height,
        o.pulse?60:o.hz,elapsed,submits,pauses,load);
    if(!costs.empty()) std::cout<<std::format(" draw_p50_ms={:.3f} draw_p95_ms={:.3f}",
        percentile(costs,.5),percentile(costs,.95));
    std::cout<<'\n';
    return 0;
}
}
