#pragma once
#include "canvas.hpp"
#include "providers/sensors.hpp"
#include <deque>

namespace ripple {
class Scene {
    Snapshot values;
    std::deque<std::optional<double>> history;
    std::string gpu;
    std::optional<double> read(const std::string& key) const;
public:
    explicit Scene(int index);
    void update(Snapshot next);
    void replay(int tick);
    void draw(Canvas& canvas,bool light,bool live,bool pulse) const;
};
}
