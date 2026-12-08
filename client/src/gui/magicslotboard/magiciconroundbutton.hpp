#pragma once
#include <cstdint>
#include "sysconst.hpp"
#include "imageboard.hpp"
#include "trigfxbutton.hpp"

// round icon of a magic, or of a function like repeat spell, takes events only inside the circle
// the icon has 3 frames for off, on and down, scaled to the button size

class MagicIconRoundButton: public TrigfxButton
{
    private:
        struct InitArgs final
        {
            Widget::VarDir dir = DIR_UPLEFT;

            Widget::VarInt x = 0;
            Widget::VarInt y = 0;

            Widget::VarSize size = 0; // diameter

            uint32_t magicID   = 0; // 0 for a function button
            uint32_t iconTexID = SYS_U32NIL;

            Button::OverCBFunc onOverIn  = nullptr;
            Button::OverCBFunc onOverOut = nullptr;

            Button::ClickCBFunc onClick = nullptr;
            Button::TriggerCBFunc onTrigger = nullptr;

            bool onClickDone = true;

            // draws the down frame whatever the state, like a pressed radio button
            // only the gfx, the button state still works as a normal button
            Widget::VarBool showDown = false;

            Widget::InstAttrs attrs {};
            Widget::WADPair  parent {};
        };

    private:
        const uint32_t m_magicID;
        const uint32_t m_iconTexID;

    private:
        const Widget::VarBool m_showDown;

    private:
        ImageBoard m_off;
        ImageBoard m_on;
        ImageBoard m_down;

    public:
        MagicIconRoundButton(MagicIconRoundButton::InitArgs);

    public:
        uint32_t magicID() const
        {
            return m_magicID;
        }
};
