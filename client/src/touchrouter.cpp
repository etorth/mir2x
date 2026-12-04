#include <utility>
#include "mathf.hpp"
#include "sdldevice.hpp"
#include "touchrouter.hpp"

extern SDLDevice *g_sdlDevice;

TouchRouter::TouchRouter(std::function<bool(const SDL_Event &)> fnProcessFinger, std::function<void(const SDL_Event &)> fnProcessMouse, std::function<void()> fnCancelMouse)
    : m_processFinger(std::move(fnProcessFinger))
    , m_processMouse (std::move(fnProcessMouse ))
    , m_cancelMouse  (std::move(fnCancelMouse  ))
{}

bool TouchRouter::processEvent(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            {
                break;
            }
        default:
            {
                return false;
            }
    }

    // a real mouse on the phone sends mouse events, and touch events with SDL_MOUSE_TOUCHID
    if(event.tfinger.touchID == SDL_MOUSE_TOUCHID){
        return true;
    }

    const auto fingerID = event.tfinger.fingerID;
    const auto fingerDone = (event.type == SDL_EVENT_FINGER_UP) || (event.type == SDL_EVENT_FINGER_CANCELED);

    if(m_processFingerList.contains(fingerID)){
        m_processFinger(event);
        if(fingerDone){
            m_processFingerList.erase(fingerID);
        }
        return true;
    }

    if(event.type == SDL_EVENT_FINGER_DOWN){
        if(m_processFinger(event)){
            m_processFingerList.insert(fingerID);
        }
        else if(!m_mouseFinger.has_value()){
            // move the pointer to the touch point before pressing
            m_mouseFinger = fingerID;
            sendMouseMotion(event.tfinger.timestamp, event.tfinger.windowID, event.tfinger.x, event.tfinger.y, 0);
            sendMouseButton(event.tfinger.timestamp, event.tfinger.windowID, event.tfinger.x, event.tfinger.y, true);
        }
        return true;
    }

    if(m_mouseFinger == fingerID){
        if(fingerDone){
            m_mouseFinger.reset();
            if(event.type == SDL_EVENT_FINGER_CANCELED){
                m_cancelMouse(); // still sends the button up, widgets need it to leave their pressed state
            }
            sendMouseButton(event.tfinger.timestamp, event.tfinger.windowID, event.tfinger.x, event.tfinger.y, false);
        }
        else{
            sendMouseMotion(event.tfinger.timestamp, event.tfinger.windowID, event.tfinger.x, event.tfinger.y, SDL_BUTTON_LMASK);
        }
    }
    return true;
}

void TouchRouter::cancelAll(Uint64 timestamp)
{
    for(const auto fingerID: std::exchange(m_processFingerList, {})){
        SDL_Event event {};
        event.tfinger.type = SDL_EVENT_FINGER_CANCELED;
        event.tfinger.timestamp = timestamp;
        event.tfinger.fingerID = fingerID;
        m_processFinger(event);
    }

    if(m_mouseFinger.has_value()){
        m_mouseFinger.reset();
        m_cancelMouse();
        sendMouseButton(timestamp, 0, m_mouseX, m_mouseY, false);
    }
}

void TouchRouter::sendMouseMotion(Uint64 timestamp, SDL_WindowID windowID, float x, float y, SDL_MouseButtonFlags state)
{
    SDL_Event event {};
    event.motion.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.timestamp = timestamp;
    event.motion.windowID = windowID;
    event.motion.which = SDL_TOUCH_MOUSEID;
    event.motion.state = state;
    event.motion.x = x;
    event.motion.y = y;
    event.motion.xrel = x - m_mouseX;
    event.motion.yrel = y - m_mouseY;

    m_mouseX = x;
    m_mouseY = y;

    g_sdlDevice->setTouchMouseState(x, y, state);
    m_processMouse(event);
}

void TouchRouter::sendMouseButton(Uint64 timestamp, SDL_WindowID windowID, float x, float y, bool down)
{
    if(down){
        // same as SDL's default SDL_HINT_MOUSE_DOUBLE_CLICK_TIME and SDL_HINT_MOUSE_DOUBLE_CLICK_RADIUS
        constexpr Uint64 doubleTapTime = 500 * 1000000ULL; // timestamp is in ns
        constexpr float doubleTapRadius = 32.0f;

        if(m_clicks > 0 && m_clicks < 255 && timestamp - m_lastDownTime <= doubleTapTime && mathf::LDistance2<float>(x, y, m_lastDownX, m_lastDownY) <= doubleTapRadius * doubleTapRadius){
            m_clicks++;
        }
        else{
            m_clicks = 1;
        }

        m_lastDownTime = timestamp;
        m_lastDownX = x;
        m_lastDownY = y;
    }

    SDL_Event event {};
    event.button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.timestamp = timestamp;
    event.button.windowID = windowID;
    event.button.which = SDL_TOUCH_MOUSEID;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = down;
    event.button.clicks = m_clicks;
    event.button.x = x;
    event.button.y = y;

    m_mouseX = x;
    m_mouseY = y;

    g_sdlDevice->setTouchMouseState(x, y, down ? SDL_BUTTON_LMASK : 0);
    m_processMouse(event);
}
