#include "sdldevice.hpp"
#include "progusedb.hpp"
#include "horseboard.hpp"
#include "processrun.hpp"

extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;

HorseBoard::HorseBoard(
        dir8_t argDir,

        Widget::VarInt argX,
        Widget::VarInt argY,

        ProcessRun *argProc,

        Widget *argParent,
        bool    argAutoDelete)

    : Widget
      {{
          .dir = argDir,

          .x = std::move(argX),
          .y = std::move(argY),

          .w = 257,
          .h = 322,

          .parent
          {
              argParent,
              argAutoDelete,
          }
      }}

    , m_processRun(argProc)
    , m_greyBg
      {{
          .w = [this](const Widget *){ return w(); },
          .h = [this](const Widget *){ return h(); },

          .drawFunc = [](const Widget *self, int drawDstX, int drawDstY)
          {
              g_sdlDevice->fillRectangle(colorf::GREY + colorf::A_SHF(255), drawDstX, drawDstY, self->w(), self->h());
          },

          .parent{this},
      }}

    , m_imageBg
      {{
          .texLoadFunc = [](const Widget *)
          {
              return g_progUseDB->retrieve(0X00000700);
          },

          .blendMode = SDL_BLENDMODE_NONE,
          .parent{this},
      }}

    , m_close
      {{
          .x = 217,
          .y = 278,

          .texAniOpt = 0X0000001C,

          .onTrigger = [this](Widget *, int)
          {
              setShow(false);
          },

          .parent{this},
      }}

    , m_up
      {{
          .x = 20,
          .y = 231,

          .texAniOpt = 0X00000710,

          .onTrigger = [this](Widget *, int)
          {
              m_processRun->requestMount(true);
          },

          .parent{this},
      }}

    , m_down
      {{
          .x = 77,
          .y = 231,

          .texAniOpt = 0X00000720,

          .onTrigger = [this](Widget *, int)
          {
              m_processRun->requestMount(false);
          },

          .parent{this},
      }}

    , m_hide
      {{
          .x = 134,
          .y = 231,

          .texAniOpt = 0X00000730,

          .onTrigger = [](Widget *, int)
          {
          },

          .parent{this},
      }}

    , m_show
      {{
          .x = 191,
          .y = 231,

          .texAniOpt = 0X00000740,

          .onTrigger = [](Widget *, int)
          {
          },

          .parent{this},
      }}
{
    setShow(false);
}

bool HorseBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    if(!valid){
        return consumeFocus(false);
    }

    if(m_close.processEventParent(event, valid, m)){ return true; }
    if(m_up   .processEventParent(event, valid, m)){ return true; }
    if(m_down .processEventParent(event, valid, m)){ return true; }
    if(m_hide .processEventParent(event, valid, m)){ return true; }
    if(m_show .processEventParent(event, valid, m)){ return true; }

    switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_ESCAPE:
                        {
                            setShow(false);
                            setFocus(false);
                            return true;
                        }
                    default:
                        {
                            return consumeFocus(false);
                        }
                }
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                if((event.motion.state & SDL_BUTTON_LMASK) && (m.in(to_d(event.motion.x), to_d(event.motion.y)) || focus())){
                    if(const auto par = parent()){
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), par->roi());
                    }
                    else{
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), Widget::makeROI(0, 0, g_sdlDevice->getWindowLogicalSize()));
                    }
                    return consumeFocus(true);
                }
                return consumeFocus(false);
            }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                return consumeFocus(true);
            }
        default:
            {
                return consumeFocus(false);
            }
    }
}
