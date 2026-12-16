#pragma once
#include <cstdint>
#include <tuple>
#include <string>
#include <optional>
#include "widget.hpp"
#include "layoutboard.hpp"
#include "tritexbutton.hpp"
#include "gfxshapeboard.hpp"

class ProcessRun;
class QuickAccessBoard: public Widget
{
    private:
        constexpr static uint32_t m_texID = 0X00000060;

    private:
        ProcessRun *m_processRun;

    private:
        ImageBoard m_bg;
        TritexButton m_buttonClose;

    private:
        bool m_dragBoard = false; // left press landed on empty board space, motion moves the board

    private:
        // mobile, a press on a filled slot waits to tell
        //
        //     1. drag past the slop: takes it off the belt to hand
        //     2. release in time   : uses it
        //     3. hold still        : opens the slot menu
        struct TouchPress
        {
            int slot = -1;

            float pressX = 0.0f;
            float pressY = 0.0f;
            Uint64 pressTime = 0;
        };

        struct SlotMenu
        {
            int slot = -1;

            int x = 0;
            int y = 0;
        };

        std::optional<TouchPress> m_touchPress;
        std::optional<SlotMenu>   m_slotMenu;

    private:
        LayoutBoard m_menuText; // 使用 / 取下, not a child, the menu can go out of the board

    public:
        QuickAccessBoard(dir8_t,
                Widget::VarInt,
                Widget::VarInt,

                ProcessRun *,

                Widget * = nullptr,
                bool     = false);

    public:
        void updateDefault(double) override;

    public:
        void drawDefault(Widget::ROIMap) const override;

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

    public:
        Widget::ROI getGridLoc(int slot)
        {
            fflassert(slot >= 0, slot);
            fflassert(slot <  6, slot);

            return {17 + 42 * slot, 6, 36, 36};
        }

    public:
        void gridConsume(int);

    private:
        std::tuple<int, int> menuBoxSize() const;

    private:
        void openSlotMenu(const TouchPress &);
        bool processSlotMenuEvent(const SDL_Event &);
        void onSlotMenuClick(const std::string &);

    public:
        // drops the pending press and closes the slot menu
        // i.e. touch cancelled, a following button up is not a tap
        void cancelTouch();
};
