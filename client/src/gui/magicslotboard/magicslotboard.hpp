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
        ProcessRun *m_processRun;

    private:
        // not children, the board is not in the gui tree and never purges
        std::array<std::unique_ptr<MagicIconRoundButton>, 8> m_buttonList;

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
};
