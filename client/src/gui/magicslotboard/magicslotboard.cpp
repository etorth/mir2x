#include <cmath>
#include "colorf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "fflerror.hpp"
#include "sdldevice.hpp"
#include "progusedb.hpp"
#include "processrun.hpp"
#include "magicslotboard.hpp"
#include "gui/skillboard/skillboard.hpp"
#include "gui/runtimeconfigboard/runtimeconfigboard.hpp"

extern SDLDevice *g_sdlDevice;
extern ProgUseDB *g_progUseDB;

MagicSlotBoard::MagicSlotBoard(
        Widget::VarDir argDir,
        Widget::VarInt argX,
        Widget::VarInt argY,

        ProcessRun *argProc)

    : Widget
      {{
          .dir = std::move(argDir),

          .x = std::move(argX),
          .y = std::move(argY),

          .w = []{ return to_d(std::lround(g_sdlDevice->dpToLogical(m_boardW))); },
          .h = []{ return to_d(std::lround(g_sdlDevice->dpToLogical(m_boardH))); },

          .attrs
          {
              .inst
              {
                  .show = SDLDevice::touchInput(), // PC casts magic by keys
              },
          },
      }}

    , m_processRun(argProc)

    , m_cycleTargetButton
      {{
          .size = []{ return slotROI(m_cycleTargetLoc).w; },
          .iconTexID = m_cycleTargetTexID,

          .onTrigger = [this](int)
          {
              m_processRun->cycleMagicTarget();
          },

          .onClickDone = false, // uses on press
      }}

    , m_repeatSpellButton
      {{
          .size = []{ return slotROI(m_repeatSpellLoc).w; },
          .iconTexID = m_repeatSpellTexID,

          .onTrigger = [this](int)
          {
              m_processRun->flipRepeatSpell();
          },

          .onClickDone = false, // uses on press
          .showDown = [this]
          {
              return m_processRun->repeatSpell();
          },
      }}
{}

void MagicSlotBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const auto drawX = m.x - m.ro->x;
    const auto drawY = m.y - m.ro->y;

    for(size_t slot = 0; slot < m_slotLocList.size(); ++slot){
        const auto r = slotROI(m_slotLocList[slot]);
        if(const auto &button = m_buttonList[slot]){
            drawAsChild(button.get(), DIR_UPLEFT, r.x, r.y, m);

            // the pie covers only the inner disc while cooling down, nothing once ready
            // same ring width on both sides keeps the disc centered

            if(m_processRun->getMyHero()->getMagicCoolDownAngle(button->magicID()) < 360){
                const auto ringSize = to_d(std::lround(to_f(r.w) * m_iconRingSize / m_iconTexSize));
                m_processRun->drawMagicCoolDown(button->magicID(), drawX + r.x + ringSize, drawY + r.y + ringSize, r.w - ringSize * 2, true);
            }
        }
        else if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            g_sdlDevice->drawTexture(texPtr, drawX + r.x, drawY + r.y, r.w, r.h, 0, 0, texW, texH);
        }
    }

    const auto cycleTargetROI = slotROI(m_cycleTargetLoc);
    const auto repeatSpellROI = slotROI(m_repeatSpellLoc);

    drawAsChild(&m_cycleTargetButton, DIR_UPLEFT, cycleTargetROI.x, cycleTargetROI.y, m);
    drawAsChild(&m_repeatSpellButton, DIR_UPLEFT, repeatSpellROI.x, repeatSpellROI.y, m);
}

bool MagicSlotBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    bool took = false;
    for(size_t slot = 0; slot < m_slotLocList.size(); ++slot){
        if(const auto &button = m_buttonList[slot]){
            took |= button->processEvent(event, valid && !took, m.create(slotROI(m_slotLocList[slot])));
        }
    }

    took |= m_cycleTargetButton.processEvent(event, valid && !took, m.create(slotROI(m_cycleTargetLoc)));
    took |= m_repeatSpellButton.processEvent(event, valid && !took, m.create(slotROI(m_repeatSpellLoc)));

    // an empty slot takes the tap too, the hero doesn't walk there
    if(!took && valid){
        switch(event.type){
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                {
                    took = slotAt(to_d(event.button.x), to_d(event.button.y)) >= 0;
                    break;
                }
            default:
                {
                    break;
                }
        }
    }
    return took;
}

