#pragma once
#include <tuple>
#include <optional>
#include <SDL3/SDL.h>
#include "sdldevice.hpp"

enum ProcessID: int
{
    PROCESSID_NONE  = 0,
    PROCESSID_BEGIN = 1,
    PROCESSID_LOGO  = 1,
    PROCESSID_SYRC,
    PROCESSID_LOGIN,
    PROCESSID_CREATEACCOUNT,
    PROCESSID_SELECTCHAR,
    PROCESSID_CREATECHAR,
    PROCESSID_CHANGEPASSWORD,
    PROCESSID_RUN,
    PROCESSID_CONNECTIONCENTER,
    PROCESSID_EXIT,
    PROCESSID_END,
};

class Process
{
    public:
        explicit Process(std::optional<std::tuple<int, int>> = std::make_tuple(SDLDevice::WINDOW_INIT_W, SDLDevice::WINDOW_INIT_H));

    public:
        virtual ~Process() = default;

    public:
        virtual int id() const = 0;

    public:
        virtual void draw() const = 0;
        virtual void update(double) = 0;
        virtual void processEvent(const SDL_Event &) = 0;

    public:
        // android and iOS:
        // TouchRouter offers each finger to the process first
        //
        // return true on SDL_EVENT_FINGER_DOWN to take the finger, then its later events come here too
        // fingers not taken are converted to mouse events for processEvent()

        virtual bool processFinger(const SDL_Event &)
        {
            return false;
        }

        // android and iOS:
        // the converted left button up that follows is from a cancelled touch, not a release by the player
        //
        // like a system gesture took the finger, or the window lost focus when call screen appears, or the notification shade is pulled down
        // in these cases TouchRouter still sends a MOUSE_BUTTONUP event which may drop items grabbed on map unintentionally

        virtual void cancelMouse()
        {
        }

    protected:
        static std::tuple<int, int> centerOffset(int = 800, int = 600);
};
