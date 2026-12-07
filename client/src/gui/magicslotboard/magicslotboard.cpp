#include "colorf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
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

          .w = m_boardSize,
          .h = m_boardSize,

          .attrs
          {
              .inst
              {
                  .show = SDLDevice::touchInput(), // PC casts magic by keys
              },
          },
      }}

    , m_processRun(argProc)
{}

void MagicSlotBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const auto drawX = m.x - m.ro->x;
    const auto drawY = m.y - m.ro->y;

    for(size_t slot = 0; slot < m_slotLocList.size(); ++slot){
        const auto &loc = m_slotLocList[slot];
        if(const auto &button = m_buttonList[slot]){
            drawAsChild(button.get(), DIR_UPLEFT, slotX(loc), slotY(loc), m);
            m_processRun->drawMagicCoolDown(button->magicID(), drawX + slotX(loc), drawY + slotY(loc), loc.size, true);
        }
        else if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            g_sdlDevice->drawTexture(texPtr, drawX + slotX(loc), drawY + slotY(loc), loc.size, loc.size, 0, 0, texW, texH);
        }
    }
}

bool MagicSlotBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    bool took = false;
    for(size_t slot = 0; slot < m_slotLocList.size(); ++slot){
        if(const auto &button = m_buttonList[slot]){
            const auto &loc = m_slotLocList[slot];
            took |= button->processEvent(event, valid && !took, m.create(Widget::ROI{slotX(loc), slotY(loc), loc.size, loc.size}));
        }
    }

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
        const auto &loc = m_slotLocList[slot];
        const auto r = loc.size / 2.0f;

        const auto offX = (pixelX + 0.5f) - (dx() + m_centerX + loc.x);
        const auto offY = (pixelY + 0.5f) - (dy() + m_centerY + loc.y);

        if(offX * offX + offY * offY <= r * r){
            return to_d(slot);
        }
    }
    return -1;
}

void MagicSlotBoard::drawDropHint(int slot) const
{
    const auto &loc = m_slotLocList.at(slot);
    if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
        const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
        const SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::RGBA(0, 255, 0, 255));
        g_sdlDevice->drawTexture(texPtr, dx() + slotX(loc), dy() + slotY(loc), loc.size, loc.size, 0, 0, texW, texH);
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
        .size = m_slotLocList.at(slot).size,
        .magicID = magicID,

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
