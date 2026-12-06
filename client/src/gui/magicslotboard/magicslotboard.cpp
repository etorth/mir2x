#include <array>
#include "sdldevice.hpp"
#include "progusedb.hpp"
#include "magicslotboard.hpp"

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
}

MagicSlotBoard::MagicSlotBoard(
        Widget::VarDir argDir,
        Widget::VarInt argX,
        Widget::VarInt argY)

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
{}

void MagicSlotBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const auto drawX = m.x - m.ro->x;
    const auto drawY = m.y - m.ro->y;

    if(auto texPtr = g_progUseDB->retrieve(m_emptySlotTexID)){
        const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
        for(const auto &slot: slotLocList){
            g_sdlDevice->drawTexture(texPtr, drawX + centerX + slot.x - slot.size / 2, drawY + centerY + slot.y - slot.size / 2, slot.size, slot.size, 0, 0, texW, texH);
        }
    }
}
