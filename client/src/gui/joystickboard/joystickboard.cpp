#include <cmath>
#include "pathf.hpp"
#include "mathf.hpp"
#include "colorf.hpp"
#include "totype.hpp"
#include "sdldevice.hpp"
#include "progusedb.hpp"
#include "processrun.hpp"
#include "joystickboard.hpp"

extern SDLDevice *g_sdlDevice;
extern ProgUseDB *g_progUseDB;

JoystickBoard::JoystickBoard(
        Widget::VarDir argDir,
        Widget::VarInt argX,
        Widget::VarInt argY,

        ProcessRun *argProc)

    : Widget
      {{
          .dir = std::move(argDir),

          .x = std::move(argX),
          .y = std::move(argY),

          .w = []{ return baseSize(); },
          .h = []{ return baseSize(); },

          .attrs
          {
              .inst
              {
                  .show = SDLDevice::touchInput(), // no other way to move on android and iOS, PC doesn't need it
              },
          },
      }}

    , m_processRun(argProc)
{}

bool JoystickBoard::processFinger(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_FINGER_DOWN:
            {
                if(!show()){
                    return false;
                }

                if(const auto r = baseSize() / 2.0f; mathf::LDistance2<float>(event.tfinger.x, event.tfinger.y, dx() + r, dy() + r) > r * r){
                    return false;
                }

                // a second finger on the joystick is taken but ignored
                if(!m_finger.has_value()){
                    m_finger = event.tfinger.fingerID;
                    setKnob(event.tfinger.x, event.tfinger.y);
                    m_processRun->beginHoldMove();
                }
                return true;
            }
        case SDL_EVENT_FINGER_MOTION:
            {
                if(m_finger == event.tfinger.fingerID){
                    setKnob(event.tfinger.x, event.tfinger.y);
                    return true;
                }
                return false;
            }
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            {
                if(m_finger == event.tfinger.fingerID){
                    m_finger.reset();
                    m_knobX = 0;
                    m_knobY = 0;
                    return true;
                }
                return false;
            }
        default:
            {
                return false;
            }
    }
}

std::optional<std::tuple<int, bool>> JoystickBoard::getMoveDir() const
{
    if(!m_finger.has_value() || !show()){
        return std::nullopt;
    }

    // dead zone : within 20% of the range
    // walk only: within 60% of the range

    const auto range = knobRange();
    const auto length2 = m_knobX * m_knobX + m_knobY * m_knobY;

    if(length2 * 25 < range * range){
        return std::nullopt;
    }

    const auto dirIndex = pathf::getDir8(m_knobX, m_knobY);
    if(dirIndex < 0){
        return std::nullopt;
    }

    return std::make_tuple(DIR_BEGIN + dirIndex, length2 * 25 >= range * range * 9);
}

void JoystickBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const auto drawX = m.x - m.ro->x;
    const auto drawY = m.y - m.ro->y;

    const auto fnDraw = [alpha = m_finger.has_value() ? 255 : 128](uint32_t texID, int x, int y, int size)
    {
        if(auto texPtr = g_progUseDB->retrieve(texID)){
            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            const SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::WHITE + colorf::A_SHF(alpha));
            g_sdlDevice->drawTexture(texPtr, x, y, size, size, 0, 0, texW, texH);
        }
    };

    const auto base = baseSize();
    const auto knob = knobSize();

    fnDraw(m_baseTexID, drawX, drawY, base);
    fnDraw(m_knobTexID, drawX + (base - knob) / 2 + m_knobX, drawY + (base - knob) / 2 + m_knobY, knob);
}

void JoystickBoard::setKnob(float x, float y)
{
    const auto offX = x - (dx() + baseSize() / 2.0f);
    const auto offY = y - (dy() + baseSize() / 2.0f);

    const auto range = to_f(knobRange());
    const auto length = std::hypot(offX, offY);
    const auto ratio = (length > range) ? (range / length) : 1.0f;

    m_knobX = to_d(std::lround(offX * ratio));
    m_knobY = to_d(std::lround(offY * ratio));
}

int JoystickBoard::baseSize()
{
    return to_d(std::lround(g_sdlDevice->dpToLogical(m_baseSize)));
}

int JoystickBoard::knobSize()
{
    return to_d(std::lround(g_sdlDevice->dpToLogical(m_knobSize)));
}

int JoystickBoard::knobRange()
{
    return (baseSize() - knobSize()) / 2;
}
