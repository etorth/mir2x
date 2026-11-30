#include <algorithm>
#include "process.hpp"
#include "sdldevice.hpp"

extern SDLDevice *g_sdlDevice;

std::tuple<int, int> Process::centerOffset(int w, int h)
{
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();
    return
    {
        std::max<int>(0, (winW - w) / 2),
        std::max<int>(0, (winH - h) / 2),
    };
}
