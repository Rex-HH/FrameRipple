#pragma once
#include <string>
namespace ripple {
struct WindowOptions {
    bool live{}, gdi{}, pulse{}, light{};
    int hz=4, seconds=0, screen=-1, gpu=0;
};
int window(const WindowOptions& options);
}
