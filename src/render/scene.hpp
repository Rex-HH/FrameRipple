#pragma once
#include "canvas.hpp"
#include "config/settings.hpp"
#include "providers/sensors.hpp"
#include "frames/history.hpp"
#include <deque>

namespace ripple {
class Scene {
    Snapshot values;
    std::map<std::string,std::deque<std::optional<double>>> history;
    Settings config;
    std::string resolve(const std::string& key)const;
    void card(Canvas&,const Tile&,Palette,const Record* past=nullptr)const;
    std::string gpu;
    std::optional<double> read(const std::string& key) const;
public:
    explicit Scene(int index);
    void layout(const Settings& settings);
    void update(Snapshot next);
    void replay(int tick);
    void draw(Canvas& canvas,bool light,bool live,bool pulse,const std::wstring& hint={}) const;
    void drawGame(Canvas& c,bool light,const Capture& data,bool display,int target,
                  const Record* past,double offset)const;
};
}
