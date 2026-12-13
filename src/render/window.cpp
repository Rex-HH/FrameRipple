#include "window.hpp"
#include "matches/recorder.hpp"
#include "scene.hpp"
#include "frames/source.hpp"
#include "domain/frames.hpp"
#include <format>
#include <chrono>
#include <iostream>
#include <atomic>
#include <thread>
#include <condition_variable>
#include <shlobj.h>
#include <filesystem>
#include <fstream>

namespace ripple {
namespace {
using namespace std::chrono;
using Clock=steady_clock;
struct State {
    bool redraw=true,light=false,stop=false,toggleScreen=false;
    bool display=true,review=false,toggleSource=false,save=false;
    bool studio=false,reload=false,manual=false;
    int seek=0;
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
        case reloadMessage: state->reload=true;return 0;
        case WM_RBUTTONUP: state->studio=true;return 0;
        case WM_KEYDOWN:
            if(key=='M' && !(param&(1<<30)))state->manual=true;
            if(key=='S' && !(param&(1<<30)))state->studio=true;
            if(key==VK_ESCAPE) state->stop=true;
            if(key=='L' && !(param&(1<<30))){state->light=!state->light;state->redraw=true;}
            if(key=='F' && !(param&(1<<30))) state->toggleScreen=true;
            if(key=='G' && !(param&(1<<30))) state->toggleSource=true;
            if(key=='R' && !(param&(1<<30))) state->review=true;
            if(key=='E' && !(param&(1<<30))) state->save=true;
            if(key==VK_TAB && !(param&(1<<30)))state->display=!state->display;
            if(key==VK_LEFT || key==VK_RIGHT)state->seek+=key==VK_LEFT?-1:1;
            state->redraw=true;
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
void save(const std::deque<Record>& rows,int gpu) {
    PWSTR str=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&str)))
        throw std::runtime_error("无法获取本地目录");
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> guard(str,CoTaskMemFree);
    auto folder=std::filesystem::path(str)/L"FrameRipple"/L"Exports";
    std::filesystem::create_directories(folder);
    SYSTEMTIME time{};
    GetLocalTime(&time);
    auto file=folder/std::format(L"session-{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}-{}.csv",
        time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds,
        GetCurrentProcessId());
    std::ofstream out(file);
    writeHistory(out,rows,gpu);
}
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
int window(const WindowOptions& options){
    auto o=options;
    Settings cfg=defaults();
    State state{true,o.light};
    if(o.preferences){
        if(auto prior=FindWindowW(L"FrameRippleMonitor4",nullptr)){
            if(IsIconic(prior))ShowWindow(prior,SW_RESTORE);
            SetForegroundWindow(prior);
            return 0;
        }
    }
    auto displays=screens();
    bool invalid=false,missing=false;
    std::filesystem::path path(o.path);
    if(o.preferences || !o.path.empty()){
        if(o.preferences){
            try {
                path=configPath();
                if(std::filesystem::exists(path))cfg=loadSettings(path);
            } catch(const std::exception&){invalid=true;}
        } else cfg=loadSettings(o.path);
        o.target=cfg.target;o.hz=cfg.hz;o.hardware=!cfg.capture;
        state.light=cfg.light;state.display=cfg.display;
        o.screen=-1;
        if(!cfg.screen.empty()){
            for(size_t i=0;i<displays.size();++i){
                auto& s=displays[i];
                if(!s.primary && s.name==cfg.screen && s.width*5==s.height*8)o.screen=int(i);
            }
            missing=o.screen<0;
        }
    }
    auto h=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance=h;wc.lpfnWndProc=procedure;wc.lpszClassName=o.preferences?L"FrameRippleMonitor4":L"FrameRippleExperiment";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc)) throw std::runtime_error("窗口注册失败");
    if(o.screen>=int(displays.size())) throw std::invalid_argument("屏幕不存在，请运行 probe");
    bool fullscreen=o.screen>=0;
    int w=o.pulse?640:o.live?1152:1920;
    int height=w*5/8,x=CW_USEDEFAULT,y=CW_USEDEFAULT;
    constexpr DWORD previewStyle=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    constexpr auto title=L"微澜   S 设置   M 对局   G 采集   Tab 显示/提交   R 回看   ← → 移动   E 导出   F 副屏   L 配色   Esc 退出";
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
    scene.layout(cfg);
    // 帧源借用记录器，析构时必须先停事件线程，再排空写入队列。
    std::unique_ptr<Recorder> recorder;
    std::unique_ptr<Source> source;
    unsigned savedReports=0;
    bool warned=false,wasRecording=false;
    auto startSource=[&](const Settings& prefs,int target){
        if(prefs.archive || !o.reportDir.empty()){
            auto folder=o.reportDir.empty()?configPath().parent_path()/L"Matches":std::filesystem::path(o.reportDir);
            auto epoch=duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count()-int64_t(nowMs());
            recorder=std::make_unique<Recorder>(folder,target,o.gpu,epoch);
            savedReports=0;warned=false;wasRecording=false;
            if(!o.reportDir.empty())recorder->manual();
        }
        source=std::make_unique<Source>(o.pid,target,recorder.get());
    };
    if(o.live && !o.hardware)startSource(cfg,o.target);
    History history;
    std::wstring message;
    auto clearMessage=Clock::time_point::min();
    auto notify=[&](std::wstring text){
        message=std::move(text);clearMessage=Clock::now()+seconds(4);state.redraw=true;
    };
    if(invalid)notify(L"设置文件无效，已使用默认布局   /   S 重新设置");
    if(missing)notify(L"指定副屏不可用，已回到窗口预览");
    std::shared_ptr<const Capture> captured;
    RECT saved{};
    if(!fullscreen) GetWindowRect(win.hwnd,&saved);
    // 传感器独立线程仅发布最近一次快照，绘制线程不等待驱动。
    std::atomic<std::shared_ptr<const Sample>> latest;
    std::shared_ptr<const Sample> seen;
    std::jthread sampling;
    if(o.live) sampling=std::jthread([&](std::stop_token stop) {
        try {
            Sensors sensors;
            std::mutex mutex;
            std::condition_variable_any cv;
            std::unique_lock lock(mutex);
            while(!stop.stop_requested()){
                auto next=Clock::now()+seconds(1);
                auto values=sensors.sample();
                latest.store(std::make_shared<const Sample>(nowMs(),std::move(values)));
                cv.wait_until(lock,stop,next,[]{return false;});
            }
        } catch(const std::exception& e){
            std::cerr<<"采集终止 "<<e.what()<<'\n';
            latest.store(std::make_shared<const Sample>());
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
        bool byName=false;
        if(state.studio && o.live){
            state.studio=false;
            if(!openStudio())notify(L"请将设置程序放在微澜同一目录");
            else if(!o.preferences)notify(L"命令行实例保留实验参数，设置将用于双击启动的窗口");
        }
        if(state.reload && !path.empty()){
            state.reload=false;
            try {
                auto fresh=loadSettings(path);
                // 纯外观调整不打断帧采集。变更目标时清空旧阈值下的事件。
                if(cfg.archive!=fresh.archive || o.target!=fresh.target || bool(source && source->active())!=fresh.capture){
                    source.reset();recorder.reset();captured.reset();
                    if(o.target!=fresh.target)history=History{};
                    if(fresh.capture)startSource(fresh,fresh.target);
                }
                history.resume();
                o.target=fresh.target;o.hz=fresh.hz;
                period=microseconds(1000000/o.hz);next=Clock::now();
                state.light=fresh.light;state.display=fresh.display;
                byName=fresh.screen.empty()?fullscreen:!fullscreen || fresh.screen!=cfg.screen;
                state.toggleScreen=byName;
                cfg=std::move(fresh);scene.layout(cfg);
                notify(L"设置已应用");
            } catch(const std::exception&){notify(L"无法应用设置，请检查配置文件");}
        }
        if(state.toggleSource && o.live){
            state.toggleSource=false;
            if(!source)startSource(cfg,o.target);
            else source->toggle();
            history.resume();
        }
        if(state.manual && o.live){
            state.manual=false;
            if(!recorder || !source->active())notify(L"请先在设置中开启游戏采集和自动保存对局报告");
            else if(recorder->error())notify(L"报告写入已暂停，请检查磁盘和对局目录");
            else{
                notify(recorder->active()?L"正在结束本局并生成报告":L"已手动开始，回到游戏后记录，再按 M 结束");
                recorder->manual();
            }
        }
        if(recorder){
            if(!warned && recorder->error()){
                warned=true;notify(L"报告保存已暂停，请检查目录容量、权限和磁盘空间");
            }
            if(recorder->saved()!=savedReports){
                savedReports=recorder->saved();
                notify(L"对局报告已生成   /   S 设置 → 打开对局报告文件夹");
            }
            if(wasRecording!=recorder->active()){wasRecording=recorder->active();state.redraw=true;}
        }
        if(state.review){
            if(!history.available())notify(L"暂无记录，游戏在前台产生有效帧后可回看");
            history.toggle(state.display);state.review=false;
        }
        if(state.save && o.live){
            state.save=false;
            if(!history.available())notify(L"暂无游戏帧记录");
            else try {
                save(history.entries(),o.gpu);
                notify(L"已导出到 %LOCALAPPDATA%\\FrameRipple\\Exports");
            } catch(const std::exception&) {notify(L"导出失败，请检查本地目录权限与可用空间");}
        }
        if(!message.empty() && now>=clearMessage){message.clear();state.redraw=true;}
        if(state.seek){history.seek(state.seek);state.seek=0;}
        if(state.toggleScreen && o.live) {
            state.toggleScreen=false;
            if(byName ? !cfg.screen.empty() : !fullscreen){
                // 只有一个明确匹配的副屏时才切换，避免覆盖其他工作区。
                auto candidates=screens();
                std::erase_if(candidates,[&](auto& s){
                    if(byName)return s.primary || s.name!=cfg.screen || s.width*5!=s.height*8;
                    return s.primary || s.width!=1920 || s.height!=1200;
                });
                if(candidates.size()!=1){
                    notify(byName?L"指定副屏不可用，请重新选择":L"未找到唯一的 1920×1200 扩展副屏");
                    continue;
                }
                if(!fullscreen)GetWindowRect(win.hwnd,&saved);
                auto& target=candidates.front();
                x=target.left;y=target.top;w=target.width;height=target.height;
                style=WS_POPUP;
            } else {
                w=1152;height=720;style=previewStyle;
                x=saved.right?saved.left:40;y=saved.right?saved.top:40;
            }
            fullscreen=style==WS_POPUP;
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
                    scene.update(current->values);seen=current;history.add(current);
                    if(recorder && current->at>0)recorder->sample(current->at,current->values);
                    if(!history.reviewing())state.redraw=true;
                }
                if(source){
                    auto capture=source->snapshot();
                    if(capture && capture!=captured){
                        captured=capture;
                        history.add(captured);
                        if(!history.reviewing())state.redraw=true;
                    }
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
            auto past=history.current();
            auto view=past?past->data:captured;
            if(view && view->phase==Phase::Collecting && view->frame.present.count){
                scene.drawGame(*c,state.light,*view,state.display,o.target,past,history.offset());
            } else {
                std::wstring hint;
                if(o.live){
                    if(!source || !source->active())hint=L"游戏采集关闭   ·   G 开启";
                    else if(!view || view->phase==Phase::Idle)hint=L"等待《三角洲行动》进入前台";
                    else if(view->phase==Phase::Failed)hint=std::format(L"采集受限   /   错误 {}",view->error);
                    else if(view->phase==Phase::Exited)hint=L"目标已退出";
                    else hint=L"正在等待游戏帧";
                    if(history.available())hint+=L"    ·    R 回看";
                }
                scene.draw(*c,state.light,o.live,o.pulse,hint);
            }
            if(recorder && recorder->active())c->box(24,43,8,50,state.light?0x007665:0x60E3CE);
            if(!message.empty()){
                c->box(48,20,1824,90,state.light?0xFAFDFE:0x10232C);
                c->text(88,37,38,message,state.light?0x007665:0x60E3CE,true);
            }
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
