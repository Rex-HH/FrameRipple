// 仅供 PresentData 的实时路径。代替上游桌面日志、异常包装和离线回放计时依赖。
#ifndef RIPPLE_PM_COMPAT_HPP
#define RIPPLE_PM_COMPAT_HPP
#include <windows.h>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <chrono>
#include <format>
#include <algorithm>
#include <cassert>
#include <optional>
#include <functional>
#include <memory>
namespace pmon::util {
template<class> constexpr bool DependentFalse=false;
template<class T> using Except=T;
inline int64_t GetCurrentTimestamp(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}
inline double GetTimestampPeriodSeconds(){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return 1./f.QuadPart;}
inline double TimestampDeltaToSeconds(int64_t a,int64_t b,double period){return (b-a)*period;}
struct PrecisionWaiter{
    explicit PrecisionWaiter(double){}
    void Wait(double sec){std::this_thread::sleep_for(std::chrono::duration<double>(sec));}
};
namespace log {
enum class Level {Off,Debug};
struct GlobalPolicy {
    static constexpr GlobalPolicy Get(){return {};}
    constexpr Level GetLogLevel()const{return Level::Off;}
};
struct NoLog {
    operator bool()const{return true;}
    template<class T>NoLog pmwatch(const T&)const{return {};}
    template<class T>NoLog hr(const T&)const{return {};}
    template<class T>NoLog note(const T&)const{return {};}
};
}
}
#define PM_DEFINE_EX(name) struct name:std::runtime_error {using std::runtime_error::runtime_error;}
#define pmlog_(...) pmon::util::log::NoLog{}
#define pmlog_info(...) pmlog_()
#define pmlog_warn(...) pmlog_()
#define pmlog_error(...) pmlog_()
#define pmlog_dbg(...) pmlog_()
#endif
