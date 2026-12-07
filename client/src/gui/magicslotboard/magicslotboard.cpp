#include <array>
#include <type_traits>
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

namespace
{
    struct SlotLoc
    {
        int x;    // slot center, relative to the big slot center
        int y;
        int size; // texture is 74 x 74
    };

    // symmetric along the diagonal through the corner
    constexpr std::array<SlotLoc, 8> slotLocList
    {{
        {   0,    0, 74}, // big slot at the corner

        {  13,  -71, 48}, // inner ring: up, up-left, left
        { -47,  -47, 48},
        { -71,   13, 48},

        {  21, -125, 32}, // outer ring: beyond up, in the two gaps, beyond left
        { -34,  -96, 32},
        { -96,  -34, 32},
        {-125,   21, 32},
    }};

    // big slot center in the board, the outer ring reaches 141 up and left, the big slot reaches 37 down and right
    constexpr int centerX = 141;
    constexpr int centerY = 141;
    constexpr int boardSize = centerX + 37;

    // slot top-left in the board
    constexpr int slotX(const SlotLoc &loc) { return centerX + loc.x - loc.size / 2; }
    constexpr int slotY(const SlotLoc &loc) { return centerY + loc.y - loc.size / 2; }

    MagicIconRoundButton *makeButton(size_t slot, uint32_t magicID)
    {
        return new MagicIconRoundButton
        {{
            .size = slotLocList.at(slot).size,
            .magicID = magicID,
        }};
    }
}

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

          .w = boardSize,
          .h = boardSize,

          .attrs
          {
              .inst
              {
                  .show = SDLDevice::touchInput(), // PC casts magic by keys
              },
          },
      }}

    , m_processRun(argProc)
{
    static_assert(std::tuple_size_v<decltype(m_buttonList)> == slotLocList.size());
}

void MagicSlotBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const auto drawX = m.x - m.ro->x;
    const auto drawY = m.y - m.ro->y;

    for(size_t slot = 0; slot < slotLocList.size(); ++slot){
        const auto &loc = slotLocList[slot];
        if(const auto &button = m_buttonList[slot]){
            drawAsChild(button.get(), DIR_UPLEFT, slotX(loc), slotY(loc), m);
        }
        else if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            g_sdlDevice->drawTexture(texPtr, drawX + slotX(loc), drawY + slotY(loc), loc.size, loc.size, 0, 0, texW, texH);
        }
    }
}

int MagicSlotBoard::slotAt(int pixelX, int pixelY) const
{
    if(!show()){
        return -1;
    }

    for(size_t slot = 0; slot < slotLocList.size(); ++slot){
        const auto &loc = slotLocList[slot];
        const auto r = loc.size / 2.0f;

        const auto offX = (pixelX + 0.5f) - (dx() + centerX + loc.x);
        const auto offY = (pixelY + 0.5f) - (dy() + centerY + loc.y);

        if(offX * offX + offY * offY <= r * r){
            return to_d(slot);
        }
    }
    return -1;
}

void MagicSlotBoard::drawDropHint(int slot) const
{
    const auto &loc = slotLocList.at(slot);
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