int MagicSlotBoard::slotAt(int pixelX, int pixelY) const
{
    if(!show()){
        return -1;
    }

    for(size_t slot = 0; slot < m_slotLocList.size(); ++slot){
        const auto r = slotROI(m_slotLocList[slot]);
        const auto radius = r.w / 2.0f;

        const auto offX = (pixelX + 0.5f) - (dx() + r.x + radius);
        const auto offY = (pixelY + 0.5f) - (dy() + r.y + radius);

        if(offX * offX + offY * offY <= radius * radius){
            return to_d(slot);
        }
    }
    return -1;
}

void MagicSlotBoard::drawDropHint(int slot) const
{
    const auto r = slotROI(m_slotLocList.at(slot));
    if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
        const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
        const SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::RGBA(0, 255, 0, 255));
        g_sdlDevice->drawTexture(texPtr, dx() + r.x, dy() + r.y, r.w, r.h, 0, 0, texW, texH);
    }
}

void MagicSlotBoard::setSlotMagic(int slot, uint32_t magicID)
{
    if(const auto &button = m_buttonList.at(slot); button && button->magicID() == magicID){
        return;
    }

    auto cfgBoard = dynamic_cast<RuntimeConfigBoard *>(m_processRun->getWidget("RuntimeConfigBoard"));
    for(size_t i = 0; i < m_buttonList.size(); ++i){
        if(m_buttonList[i] && m_buttonList[i]->magicID() == magicID){
            m_buttonList[i].reset();
            cfgBoard->setMagicSlot(i, 0);
        }
    }

    m_buttonList.at(slot).reset(makeButton(to_uz(slot), magicID));
    cfgBoard->setMagicSlot(to_uz(slot), magicID);
}

MagicIconRoundButton *MagicSlotBoard::makeButton(size_t slot, uint32_t magicID)
{
    return new MagicIconRoundButton
    {{
        .size = [slot]{ return slotROI(m_slotLocList.at(slot)).w; },

        .magicID = magicID,
        .iconTexID = fflcheck(SkillBoard::getMagicIconGfx(magicID))->magicIcon + 0X2000, // round icons are 0X2000 after the square ones

        .onTrigger = [magicID, this](int)
        {
            m_processRun->useMagic(magicID);
        },

        .onClickDone = false, // uses on press

        // a switch magic which is on, i.e. 烈火剑法, stays pressed
        .showDown = [magicID, this]
        {
            return m_processRun->getMyHero()->hasSwingMagic(magicID);
        },

        // deactivated while cooling down, except a MCT_TOGGLE magic which can be switched any time
        .attrs
        {
            .active = [magicID, this]
            {
                return DBCOM_MAGICRECORD(magicID).castType == MCT_TOGGLE || m_processRun->getMyHero()->getMagicCoolDownAngle(magicID) >= 360;
            },
        },
    }};
}

Widget::ROI MagicSlotBoard::slotROI(const SlotLoc &loc)
{
    const auto ratio = g_sdlDevice->dpToLogical(1.0f);
    const auto size = to_d(std::lround(loc.size * ratio));

    return Widget::ROI
    {
        to_d(std::lround((m_centerX + loc.x) * ratio)) - size / 2,
        to_d(std::lround((m_centerY + loc.y) * ratio)) - size / 2,
        size,
        size,
    };
}

void MagicSlotBoard::loadConfig()
{
    for(size_t slot = 0; slot < m_buttonList.size(); ++slot){
        m_buttonList[slot].reset();

        // a saved magic can be gone from the database
        if(const auto magicID = m_processRun->getRuntimeConfig<RTCFG_MAGICSLOT>(slot); DBCOM_MAGICRECORD(magicID) && SkillBoard::getMagicIconGfx(magicID)){
            m_buttonList[slot].reset(makeButton(slot, magicID));
        }
    }
}
