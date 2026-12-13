#pragma once
#include "domain/match.hpp"
#include <filesystem>

namespace ripple {
// 预计写入量采用偏保守的估算。超额暂停，永不自动删除以前的报告。
constexpr bool canStore(uintmax_t existing,uintmax_t freeBytes,size_t frames,size_t slow){
    constexpr uintmax_t mib=1024*1024;
    const uintmax_t reserve=4*mib+frames*160+slow*300;
    return existing<=512*mib && reserve<=512*mib-existing && freeBytes>=reserve+128*mib;
}
// epoch 为单调时钟 0 对应的 UTC 毫秒。只用它生成人类可读的时间。
std::filesystem::path saveMatch(const std::filesystem::path& root,Match& data,int target,int64_t epoch);
}
