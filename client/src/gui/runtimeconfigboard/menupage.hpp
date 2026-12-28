#pragma once
#include <vector>
#include "widget.hpp"
#include "gfxshapeboard.hpp"
#include "itemflex.hpp"

class MenuPage: public Widget
{
    public:
        struct AddTabArgs final
        {
            const char8_t *header = nullptr;
            Widget::WADPair tab {};
            Widget::VarBool show = true;
        };

    private:
        GfxShapeBoard m_tabHeaderBg;
        ItemFlex       m_tabHeaderFlex;

    private:
        Widget *m_selectedHeader = nullptr;

    private:
        Widget *selectedHeader() const;

    public:
        MenuPage(dir8_t,
                int,
                int,

                Widget::VarSizeOpt,
                int,

                std::vector<MenuPage::AddTabArgs>,

                Widget * = nullptr,
                bool     = false);
};
