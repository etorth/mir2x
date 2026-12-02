#include <cstring>
#include <iostream>
#include <algorithm>

#include "log.hpp"
#include "utf8f.hpp"
#include "client.hpp"
#include "message.hpp"
#include "progusedb.hpp"
#include "bgmusicdb.hpp"
#include "sdldevice.hpp"
#include "buildconfig.hpp"
#include "messagestackboard.hpp"
#include "processlogin.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;
extern BGMusicDB *g_bgmDB;
extern ClientArgParser *g_clientArgParser;

ProcessLogin::ProcessLogin()
	: Process()
        , m_canvas
          {{
              .w = 800,
              .h = 600,
          }}

	, m_button1{{.x = 150, .y = 482, .texAniOpt = 0X00000005, .onTrigger = [this](Widget *, int){ doCreateAccount (); }, .parent{&m_canvas}}}
	, m_button2{{.x = 352, .y = 482, .texAniOpt = 0X00000008, .onTrigger = [this](Widget *, int){ doChangePassword(); }, .parent{&m_canvas}}}
	, m_button3{{.x = 554, .y = 482, .texAniOpt = 0X0000000B, .onTrigger = [this](Widget *, int){ doExit ();          }, .parent{&m_canvas}}}
        , m_button4{{.x = 600, .y = 536, .texAniOpt = 0X0000000E, .onTrigger = [this](Widget *, int){ doLogin();          }, .parent{&m_canvas}}}

	, m_idBox
          {{
              .x = 159,
              .y = 540,

              .w = 146,
              .h =  18,

              .font
              {
                  .id = 2,
                  .size = 18,
              },

              .cursor
              {
                  .align = DIR_LEFT,
              },

              .onTab = [this]
              {
                  m_passwordBox.setFocus(true);
                  m_idBox      .setFocus(false);
              },

              .onCR = [this]
              {
                  doLogin();
              },

              .parent{&m_canvas},
          }}

	, m_passwordBox
          {{
              .x = 409,
              .y = 540,

              .w = 146,
              .h =  18,

              .font
              {
                  .id = 2,
                  .size = 18,
              },

              .cursor
              {
                  .align = DIR_LEFT,
              },

              .onTab = [this]
              {
                  m_idBox      .setFocus(true);
                  m_passwordBox.setFocus(false);
              },

              .onCR = [this]
              {
                  doLogin();
              },

              .codeXfer = [maskCode = utf8f::str2code("*")](uint32_t)
              {
                  return maskCode;
              },

              .parent{&m_canvas},
          }}

    , m_buildSignature
      {{
          .textFunc = [](const Widget *)
          {
              return str_printf("编译版本号:%s", getBuildSignature());
          },

          .font
          {
              .id = 1,
              .size = 14,
              .color = colorf::YELLOW_A255,
          },

          .parent{&m_canvas},
      }}

    , m_notifyBoardBg
      {{
          .drawFunc = [](const Widget *self, int drawDstX, int drawDstY)
          {
              g_sdlDevice->fillRectangle(colorf::RGBA(0, 0,   0, 128), drawDstX, drawDstY, self->w(), self->h(), 8);
              g_sdlDevice->drawRectangle(colorf::RGBA(0, 0, 255, 128), drawDstX, drawDstY, self->w(), self->h(), 8);
          },

          .parent{&m_canvas},
      }}

    , m_notifyBoard
      {{
          .dir = DIR_NONE,
          .x = [this]{ return m_canvas.w() / 2; },
          .y = [this]{ return m_canvas.h() / 2; },
          .width = 0,
          .font
          {
              .id = 1,
              .size = 15,
              .color = colorf::YELLOW_A255,
          },
          .showTime = 5000,
          .entryLimit = 10,
          .align = ItemAlign::CENTER,
          .parent{&m_canvas},
      }}
{
    m_notifyBoard  .setShow([this]{ return !m_notifyBoard.empty(); });
    m_notifyBoardBg.setShow([this]{ return !m_notifyBoard.empty(); });

    m_notifyBoardBg.moveAt(DIR_UPLEFT, [this]{ return m_notifyBoard.dx() - 10; }, [this]{ return m_notifyBoard.dy() - 10; });
    m_notifyBoardBg.setSize(           [this]{ return m_notifyBoard. w() + 20; }, [this]{ return m_notifyBoard. h() + 20; });

    g_sdlDevice->playBGM(g_bgmDB->retrieve(0X00040007));
    if(g_clientArgParser->autoLogin.has_value()){
        sendLogin(g_clientArgParser->autoLogin.value().first, g_clientArgParser->autoLogin.value().second);
    }
}

void ProcessLogin::update(double fUpdateTime)
{
    m_canvas.update(fUpdateTime);
}

void ProcessLogin::draw() const
{
    SDLDeviceHelper::RenderNewFrame newFrame;
    const auto [offX, offY] = centerOffset();

    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X00000003), offX +   0, offY +  75);
    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X00000004), offX +   0, offY + 465);
    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X00000011), offX + 103, offY + 536);

    m_canvas.drawRoot({.x = offX, .y = offY});
}

void ProcessLogin::processEvent(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_TAB:
                        {
                            if(true
                                    && !m_idBox      .focus()
                                    && !m_passwordBox.focus()){

                                m_idBox      .setFocus(true);
                                m_passwordBox.setFocus(false);
                                return;
                            }
                        }
                    default:
                        {
                            break;
                        }
                }
            }
        default:
            {
                break;
            }
    }

    const auto [offX, offY] = centerOffset();
    m_canvas.processEventRoot(event, true, {.x = offX, .y = offY});
}

void ProcessLogin::doLogin()
{
    const auto idStr  = m_idBox.getRawString();
    const auto pwdStr = m_passwordBox.getRawString();

    if(idStr.empty() || pwdStr.empty()){
        m_notifyBoard.addMessage(u8"无效的账号或密码");
    }
    else{
        // don't check id/password by idstf functions
        // this allows some test account like: (test, 123456)
        // but when creating account, changing password we need to be extremely careful

        sendLogin(idStr, pwdStr);
    }
}

void ProcessLogin::doCreateAccount()
{
    g_client->requestProcess(PROCESSID_CREATEACCOUNT);
}

void ProcessLogin::doChangePassword()
{
    g_client->requestProcess(PROCESSID_CHANGEPASSWORD);
}

void ProcessLogin::doExit()
{
    // don't call std::exit(0) directly
    // returning from the main loop lets android finish the activity
    g_client->requestProcess(PROCESSID_EXIT);
}

void ProcessLogin::sendLogin(const std::string &id, const std::string &password)
{
    CMLogin cmL;
    std::memset(&cmL, 0, sizeof(cmL));

    cmL.id.assign(id);
    cmL.password.assign(password);
    g_client->send({CM_LOGIN, cmL});
}
