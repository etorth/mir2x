#include "log.hpp"
#include "jobf.hpp"
#include "pathf.hpp"
#include "client.hpp"
#include "progusedb.hpp"
#include "bgmusicdb.hpp"
#include "soundeffectdb.hpp"
#include "pngtexoffdb.hpp"
#include "sdldevice.hpp"
#include "layoutboard.hpp"
#include "processselectchar.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern BGMusicDB *g_bgmDB;
extern SoundEffectDB *g_seffDB;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;
extern PNGTexOffDB *g_selectCharDB;

ProcessSelectChar::ProcessSelectChar()
    : Process()
    , m_canvas
      {{
          .w = 800,
          .h = 600,
      }}

    , m_start {{ .x = 335, .y =  75, .texAniOpt = 0X0C000030, .onTrigger = [this](Widget *, int){ onStart (); }, .parent{&m_canvas}}}
    , m_create{{ .x = 565, .y = 130, .texAniOpt = 0X0C000010, .onTrigger = [this](Widget *, int){ onCreate(); }, .parent{&m_canvas}}}
    , m_delete{{ .x = 110, .y = 305, .texAniOpt = 0X0C000020, .onTrigger = [this](Widget *, int){ onDelete(); }, .parent{&m_canvas}}}
    , m_exit  {{ .x =  45, .y = 544, .texAniOpt = 0X0C000040, .onTrigger = [this](Widget *, int){ onExit  (); }, .parent{&m_canvas}}}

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
          .entryLimit = 1,
          .align = ItemAlign::CENTER,
          .parent{&m_canvas},
      }}

    , m_deleteInput
      {{
          .dir = DIR_NONE,

          .x = 400,
          .y = 300,

          .security = true,
      }}
{
    m_start .setActive([this]{ return  hasChar(); });
    m_create.setActive([this]{ return !hasChar(); });
    m_delete.setActive([this]{ return  hasChar(); });

    m_notifyBoard.addMessage(u8"正在下载游戏角色");

    g_client->send(CM_QUERYCHAR);
    g_sdlDevice->playBGM(g_bgmDB->retrieve(0X00040002));
}

ProcessSelectChar::~ProcessSelectChar()
{
    g_sdlDevice->stopBGM();
    g_sdlDevice->stopSoundEffect();
}

void ProcessSelectChar::update(double fUpdateTime)
{
    m_charAniTime += fUpdateTime;
    m_canvas.update(fUpdateTime);

    if(hasChar()){
        switchCharGfx();
    }
}

void ProcessSelectChar::draw() const
{
    SDLDeviceHelper::RenderNewFrame newFrame;
    const auto [offX, offY] = centerOffset();

    if(auto texPtr = g_progUseDB->retrieve(0X0C000000)){
        g_sdlDevice->drawTexture(texPtr, offX, offY);
    }

    m_canvas.drawRoot({.x = offX, .y = offY});

    if(hasChar()){
        drawChar();
        drawCharName();
    }

    if(m_deleteInput.show()){
        m_deleteInput.drawRoot({.x = offX, .y = offY});
    }
}

void ProcessSelectChar::processEvent(const SDL_Event &event)
{
    bool tookEvent = false;
    const auto [offX, offY] = centerOffset();

    tookEvent |= m_deleteInput.processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_canvas     .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});

    if(!tookEvent){
    }
}

void ProcessSelectChar::onStart()
{
    if(m_smChar.has_value()){
        if(m_smChar.value().name.empty()){
            m_notifyBoard.addMessage(u8"请先创建游戏角色");
        }
        else{
            g_client->send(CM_ONLINE);
        }
    }
    else{
        m_notifyBoard.addMessage(u8"正在下载游戏角色");
    }
}

void ProcessSelectChar::onCreate()
{
    if(m_smChar.has_value()){
        if(m_smChar.value().name.empty()){
            g_client->requestProcess(PROCESSID_CREATECHAR);
        }
        else{
            m_notifyBoard.addMessage(u8"一个账号只能创建一个游戏角色");
        }
    }
    else{
        m_notifyBoard.addMessage(u8"正在下载游戏角色");
    }
}

