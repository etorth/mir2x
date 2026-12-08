#include <algorithm>
#include <cmath>
#include "overheadboard.hpp"
#include "processrun.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "gfxshapeboard.hpp"
#include "gfxcenterboard.hpp"
#include "dbcomid.hpp"

extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;

class HPBuffIcon: public Widget
{
    public:
        constexpr static int buffIconDrawW = 10;
        constexpr static int buffIconDrawH = 10;

        constexpr static int buffIconsPerRow = 3; // when HP numbers disabled
        constexpr static double buffIconAniPeriod = 1500.0;

    private:
        struct InitArgs
        {
            uint32_t gfxID = SYS_U32NIL;
            int      favor = FAVOR_NONE;

            std::function<int()> rowIcons {};
            Widget::WADPair parent {};
        };

    private:
        ImageBoard m_image;
        GfxShapeBoard m_border;

    private:
        double m_accuTime = 0;

    public:
        HPBuffIcon(HPBuffIcon::InitArgs args)
            : Widget
              {{
                  .x = [rowIcons = args.rowIcons](const Widget *widget)
                  {
                      return to_d(widget->childID().value() % rowIcons()) * buffIconDrawW;
                  },

                  .y = [parent = args.parent.widget, rowIcons = args.rowIcons](const Widget *widget)
                  {
                      const auto  iconsPerRow = rowIcons();
                      const auto     childRow = static_cast<int>(widget             ->childID().value()) / iconsPerRow;
                      const auto lastChildRow = static_cast<int>(parent->lastChild()->childID().value()) / iconsPerRow;

                      return (lastChildRow - childRow) * buffIconDrawH;
                  },

                  .w = buffIconDrawW,
                  .h = buffIconDrawH,

                  .parent = std::move(args.parent),
              }}

            , m_image
              {{
                  .w = buffIconDrawW,
                  .h = buffIconDrawH,

                  .texLoadFunc = [gfxID = args.gfxID]{ return g_progUseDB->retrieve(gfxID); },
                  .parent{this},
              }}

            , m_border
              {{
                  .w = buffIconDrawW,
                  .h = buffIconDrawH,

                  .drawFunc = [favor = args.favor, this](const Widget *, int x, int y)
                  {
                      const auto color = [favor]
                      {
                          if     ((favor & FAVOR_GOOD) && !(favor & FAVOR_BAD)){ return colorf::GREEN ; }
                          else if((favor & FAVOR_BAD) && !(favor & FAVOR_GOOD)){ return colorf::RED   ; }
                          else                                                 { return colorf::YELLOW; }
                      }();

                      const auto edgePixelCount = (buffIconDrawW + buffIconDrawH) * 2 - 4;
                      const auto startLoc = static_cast<int>(edgePixelCount * std::fmod(m_accuTime, buffIconAniPeriod) / buffIconAniPeriod);

                      g_sdlDevice->drawBoxFading(
                              color + colorf::A_SHF(255),
                              color + colorf::A_SHF( 64),

                              x,
                              y,

                              buffIconDrawW,
                              buffIconDrawH,

                              startLoc,
                              buffIconDrawW + buffIconDrawH);
                  },
                  .parent{this},
              }}
        {}

    public:
        void updateDefault(double fUpdateTime) override
        {
            m_accuTime += fUpdateTime;
        }
};

