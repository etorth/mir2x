#pragma once
#include "widget.hpp"
#include "serdesmsg.hpp"
#include "texslider.hpp"
#include "imageboard.hpp"
#include "tritexbutton.hpp"
#include "gfxshapeboard.hpp"

class ProcessRun;
class HorseBoard: public Widget
{
    private:
        [[maybe_unused]] ProcessRun *m_processRun;

    private:
        GfxShapeBoard m_greyBg;
        ImageBoard     m_imageBg;

    private:
        TritexButton m_close;

    private:
        TritexButton m_up;
        TritexButton m_down;
        TritexButton m_hide;
        TritexButton m_show;

    public:
        HorseBoard(
                dir8_t,

                Widget::VarInt,
                Widget::VarInt,

                ProcessRun *,

                Widget * = nullptr,
                bool     = false);

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;
};
