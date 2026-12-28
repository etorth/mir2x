#include "menupage.hpp"
#include "sdldevice.hpp"
#include "tabheader.hpp"

extern SDLDevice *g_sdlDevice;

MenuPage::MenuPage(
        dir8_t argDir,
        int argX,
        int argY,

        Widget::VarSizeOpt argSeperatorW,
        int argGap,

        std::vector<MenuPage::AddTabArgs> argTabList,

        Widget *argParent,
        bool    argAutoDelete)

    : Widget
      {{
          .dir = argDir,

          .x = argX,
          .y = argY,
          .w = std::nullopt,
          .h = std::nullopt,

          .parent
          {
              .widget = argParent,
              .autoDelete = argAutoDelete,
          }
      }}

    , m_tabHeaderBg
      {{
          .drawFunc = [this](const Widget *self, int drawDstX, int drawDstY)
          {
              if(const auto header = selectedHeader()){
                  const int headerX = header->rdx(self);
                  const int headerY = header->rdy(self);

                  g_sdlDevice->fillRectangle(colorf::RGBA(231, 231, 189, 100),
                          drawDstX + headerX,
                          drawDstY + headerY,

                          header->w(),
                          header->h());

                  g_sdlDevice->drawLine(colorf::RGBA(231, 231, 189, 100),
                          drawDstX,
                          drawDstY + headerY + header->h(),

                          drawDstX + self->w(),
                          drawDstY + headerY + header->h());
              }
          },

          .parent{this},
      }}

    , m_tabHeaderFlex
      {{
          .v = false,
          .align = ItemAlign::UPLEFT,
          .itemSpace = 10,

          .parent{this},
      }}
{
    fflassert(argGap >= 0, argGap);

    for(auto &args: argTabList){
        fflassert(str_haschar(args.header));
        fflassert(args.tab.widget);

        auto tab = args.tab.widget;
        addChild(tab, args.tab.autoDelete);

        auto header = new TabHeader
        {
            DIR_UPLEFT,
            0,
            0,

            args.header,
            [this](Widget *self, int)
            {
                m_selectedHeader = self->parent();
            },

            tab,
        };

        header->setShow(std::move(args.show));
        m_tabHeaderFlex.addItem(header, true);

        tab->setShow([this, header]{ return selectedHeader() == header; });
        tab->moveAt(DIR_UPLEFT, 0, [this, argGap]{ return m_tabHeaderFlex.h() + argGap; });
    }

    m_tabHeaderBg.setSize([argSeperatorW = std::move(argSeperatorW), this]
    {
        if(argSeperatorW.has_value()){
            return Widget::evalSize(argSeperatorW.value(), this, nullptr);
        }
        else{
            return maxChildCoverWExcept(&m_tabHeaderBg);
        }
    },

    [this]{ return maxChildCoverHExcept(&m_tabHeaderBg); });
}

Widget *MenuPage::selectedHeader() const
{
    if(m_selectedHeader && m_selectedHeader->localShow()){
        return m_selectedHeader;
    }

    Widget *first = nullptr;
    m_tabHeaderFlex.foreachItem([&first](Widget *item, bool)
    {
        if(item->localShow()){
            first = item;
            return true;
        }
        return false;
    });

    return first;
}
