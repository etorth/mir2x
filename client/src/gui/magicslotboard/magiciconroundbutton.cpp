#include "fflerror.hpp"
#include "dbcomid.hpp"
#include "progusedb.hpp"
#include "gui/skillboard/skillboard.hpp"
#include "magiciconroundbutton.hpp"

extern ProgUseDB *g_progUseDB;

MagicIconRoundButton::MagicIconRoundButton(MagicIconRoundButton::InitArgs args)
    : TrigfxButton
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),

          .onOverIn  = std::move(args.onOverIn),
          .onOverOut = std::move(args.onOverOut),

          .onClick   = std::move(args.onClick),
          .onTrigger = std::move(args.onTrigger),

          .onClickDone = args.onClickDone,
          .round = true,

          .parent = std::move(args.parent),
      }}

      // round icons pair with the skill board's square icons: 0X05001xxx -> 0X05003xxx
    , m_iconID(SkillBoard::getMagicIconGfx(fflcheck(args.magicID, true
                && DBCOM_MAGICRECORD(args.magicID)
                && SkillBoard::getMagicIconGfx(args.magicID)))->magicIcon + 0X2000)

    , m_off
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconID, 0); },
      }}

    , m_on
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconID, 1); },
      }}

    , m_down
      {{
          .w = args.size,
          .h = args.size,
          .texLoadFunc = [this]{ return g_progUseDB->retrieve(m_iconID, 2); },
      }}
{
    setGfxList({&m_off, &m_on, &m_down});
}
