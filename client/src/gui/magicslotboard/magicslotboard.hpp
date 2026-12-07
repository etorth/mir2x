#pragma once
#include <array>
#include <memory>
#include <cstdint>
#include "widget.hpp"
#include "magiciconroundbutton.hpp"

// android and iOS magic slots at the right side, the counterpart of the joystick
// one big slot at the right, two rings of smaller slots around its left half
// sizes are in dp, the board keeps its physical size for fingers whatever the window scale
// magics are put into slots by dragging their icons from the skill board, saved as RTCFG_MAGICSLOT

class ProcessRun;
class MagicSlotBoard: public Widget
{
    private:
        constexpr static uint32_t m_emptySlotTexID = 0X05010000;

    private:
        struct SlotLoc
        {
            int x;    // slot center relative to the big slot center, in dp
            int y;
            int size; // diameter in dp, texture is 74 x 74
        };

        // symmetric along the horizontal line through the big slot
        // every slot keeps a 6dp gap to the slots it leans on
        //
        //     inner ring: hugs the big slot, neighbors hug each other, radius 66, every 48.3 degrees
        //     outer ring: one in each gap of the inner ring, radius 100, leaning on two inner slots
        //                 one beyond each of the three ends of the inner ring, radius 114
        //
        constexpr static std::array<SlotLoc, 13> m_slotLocList
        {{
            {   0,    0, 72}, // big slot

            {   8,  -66, 48}, // inner ring, top to bottom
            { -44,  -49, 48},
            { -66,    0, 48},
            { -44,   49, 48},
            {   8,   66, 48},

            {  13, -113, 36}, // outer ring, top to bottom
            { -30,  -95, 36},
            { -91,  -41, 36},
            {-114,    0, 36},
            { -91,   41, 36},
            { -30,   95, 36},
            {  13,  113, 36},
        }};

        // big slot center in the board in dp
        // the outer ring reaches 132 left and 131 up and down, the big slot reaches 36 right
        constexpr static int m_centerX = 132;
        constexpr static int m_centerY = 131;

        constexpr static int m_boardW = m_centerX + 36;
        constexpr static int m_boardH = m_centerY * 2;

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
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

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
        // slot top-left and diameter in the board, in logical pixels by the current window scale
        static Widget::ROI slotROI(const SlotLoc &);

    private:
        MagicIconRoundButton *makeButton(size_t, uint32_t);
};
