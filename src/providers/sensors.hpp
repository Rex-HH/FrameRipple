#pragma once
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <optional>

namespace ripple {
struct Metric {
    std::optional<double> value;
    std::string unit, status;
};
using Snapshot=std::map<std::string,Metric>;
struct Screen {
    int left,top,width,height;
    bool primary;
    std::string adapter;
    double hz;
    std::string name;
};
std::vector<Screen> screens();
class Sensors {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Sensors();
    ~Sensors();
    Snapshot sample();
    std::vector<std::string> devices;
};
}
