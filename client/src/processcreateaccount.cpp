#include <regex>
#include <cstring>
#include <algorithm>

#include "log.hpp"
#include "xmlf.hpp"
#include "utf8f.hpp"
#include "idstrf.hpp"
#include "client.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "processcreateaccount.hpp"

extern Client *g_client;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;

ProcessCreateAccount::ProcessCreateAccount()
    : Process()
    , m_LBID        {{.label = u8"账号"    , .font{.size = 15}}}
    , m_LBPwd       {{.label = u8"密码"    , .font{.size = 15}}}
    , m_LBPwdConfirm{{.label = u8"确认密码", .font{.size = 15}}}
    , m_boxID
      {{
          .dir = DIR_LEFT,

          .x = m_x + 129 + 6, // offset + start of box in gfx + offset for input char
          .y = m_y +  85,

          .w = 186,
          .h =  28,

          .font
          {
              .id = 2,
              .size = 15,
          },

          .cursor
          {
              .align = DIR_LEFT,
          },

          .onTab = [this]
          {
              m_boxID        .setFocus(false);
              m_boxPwd       .setFocus(true );
              m_boxPwdConfirm.setFocus(false);
          },

          .onCR = [this]
          {
              doPostAccount();
          },
      }}

    , m_boxPwd
      {{
          .dir = DIR_LEFT,

          .x = m_x + 129 + 6,
          .y = m_y + 143,

          .w = 186,
          .h =  28,

          .font
          {
              .id = 2,
              .size = 15,
          },

          .cursor
          {
              .align = DIR_LEFT,
          },

          .onTab = [this]
          {
              m_boxID        .setFocus(false);
              m_boxPwd       .setFocus(false);
              m_boxPwdConfirm.setFocus(true );
          },

          .onCR = [this]
          {
              doPostAccount();
          },

          .codeXfer = [maskCode = utf8f::str2code("*")](uint32_t)
          {
              return maskCode;
          },
      }}

    , m_boxPwdConfirm
      {{
          .dir = DIR_LEFT,

          .x = m_x + 129 + 6,
          .y = m_y + 198,

          .w = 186,
          .h =  28,

          .font
          {
              .id = 2,
              .size = 15,
          },

          .cursor
          {
              .align = DIR_LEFT,
          },

          .onTab = [this]
          {
              m_boxID        .setFocus(true );
              m_boxPwd       .setFocus(false);
              m_boxPwdConfirm.setFocus(false);
          },

          .onCR = [this]
          {
              doPostAccount();
          },

          .codeXfer = [maskCode = utf8f::str2code("*")](uint32_t)
          {
              return maskCode;
          },
      }}

    , m_LBCheckID        {{.font{.id = 0, .size = 15, .color = colorf::RGBA(0xFF, 0X00, 0X00, 0XFF)}}}
    , m_LBCheckPwd       {{.font{.id = 0, .size = 15, .color = colorf::RGBA(0xFF, 0X00, 0X00, 0XFF)}}}
    , m_LBCheckPwdConfirm{{.font{.id = 0, .size = 15, .color = colorf::RGBA(0xFF, 0X00, 0X00, 0XFF)}}}

    , m_submit
      {{
          .x = m_x + 189,
          .y = m_y + 233,

          .texAniOpt = 0X0800000B,

          .onTrigger = [this](Widget *, int)
          {
              doPostAccount();
          },

          .radioMode = true,
      }}

    , m_quit
      {{
          .x = m_x + 400,
          .y = m_y + 267,

          .texAniOpt = 0X0000001C,

          .onTrigger = [this](Widget *, int)
          {
              doExit();
          },

          .radioMode = true,
      }}

    , m_hintStr
      {{
          .dir = DIR_DOWN,
          .x = m_x + 222, // center of id box in gfx, box spans [129, 315]
          .y = m_y +  67, // id box in gfx starts at m_y + 71, leave 4 pixels gap

          .lineWidth = 270, // keep away from the corner decorations in gfx
          .font
          {
              .color = colorf::YELLOW_A255,
          },

          .lineAlign = LALIGN_CENTER,
      }}

    , m_infoStr
      {{
          .dir = DIR_DOWNLEFT,
          .x = m_x + 129, // left of id box in gfx
          .y = m_y +  67, // id box in gfx starts at m_y + 71, leave 4 pixels gap

          .font
          {
              .id = 1,
              .size = 15,
              .color = colorf::YELLOW_A255,
          },
      }}
{
    m_boxID.setFocus(true);
    m_boxPwd.setFocus(false);
    m_boxPwdConfirm.setFocus(false);
}

