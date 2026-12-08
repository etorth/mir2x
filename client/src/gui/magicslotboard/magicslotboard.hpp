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
// the two bottom places of the outer ring are function buttons, cycle target and repeat spell, no magic goes there

class ProcessRun;
class MagicSlotBoard: public Widget
{
    private:
        constexpr static uint32_t m_emptySlotTexID   = 0X05010000;
        constexpr static uint32_t m_cycleTargetTexID = 0X05011002;
        constexpr static uint32_t m_repeatSpellTexID = 0X05011000;

    private:
        // every round magic icon texture is 74 x 74, a bronze ring around an inner disc
        // the ring with its transparent margin takes 9 pixels from the edge, leaves a disc of diameter 56
        constexpr static int m_iconTexSize  = 74;
        constexpr static int m_iconRingSize =  9;

    private:
        struct SlotLoc
        {
            int x;    // slot center relative to the big slot center, in dp
            int y;
            int size; // diameter in dp, texture is 74 x 74
        };

        // symmetric along the horizontal line through the big slot
        // every slot touches the slots it leans on, the transparent texture margins leave the visible gap
        // the outer ring is less used, its slots are smaller
        //
        //     inner ring: hugs the big slot, neighbors hug each other, radius 54, every 48.1 degrees
        //     outer ring: only above and below, the left side stays open
        //                 one in the top gap and one in the bottom gap of the inner ring, leaning on two inner slots
        //                 one beyond the top end and one beyond the bottom end of the inner ring, leaning on the inner end slot and the gap slot
        //                 the bottom two are the function buttons
        //
        constexpr static std::array<SlotLoc, 8> m_slotLocList
        {{
            {   0,   0, 64}, // big slot

            {   6, -54, 44}, // inner ring, top to bottom
            { -36, -40, 44},
            { -54,   0, 44},
            { -36,  40, 44},
            {   6,  54, 44},

            {   4, -92, 32}, // outer ring, top two
            { -25, -76, 32},
        }};

        constexpr static SlotLoc m_cycleTargetLoc { -25, 76, 32}; // outer ring bottom gap, used more, closer to the big slot
        constexpr static SlotLoc m_repeatSpellLoc {   4, 92, 32}; // outer ring bottom end

        // big slot center in the board in dp
        // the inner ring reaches 76 left, the outer ring reaches 108 up and down, the big slot reaches 32 right
        constexpr static int m_centerX = 76;
        constexpr static int m_centerY = 108;

        constexpr static int m_boardW = m_centerX + 32;
        constexpr static int m_boardH = m_centerY *  2;

    private:
        ProcessRun *m_processRun;

    private:
        // not children, the board is not in the gui tree and never purges
        std::array<std::unique_ptr<MagicIconRoundButton>, m_slotLocList.size()> m_buttonList;

    private:
        MagicIconRoundButton m_cycleTargetButton;
        MagicIconRoundButton m_repeatSpellButton; // stays pressed while on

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
