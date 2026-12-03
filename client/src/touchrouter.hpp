#pragma once
#include <optional>
#include <functional>
#include <unordered_set>
#include <SDL3/SDL.h>

// android and iOS have no mouse, SDL_HINT_TOUCH_MOUSE_EVENTS is off and all fingers come here
//
//     1. a finger the process takes on SDL_EVENT_FINGER_DOWN, i.e. the virtual joystick, stays with the process
//     2. the first other finger is the mouse, converted to left button mouse events
//     3. more fingers are dropped
//
// takes events in render coordinates, i.e. after SDLDevice::scaleEvent()

class TouchRouter final
{
    private:
        const std::function<bool(const SDL_Event &)> m_processFinger; // offers a finger event to the process, true if taken
        const std::function<void(const SDL_Event &)> m_processMouse;  // sends a converted mouse event

    private:
        std::unordered_set<SDL_FingerID> m_processFingerList;

    private:
        std::optional<SDL_FingerID> m_mouseFinger;

    private:
        float m_mouseX = -1.0f;
        float m_mouseY = -1.0f;

    private:
        // event.button.clicks for double tap
        Uint64 m_lastDownTime = 0;
        float  m_lastDownX = 0.0f;
        float  m_lastDownY = 0.0f;
        Uint8  m_clicks = 0;

    public:
        TouchRouter(std::function<bool(const SDL_Event &)>, std::function<void(const SDL_Event &)>);

    public:
        // returns true if the event is a finger event, it has been consumed
        bool processEvent(const SDL_Event &);

    public:
        // window lost focus, releases all fingers
        void cancelAll(Uint64);

    private:
        void sendMouseMotion(Uint64, SDL_WindowID, float, float, SDL_MouseButtonFlags);
        void sendMouseButton(Uint64, SDL_WindowID, float, float, bool);
};
