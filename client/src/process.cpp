#include <algorithm>
#include "process.hpp"
#include "sdldevice.hpp"

extern SDLDevice *g_sdlDevice;
Process::Process(std::optional<std::tuple<int, int>> initWindowSize)
{
    // android and iOS: without scale the boards are drawn in screen pixels, too small to read and touch
    // ProcessRun sets its own by RTCFG_WINDOWRESOLUTION and RTCFG_WINDOWSCALE

    if(initWindowSize.has_value()){
        if(g_sdlDevice->getWindowFullscreen()){
            const auto [ initW,  initH] = initWindowSize.value();
            const auto [pixelW, pixelH] = g_sdlDevice->getWindowSize();
            g_sdlDevice->scaleFullscreen(std::min<float>(to_f(pixelW) / std::max<int>(initW, SDLDevice::WINDOW_MIN_LOGICAL_W), to_f(pixelH) / std::max<int>(initH, SDLDevice::WINDOW_MIN_LOGICAL_H)));
        }
        else if(g_sdlDevice->getWindowMaximized()){
            const auto [ initW,  initH] = initWindowSize.value();
            const auto [pixelW, pixelH] = g_sdlDevice->getWindowSize();
            g_sdlDevice->scaleMaximized(std::min<float>(to_f(pixelW) / std::max<int>(initW, SDLDevice::WINDOW_MIN_LOGICAL_W), to_f(pixelH) / std::max<int>(initH, SDLDevice::WINDOW_MIN_LOGICAL_H)));
        }
        else{
            g_sdlDevice->scaleWindow(initWindowSize.value(), std::nullopt);
        }
    }
    else{
        if(g_sdlDevice->getWindowFullscreen()){
            g_sdlDevice->scaleFullscreen(std::nullopt);
        }
        else if(g_sdlDevice->getWindowMaximized()){
            g_sdlDevice->scaleMaximized(std::nullopt);
        }
        else{
            g_sdlDevice->scaleWindow({SDLDevice::WINDOW_INIT_W, SDLDevice::WINDOW_INIT_H}, std::nullopt);
        }
    }
}

std::tuple<int, int> Process::centerOffset(int w, int h)
{
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();
    return
    {
        std::max<int>(0, (winW - w) / 2),
        std::max<int>(0, (winH - h) / 2),
    };
}
