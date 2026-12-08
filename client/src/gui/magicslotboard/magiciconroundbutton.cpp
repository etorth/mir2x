#include "fflerror.hpp"
#include "dbcomid.hpp"
#include "progusedb.hpp"
#include "magiciconroundbutton.hpp"

extern ProgUseDB *g_progUseDB;

MagicIconRoundButton::MagicIconRoundButton(MagicIconRoundButton::InitArgs args)
    : TrigfxButton
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),

          .gfxFunc = [this](int state) -> const Widget *
          {
              if(Widget::evalBool(m_showDown, this)){
                  return &m_down;
              }

              switch(state){
                  case BEVENT_OFF: return &m_off;
                  case BEVENT_ON : return &m_on;
                  default        : return &m_down;
              }
          },

          .onOverIn  = std::move(args.onOverIn),
          .onOverOut = std::move(args.onOverOut),

          .onClick   = std::move(args.onClick),
          .onTrigger = std::move(args.onTrigger),

          .onClickDone = args.onClickDone,
          .round = true,

          .attrs  = std::move(args.attrs),
          .parent = std::move(args.parent),
      }}

    , m_magicID(fflcheck(args.magicID, (args.magicID == 0) || DBCOM_MAGICRECORD(args.magicID)))
    , m_iconTexID(fflcheck(args.iconTexID, args.iconTexID != SYS_U32NIL))
    , m_showDown(std::move(args.showDown))

    , m_off
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconTexID, 0); },
      }}

    , m_on
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconTexID, 1); },
      }}

    , m_down
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconTexID, 2); },
      }}
{}