void ProcessSelectChar::onDelete()
{
    if(hasChar()){
        m_deleteInput.setShow(true);
        m_deleteInput.waitInput(
        {
            .layoutString = u8"<layout><par>删除的角色将无法还原，请谨慎操作。如果确定删除，请输入游戏密码，并点击YES。</par></layout>",
            .security = true,
            .onAccept = [this](std::u8string inputString)
            {
                CMDeleteChar cmDC;
                std::memset(&cmDC, 0, sizeof(cmDC));
                if(inputString.empty() || inputString.size() > SYS_PWDSIZE){
                    m_notifyBoard.addMessage(u8"无效的密码");
                }
                else{
                    cmDC.password.assign(inputString);
                    g_client->send({CM_DELETECHAR, cmDC});
                }
                m_deleteInput.setShow(false);
            },
            .validate = [](const std::string &currentInput, const std::string &newInput)
            {
                return currentInput.size() + newInput.size() <= SYS_PWDSIZE;
            },
        });
    }
    else{
        m_notifyBoard.addMessage(u8"此账号没有角色");
    }
}

void ProcessSelectChar::onExit()
{
    g_client->requestProcess(PROCESSID_SELECTCHAR);
}

void ProcessSelectChar::drawCharName() const
{
    if(m_smChar.has_value() && !m_smChar.value().name.empty()){
        const auto exp = m_smChar.value().exp;
        const auto name = m_smChar.value().name.to_str();

        fflassert(str_haschar(name));

        std::u8string xmlStr;
        xmlStr += str_printf(u8R"###( <layout> )###""\n");
        xmlStr += str_printf(u8R"###(     <par color='RGB(237,226,200)'>角色：%s</par> )###""\n", to_cstr(name));
        xmlStr += str_printf(u8R"###(     <par color='RGB(175,196,175)'>等级：%d</par> )###""\n", to_d(std::get<0>(SYS_LEVEL(exp))));
        for(const auto jobStr: jobf::jobName(m_smChar.value().job)){
            xmlStr += str_printf(u8R"###( <par color='RGB(231,231,189)'>职业：%s</par> )###""\n", to_cstr(jobStr));
        }
        xmlStr += str_printf(u8R"###( </layout> )###""\n");

        const LayoutBoard charBoard
        {{
            .lineWidth = 200,
            .initXML = to_cstr(xmlStr),
            .font
            {
                .id = 1,
                .size = 15,
            },
        }};

        const auto [offX, offY] = centerOffset();
        const int drawBoardX = offX + 120;
        const int drawBoardY = offY + 260 - charBoard.h();
        const int drawBoardW = charBoard.px() + charBoard.pw(); // w() is the whole line width
        const int drawBoardMargin = 15;

        g_sdlDevice->fillRectangle(colorf::RGBA(  0,   0,   0, 128), drawBoardX - drawBoardMargin, drawBoardY - drawBoardMargin, drawBoardW + drawBoardMargin * 2, charBoard.h() + drawBoardMargin * 2, 5);
        g_sdlDevice->drawRectangle(colorf::RGBA(231, 231, 189, 128), drawBoardX - drawBoardMargin, drawBoardY - drawBoardMargin, drawBoardW + drawBoardMargin * 2, charBoard.h() + drawBoardMargin * 2, 5);
        charBoard.draw({.x=drawBoardX, .y=drawBoardY});
    }
}

uint32_t ProcessSelectChar::charFrameCount() const
{
    if(m_smChar.has_value() && !m_smChar.value().name.empty()){
        const bool gender = m_smChar.value().gender;
        const int firstJob = jobf::firstJob(m_smChar.value().job);

        fflassert(jobf::jobValid(firstJob), firstJob);
        fflassert(m_charAni >= 0);
        fflassert(m_charAni <  4);

        // motion:
        // 0 : stand, inactive
        // 1 : on select
        // 2 : stand, active
        // 3 : on deselect
        // 4 : on create char in ProcessCreateChar, not used here

        // (job, gender, motion) -> frameCount
        const static std::map<std::tuple<int, bool, int>, uint32_t> s_frameCount
        {
            #include "selectcharframecount.inc"
        };

        if(auto p = s_frameCount.find({firstJob, gender, m_charAni}); p != s_frameCount.end()){
            return p->second;
        }
    }
    return 0;
}

