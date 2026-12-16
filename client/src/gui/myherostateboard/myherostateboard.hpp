#pragma once
#include "widget.hpp"
#include "sysconst.hpp"
#include "labelboard.hpp"
#include "protocoldef.hpp"
#include "tritexbutton.hpp"

class ProcessRun;
class MyHeroStateBoard: public Widget
{
    private:
        struct WearGrid
        {
            int x = 0;
            int y = 0;
            int w = SYS_INVGRIDPW;
            int h = SYS_INVGRIDPH;
            const char8_t *type = nullptr;
        };

    private:
        static constexpr int m_equipCharX =  90;
        static constexpr int m_equipCharY = 200;

    private:
        const std::array<WearGrid, WLG_END> m_gridList;

    private:
        TritexButton m_closeButton;

    private:
        ProcessRun *m_processRun;

    private:
        bool m_dragBoard = false; // left press landed on empty board space, motion moves the board

    public:
        MyHeroStateBoard(Widget::VarInt, Widget::VarInt, ProcessRun *, Widget * = nullptr, bool = false);

    public:
        void updateDefault(double) override;

    public:
        void drawDefault(Widget::ROIMap) const override;
        void drawWear();

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

    private:
        void drawItemHoverText(int) const;
};
