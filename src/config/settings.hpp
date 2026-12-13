#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace ripple {
struct Descriptor {
    std::string key;
    std::wstring label,unit;
    int digits=0,limit=0;
};
struct Tile {
    Descriptor metric;
    std::string kind;
    int x,y,w,h;
};
struct Palette {
    unsigned bg,tile,ink,muted,accent,grid,warn;
};
struct Settings {
    std::vector<Tile> tiles;
    std::array<Descriptor,4> game;
    std::string palette="ocean",screen;
    unsigned background=0;
    bool custom=false,light=false,display=true,capture=true,archive=false;
    int hz=4,target=144;
    Palette colors(bool lightMode)const;
};
std::string encodeDefault();
Settings defaults();
Settings parseSettings(const std::string& text);
Settings loadSettings(const std::filesystem::path& path);
std::filesystem::path configPath();
bool openStudio();
inline constexpr unsigned reloadMessage=0x8000+303;
}