OverHeadBoard::OverHeadBoard(OverHeadBoard::InitArgs args)
    : Widget
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),

          .w = std::nullopt,
          .h = std::nullopt,

          .parent = std::move(args.parent),
      }}

    , m_runProc(fflcheck(args.runProc))
    , m_creature(fflcheck(args.creature))

    , m_sayBoard
      {{
          .width = 160,
          .corner = 3,
          .showTime = 5000,
          .entryLimit = 10,
          .align = ItemAlign::UPLEFT,
          .margin{2, 2, 2, 2},
          .bgColor = colorf::RGBA(0, 0, 0, 128),
      }}

    , m_targetMarker
      {{
          .texAniID = 0X00000218,
      }}

    , m_teamToken
      {{
          .texAniID = 0X00000220,
      }}

    , m_iconArea
      {{
          .w = 0, // reset later
          .h = std::nullopt,
      }}

    , m_numbers
      {{
          // it decides the full widget width
          // so put it ahead, and setup its location later

          .textFunc = [this]
          {
              const int    hp = m_creature->getSDHealth().has_value() ? m_creature->getSDHealth()->hp         : 0;
              const int maxHP = m_creature->getSDHealth().has_value() ? m_creature->getSDHealth()->getMaxHP() : 0;

              return str_printf("%*d/%d", std::max<int>(1, to_d(std::to_string(maxHP).size())), hp, maxHP);
          },

          .font
          {
              .id = 15,
              .size = 16,
              .color = colorf::WHITE_A255,
          },

          .attrs
          {
              .show = [this]
              {
                  return showNumber() && m_creature->getSDHealth().has_value();
              },
          },
      }}

    , m_empty{{.texLoadFunc = [this]{ return g_progUseDB->retrieve(showNumber() ? 0X00000016 : 0X00000014); }}}
    , m_full {{.texLoadFunc = [this]{ return g_progUseDB->retrieve(showNumber() ? 0X00000017 : 0X00000015); }}}

    , m_resizeEmpty
      {{
          .getter = &m_empty,
          .vr
          {
              std::max<int>(1, BAR_W_MARGIN),
              0,
              [this]{ return m_empty.w() - 2 * std::max<int>(1, BAR_W_MARGIN); },
              [this]{ return m_empty.h(); },
          },

          .resize
          {
              [this]{ return barWidth() - 2 * std::max<int>(1, BAR_W_MARGIN); },
              [this]{ return m_empty.h(); },
          },

          .bgDrawFunc = [this](int drawDstX, int drawDstY)
          {
              if(showNumber()){
                  g_sdlDevice->fillRectangle(colorf::BLACK_A255, drawDstX, drawDstY, m_resizeEmpty.w(), m_resizeEmpty.h());
              }
          },
      }}

    , m_resizeFull
      {{
          .getter = &m_full,
          .vr
          {
              std::max<int>(1, BAR_W_MARGIN),
              0,
              [this]{ return m_empty.w() - 2 * std::max<int>(1, BAR_W_MARGIN); },
              [this]{ return m_empty.h(); },
          },

          .resize
          {
              [this]{ return barWidth() - 2 * std::max<int>(1, BAR_W_MARGIN); },
              [this]{ return m_empty.h(); },
          },
      }}

    , m_resizeFullCrop
      {{
          .getter = &m_resizeFull,
          .vr
          {
              0,
              0,
              [this]{ return barWidthClip(); },
              [this]{ return barHeight   (); },
          },
      }}

    , m_stallBar
      {{
          .nameFunc = [this] -> std::string
          {
              if(auto hero = dynamic_cast<Hero *>(m_creature)){
                  return hero->getStallName();
              }
              return {};
          },

          .onClick = [this]
          {
              if(auto hero = dynamic_cast<Hero *>(m_creature)){
                  m_runProc->openStallBoard(hero->dbid());
              }
          },
      }}

    , m_flex
      {{
          .align = ItemAlign::CENTER,
          .childList
          {
              {std::addressof(m_sayBoard    ), false},
              {std::addressof(m_targetMarker), false},
              {std::addressof(m_teamToken   ), false},
              {std::addressof(m_iconArea    ), false},

              {new GfxCenterBoard
              {{
                  .childList
                  {
                      {new Widget
                      {{
                          .w = std::nullopt,
                          .h = std::nullopt,
                          .childList
                          {
                              {&m_resizeEmpty   },
                              {&m_resizeFullCrop},
                          },
                      }}, true},
                      {&m_numbers},
                  },

                  .attrs
                  {
                      .inst
                      {
                          .show = [this]{ return showBar(); },
                      }
                  },
              }}, true},

              {std::addressof(m_stallBar), false},
          },

          .parent
          {
              .widget = this,
              .autoDelete = false,
          },
      }}
{
    m_sayBoard.setShow([this]
    {
        return !m_sayBoard.empty();
    });

    m_targetMarker.setShow([this]
    {
        return m_creature->alive() && m_runProc->getFocusUID(FOCUS_MAGIC) == m_creature->UID();
    });

    m_teamToken.setShow([this]
    {
        if(auto hero = dynamic_cast<Hero *>(m_creature); hero && hero->isTeamLeader()){
            return true;
        }
        return false;
    });

    m_stallBar.setShow([this]
    {
        return showStall();
    });

    m_iconArea.setW([this]{ return buffIconsPerRow() * HPBuffIcon::buffIconDrawW; });
}

bool OverHeadBoard::showNumber() const
{
    return m_runProc->getRuntimeConfig<RTCFG_数字显血>();
}

bool OverHeadBoard::showBar() const
{
    if(showStall()){
        return false;
    }

    if(m_runProc->getRuntimeConfig<RTCFG_显示血条>()){
        return true;
    }

    if(m_runProc->getRuntimeConfig<RTCFG_满血隐藏血条>()){
        return m_creature->getSDHealth().has_value() && m_creature->getSDHealth()->hp < m_creature->getSDHealth()->getMaxHP();
    }

    return false;
}

bool OverHeadBoard::showStall() const
{
    if(auto hero = dynamic_cast<Hero *>(m_creature)){
        return hero->stallSelling();
    }
    return false;
}

int OverHeadBoard::barWidthClip() const
{
    return to_d(barWidth() * m_creature->getSDHealth().and_then(&SDHealth::hpRatio).value_or(1.0f));
}

int OverHeadBoard::baseBarWidth() const
{
    return SDLDeviceHelper::getTextureWidth(g_progUseDB->retrieve(0X00000014));
}

int OverHeadBoard::barWidth() const
{
    return buffIconsPerRow() * HPBuffIcon::buffIconDrawW + 2 * BAR_W_MARGIN;
}

int OverHeadBoard::barHeight() const
{
    return SDLDeviceHelper::getTextureHeight(m_empty.getTexture());
}

int OverHeadBoard::buffIconsPerRow() const
{
    if(showNumber()){
        return (std::max<int>(BAR_W_MIN, m_numbers.w()) + HPBuffIcon::buffIconDrawW - 1) / HPBuffIcon::buffIconDrawW;
    }
    return HPBuffIcon::buffIconsPerRow;
}

void OverHeadBoard::setBuffIDList(const SDBuffIDList &list)
{
    m_iconArea.clearChild();
    m_iconArea.purge();

    for(const auto id: list.idList){
        const auto &br = DBCOM_BUFFRECORD(id);
        fflassert(br);
        if(br.icon.gfxID != SYS_U32NIL && g_progUseDB->retrieve(br.icon.gfxID)){
            new HPBuffIcon
            {{
                .gfxID = br.icon.gfxID,
                .favor = br.favor,

                .rowIcons = [this]
                {
                    return buffIconsPerRow();
                },

                .parent
                {
                    .widget = std::addressof(m_iconArea),
                    .autoDelete = true,
                },
            }};
        }
    }
}

void OverHeadBoard::addSay(const std::u8string &message)
{
    m_sayBoard.addMessage(message);
}
