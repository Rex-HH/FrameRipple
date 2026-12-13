#pragma once
#include <cstdint>
#include <istream>
#include <string>
#include <map>
#include <optional>
#include <vector>

namespace ripple {
struct Stats {
    double fps{}, p99{}, worst{}, low{}; // low 为 0 时样本不足，UI 显示占位
};
struct Track {
    std::vector<double> present, display;
    std::size_t dropped{}, missing{}, reordered{}, rows{}, zeroPresent{};
};
struct Report {
    std::map<std::string,Track> tracks;
    std::size_t invalid{};
};
std::optional<double> deltaPercent(uint64_t idle, uint64_t total);
double percentile(std::vector<double> values, double quantile);
Stats summary(std::vector<double> ms);
Report readV1(std::istream& input);
}