void ProcessCreateAccount::update(double fUpdateTime)
{
    m_boxID        .update(fUpdateTime);
    m_boxPwd       .update(fUpdateTime);
    m_boxPwdConfirm.update(fUpdateTime);
}

void ProcessCreateAccount::draw() const
{
    const SDLDeviceHelper::RenderNewFrame newFrame;
    const auto [offX, offY] = centerOffset();

    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X00000003), offX, offY + 75);
    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X00000004), offX, offY + 75, 0, 0, 800, 450);

    m_boxID        .drawRoot({.x = offX, .y = offY});
    m_boxPwd       .drawRoot({.x = offX, .y = offY});
    m_boxPwdConfirm.drawRoot({.x = offX, .y = offY});

    g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X0A000000), offX + m_x, offY + m_y);

    const auto fnDrawInput = [](int x, int y, int dx, auto &title, auto &check)
    {
        //           (x, y)
        // +-------+  +-------------+  +-------+
        // |       |  |             |  |       |
        // | title |  x anhong      |  | check |
        // |       |  |             |  |       |
        // +-------+  +-------------+  +-------+
        //      -->|  |<--  186  -->|  |<--
        //          dx               dx

        title.draw({.dir=DIR_RIGHT, .x{x - dx      }, .y=y});
        check.draw({.dir=DIR_LEFT , .x{x + dx + 186}, .y=y});
    };

    fnDrawInput(offX + m_x + 129, offY + m_y +  85, 10, m_LBID        , m_LBCheckID        );
    fnDrawInput(offX + m_x + 129, offY + m_y + 143, 10, m_LBPwd       , m_LBCheckPwd       );
    fnDrawInput(offX + m_x + 129, offY + m_y + 198, 10, m_LBPwdConfirm, m_LBCheckPwdConfirm);

    m_submit.drawRoot({.x = offX, .y = offY});
    m_quit  .drawRoot({.x = offX, .y = offY});

    if(hasInfo()){
        g_sdlDevice->fillRectangle(colorf::BLUE + colorf::A_SHF(32), offX, offY + 75, 800, 450);
        m_infoStr.drawRoot({.x = offX, .y = offY});
    }
    else{
        m_hintStr.drawRoot({.x = offX, .y = offY});
    }
}

