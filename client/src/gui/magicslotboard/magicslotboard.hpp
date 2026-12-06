#pragma once
#include <cstdint>
#include "widget.hpp"

// android and iOS magic slots at the bottom-right corner, the counterpart of the joystick
// one big slot at the corner, smaller slots around it, empty slots only for now

class MagicSlotBoard: public Widget
{
    private:
        constexpr static uint32_t m_emptySlotTexID = 0X05010000;

    public:
        MagicSlotBoard(Widget::VarDir,
                Widget::VarInt,
                Widget::VarInt);

    protected:
        void drawDefault(Widget::ROIMap) const override;
};
