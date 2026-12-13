#pragma once
#include <string>
namespace ripple {
struct WindowOptions {
    bool live{}, gdi{}, pulse{}, light{};
    int hz=4, seconds=0, screen=-1, gpu=0;
    unsigned pid=0;
    int target=144;
    bool hardware=false, preferences=false;
    std::wstring path,reportDir;
};
int window(const WindowOptions& options);
}