void ProcessCreateAccount::processEvent(const SDL_Event &event)
{
    const auto [offX, offY] = centerOffset();
    if(m_quit.processEventRoot(event, true, {.x = offX, .y = offY})){
        return;
    }

    if(hasInfo()){
        SDL_FlushEvent(SDL_EVENT_KEY_DOWN);
        return;
    }

    if(m_submit.processEventRoot(event, true, {.x = offX, .y = offY})){
        localCheck(); // submit may clear input boxes
        return;
    }

    switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_TAB:
                        {
                            Widget * boxPtrList[]
                            {
                                &m_boxID,
                                &m_boxPwd,
                                &m_boxPwdConfirm,
                            };

                            for(size_t i = 0; i < std::extent_v<decltype(boxPtrList)>; ++i){
                                if(boxPtrList[i]->focus()){
                                    for(size_t j = 0; j < std::extent_v<decltype(boxPtrList)>; ++j){
                                        boxPtrList[j]->setFocus(j == ((i + 1) % std::extent_v<decltype(boxPtrList)>));
                                    }
                                    break;
                                }
                            }
                            return;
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

    // widget idbox and pwdbox are not independent from each other
    // tab in one box will grant focus to another

    m_boxID        .processEventRoot(event, true, {.x = offX, .y = offY});
    m_boxPwd       .processEventRoot(event, true, {.x = offX, .y = offY});
    m_boxPwdConfirm.processEventRoot(event, true, {.x = offX, .y = offY});

    localCheck();
}

void ProcessCreateAccount::doExit()
{
    g_client->requestProcess(PROCESSID_LOGIN);
}

void ProcessCreateAccount::doPostAccount()
{
    const auto idStr = m_boxID.getRawString();
    const auto pwdStr = m_boxPwd.getRawString();
    const auto pwdConfirmStr = m_boxPwdConfirm.getRawString();

    if(!idstrf::isEmail(idStr)){
        setInfoStr(u8"无效账号", 2);
        clearInput();
        return;
    }

    if(!idstrf::isPassword(pwdStr)){
        setInfoStr(u8"无效密码", 2);
        m_boxPwd.clear();
        m_boxPwdConfirm.clear();
        return;
    }

    if(pwdStr != pwdConfirmStr){
        setInfoStr(u8"两次密码输入不一致", 2);
        m_boxPwd.clear();
        m_boxPwdConfirm.clear();
        return;
    }

    setInfoStr(u8"提交中");

    CMCreateAccount cmCA;
    std::memset(&cmCA, 0, sizeof(cmCA));

    cmCA.id.assign(idStr);
    cmCA.password.assign(pwdStr);
    g_client->send({CM_CREATEACCOUNT, cmCA});
}

void ProcessCreateAccount::localCheck()
{
    const auto idStr = m_boxID.getRawString();
    const auto pwdStr = m_boxPwd.getRawString();
    const auto pwdConfirmStr = m_boxPwdConfirm.getRawString();

    const auto fnCheckInput = [](const std::string &s, auto &check, bool good)
    {
        if(s.empty()){
            check.setText(u8"");
        }
        else if(good){
            check.loadXML(to_cstr(str_printf(u8"<par><t color=\"green\">√</t></par>").c_str()));
        }
        else{
            check.loadXML(to_cstr(str_printf(u8"<par><t color=\"red\">×</t></par>").c_str()));
        }
    };

    const bool         idGood = idstrf::isEmail(idStr);
    const bool        pwdGood = idstrf::isPassword(pwdStr);
    const bool pwdConfirmGood = idstrf::isPassword(pwdConfirmStr) && (pwdStr == pwdConfirmStr);

    fnCheckInput(idStr        , m_LBCheckID        ,         idGood);
    fnCheckInput(pwdStr       , m_LBCheckPwd       ,        pwdGood);
    fnCheckInput(pwdConfirmStr, m_LBCheckPwdConfirm, pwdConfirmGood);

    const char8_t *hint = nullptr;

    if     (!idStr        .empty() &&         !idGood) hint = idstrf::idHint;
    else if(!pwdStr       .empty() &&        !pwdGood) hint = idstrf::passwordHint;
    else if(!pwdConfirmStr.empty() && !pwdConfirmGood) hint = u8"两次密码输入不一致";

    if(hint){
        m_hintStr.loadXML(("<layout>" + xmlf::toParString("%s", to_cstr(hint)) + "</layout>").c_str());
    }
    else{
        m_hintStr.clear();
    }
}

void ProcessCreateAccount::clearInput()
{
    m_boxID.clear();
    m_boxPwd.clear();
    m_boxPwdConfirm.clear();
}

bool ProcessCreateAccount::hasInfo() const
{
    if(m_infoStr.empty()){
        return false;
    }

    if(m_infoStrSec == 0){
        return true;
    }
    return m_infoStrTimer.diff_sec() < m_infoStrSec;
}

void ProcessCreateAccount::setInfoStr(const char8_t *s)
{
    m_infoStr.setText(str_haschar(s) ? s : u8"");
    m_infoStrSec = 0;
}

void ProcessCreateAccount::setInfoStr(const char8_t *s, uint32_t sec)
{
    m_infoStr.setText(str_haschar(s) ? s : u8"");
    m_infoStrSec = sec;
    m_infoStrTimer.reset();
}