std::optional<uint32_t> ProcessSelectChar::charGfxBaseID() const
{
    if(m_smChar.has_value() && !m_smChar.value().name.empty()){
        const auto jobIndexList = jobf::jobGfxIndex(m_smChar.value().job);

        fflassert(!jobIndexList.empty());
        fflassert(m_charAni >= 0);
        fflassert(m_charAni <  4);

        // human gfxID with direction 0, job as id
        // shadow and magic overlay are in the shadow and layer bits of PNGTexOffDB::humanKey()

        return 0
            + (to_u32(jobIndexList.front()) << 9)
            + (to_u32(m_charAni          ) << 3);
    }
    return {};
}

void ProcessSelectChar::drawChar() const
{
    if(m_smChar.has_value() && !m_smChar.value().name.empty()){
        const auto frameCount = charFrameCount();
        if(frameCount <= 0){
            return;
        }

        const auto gfxIDOpt = charGfxBaseID();
        if(!gfxIDOpt.has_value()){
            return;
        }

        const bool gender = m_smChar.value().gender;
        const int gfxFrame = absFrame() % frameCount;

        const auto [offX, offY] = centerOffset();
        const auto fnDrawTexture = [gfxFrame, drawX = offX + 430, drawY = offY + 300](uint32_t key, bool alpha = false) -> bool
        {
            if(const auto [texPtr, dx, dy] = g_selectCharDB->retrieve(key, gfxFrame); texPtr){
                SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::WHITE + colorf::A_SHF(alpha ? 150 : 255));
                g_sdlDevice->drawTexture(texPtr, drawX + dx, drawY + dy);
                return true;
            }
            return false;
        };

        if(fnDrawTexture(PNGTexOffDB::humanKey(gfxIDOpt.value(), gender))){
            fnDrawTexture(PNGTexOffDB::humanKey(gfxIDOpt.value(), gender, true), true);
            fnDrawTexture(PNGTexOffDB::humanKey(gfxIDOpt.value(), gender));
            fnDrawTexture(PNGTexOffDB::humanKey(gfxIDOpt.value(), gender, false, 1));
        }
    }
}

void ProcessSelectChar::switchCharGfx()
{
    // switch the char animation to show all gfx
    // since for mir2x I only allow 1 char per account, so there is no select/deselect

    if(!hasChar()){
        return;
    }

    const auto frameCount = charFrameCount();
    if(frameCount <= 0){
        return;
    }

    const auto absFrameIndex = absFrame();
    if(absFrameIndex % frameCount){
        return;
    }

    // can switch now
    // but if current frame already did, we skip

    if(m_charAniSwitchFrame == absFrameIndex){
        return;
    }

    m_charAniSwitchFrame = absFrameIndex;
    switch(m_charAni){
        case 0:
            {
                if(mathf::randbool()){
                    m_charAni = 1;
                }
                break;
            }
        case 1:
            {
                m_charAni = 2;
                break;
            }
        case 2:
            {
                if(mathf::randbool()){
                    m_charAni = 3;
                }
                break;
            }
        case 3:
            {
                m_charAni = 0;
                break;
            }
        default:
            {
                throw fflreach();
            }
    }

    if(m_charAni == 1){
        const int offGender = to_d(m_smChar.value().gender);
        const auto jobIndexList = jobf::jobGfxIndex(m_smChar.value().job);

        fflassert(!jobIndexList.empty());
        const int offJob = jobIndexList.front();

        const uint32_t seffID = UINT32_C(0X00010000) // base
            | (to_u32(offGender) << 4)               //
            | (to_u32(offJob   ) << 8)               //
            | (to_u32(1        ) << 0);              // 0 for create, 1 for select
        g_sdlDevice->playSoundEffect(g_seffDB->retrieve(seffID));
    }
}
