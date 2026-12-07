#pragma once
#include <array>
#include <memory>
#include <cstdint>
#include "widget.hpp"
#include "magiciconroundbutton.hpp"

// android and iOS magic slots at the bottom-right corner, the counterpart of the joystick
// one big slot at the corner, smaller slots around it
// magics are put into slots by dragging their icons from the skill board, saved as RTCFG_MAGICSLOT

class ProcessRun;
class MagicSlotBoard: public Widget
{
    private:
        constexpr static uint32_t m_emptySlotTexID = 0X05010000;

    private:
        struct SlotLoc
        {
            int x;    // slot center, relative to the big slot center
            int y;
            int size; // texture is 74 x 74
        };

        // symmetric along the diagonal through the corner
        constexpr static std::array<SlotLoc, 8> m_slotLocList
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
        constexpr static int m_centerX = 141;
        constexpr static int m_centerY = 141;
        constexpr static int m_boardSize = m_centerX + 37;

    private:
        ProcessRun *m_processRun;

    private:
        // not children, the board is not in the gui tree and never purges
        std::array<std::unique_ptr<MagicIconRoundButton>, m_slotLocList.size()> m_buttonList;

    public:
        MagicSlotBoard(Widget::VarDir,
                Widget::VarInt,
                Widget::VarInt,

                ProcessRun *);

    protected:
        void drawDefault(Widget::ROIMap) const override;

    public:
        // slot whose round area covers the point in the window, -1 if none
        int slotAt(int, int) const;

    public:
        // drawn over the slot while a dragged magic icon is on it
        void drawDropHint(int) const;

    public:
        // the magic leaves the slot it was in, both slots are saved
        void setSlotMagic(int, uint32_t);

    public:
        // fills all slots by the runtime config
        void loadConfig();

    private:
        // slot top-left in the board
        constexpr static int slotX(const SlotLoc &loc) { return m_centerX + loc.x - loc.size / 2; }
        constexpr static int slotY(const SlotLoc &loc) { return m_centerY + loc.y - loc.size / 2; }

    private:
        static MagicIconRoundButton *makeButton(size_t slot, uint32_t magicID)
        {
            return new MagicIconRoundButton
            {{
                .size = m_slotLocList.at(slot).size,
                .magicID = magicID,
            }};
        }
};
