#include "mathf.hpp"
#include "jobf.hpp"
#include "client.hpp"
#include "fflerror.hpp"
#include "sdldevice.hpp"
#include "progusedb.hpp"
#include "bgmusicdb.hpp"
#include "soundeffectdb.hpp"
#include "pngtexoffdb.hpp"
#include "imeboard.hpp"
#include "clientargparser.hpp"
#include "processcreatechar.hpp"

extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern IMEBoard *g_imeBoard;
extern BGMusicDB *g_bgmDB;
extern SoundEffectDB *g_seffDB;
extern ProgUseDB *g_progUseDB;
extern PNGTexOffDB *g_selectCharDB;
extern ClientArgParser *g_clientArgParser;

ProcessCreateChar::ProcessCreateChar()
    : Process()
    , m_warrior{{.x = 339, .y = 539, .texAniOpt = 0X0D000030, .onTrigger = [this](Widget *, int){ m_job = JOB_WARRIOR; }}}
    , m_wizard {{.x = 381, .y = 539, .texAniOpt = 0X0D000040, .onTrigger = [this](Widget *, int){ m_job = JOB_WIZARD ; }}}
    , m_taoist {{.x = 424, .y = 539, .texAniOpt = 0X0D000050, .onTrigger = [this](Widget *, int){ m_job = JOB_TAOIST ; }}}
    , m_submit {{.x = 512, .y = 549, .texAniOpt = 0X0D000010, .onTrigger = [this](Widget *, int){ onSubmit();          }}}
    , m_exit   {{.x = 554, .y = 549, .texAniOpt = 0X0D000020, .onTrigger = [this](Widget *, int){ onExit  ();          }}}

    , m_nameBox
      {{
          .x = 355,
          .y = 520,

          .w = 85,
          .h = 15,

          .align = DIR_NONE,
          .enableIME = IME_EMBEDED,
          .font
          {
              .id = 1,
              .size = 12,
          },

          .onCR = [this]
          {
              onSubmit();
          },
      }}

    , m_notifyBoard
      {{
          .dir = DIR_UPLEFT,
          .x = 0,
          .y = 0,
          .width = 0,
          .font
          {
              .id = 1,
              .size = 15,
              .color = colorf::YELLOW + colorf::A_SHF(255),
          },
          .showTime = 5000,
          .entryLimit = 10,
          .align = ItemAlign::CENTER,
      }}
{
    g_sdlDevice->playBGM(g_bgmDB->retrieve(0X00040001));
    g_imeBoard->dropFocus();
}

ProcessCreateChar::~ProcessCreateChar()
{
    g_sdlDevice->stopBGM();
    g_sdlDevice->stopSoundEffect();
}

void ProcessCreateChar::update(double fUpdateTime)
{
    m_aniTime += fUpdateTime;
    m_notifyBoard.update(fUpdateTime);
    g_imeBoard->update(fUpdateTime);

    if(const uint32_t frameCount = charFrameCount(m_job, m_activeGender); frameCount > 0){
        if(const auto currAbsFrame = absFrame(); ((currAbsFrame % frameCount) == 0) && (m_lastStartAbsFrame != currAbsFrame)){
            playMagicSoundEffect();
            m_lastStartAbsFrame = currAbsFrame;
        }
    }
}

void ProcessCreateChar::draw() const
{
    SDLDeviceHelper::RenderNewFrame newFrame;
    const auto [offX, offY] = centerOffset();

    if(auto texPtr = g_progUseDB->retrieve(0X0D000000)){
        g_sdlDevice->drawTexture(texPtr, offX, offY);
    }

    drawChar( true, offX + 193, offY + 215);
    drawChar(false, offX + 495, offY + 220);

    if(auto texPtr = g_progUseDB->retrieve(0X0D000002)){
        SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::RGBA(255, 255, 255, 150));
        g_sdlDevice->drawTexture(texPtr, offX + 268, offY + 555);
    }

    g_sdlDevice->fillRectangle(colorf::RGBA(  0,   0,   0, 255), offX + 355, offY + 520, 90, 15);
    m_nameBox.drawRoot({.x = offX, .y = offY});
    g_sdlDevice->drawRectangle(colorf::RGBA(231, 231, 189, 100), offX + 355, offY + 520, 90, 15);

    if(auto texPtr = g_progUseDB->retrieve(0X0D000001)){
        g_sdlDevice->drawTexture(texPtr, offX + 320, offY + 500);
    }

    m_warrior.drawRoot({.x = offX, .y = offY});
    m_wizard .drawRoot({.x = offX, .y = offY});
    m_taoist .drawRoot({.x = offX, .y = offY});

    m_submit.drawRoot({.x = offX, .y = offY});
    m_exit  .drawRoot({.x = offX, .y = offY});

    g_imeBoard->drawRoot({});

    const int notifX = offX + (800 - m_notifyBoard.w()) / 2;
    const int notifY = offY + (600 - m_notifyBoard. h()) / 2;
    const int margin = 15;

    if(!m_notifyBoard.empty()){
        g_sdlDevice->fillRectangle(colorf::RGBA(0, 0,   0, 128), notifX - margin, notifY - margin, m_notifyBoard.w() + margin * 2, m_notifyBoard.h() + margin * 2, 8);
        g_sdlDevice->drawRectangle(colorf::RGBA(0, 0, 255, 128), notifX - margin, notifY - margin, m_notifyBoard.w() + margin * 2, m_notifyBoard.h() + margin * 2, 8);
    }
    m_notifyBoard.draw({.dir=DIR_UPLEFT, .x=notifX, .y=notifY});
}

void ProcessCreateChar::processEvent(const SDL_Event &event)
{
    bool tookEvent = false;
    const auto [offX, offY] = centerOffset();

    tookEvent |= g_imeBoard->processEventRoot(event, !tookEvent, {});
    tookEvent |= m_warrior  .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_wizard   .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_taoist   .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_submit   .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_exit     .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});
    tookEvent |= m_nameBox  .processEventRoot(event, !tookEvent, {.x = offX, .y = offY});

    if(!tookEvent){
        switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_TAB:
                        {
                            m_nameBox.setFocus(true);
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                {
                    const auto [px, py] = g_sdlDevice->getMousePLoc();
                    if(mathf::pointInRectangle(px, py, offX + 200, offY + 290, 90, 260)){
                        m_activeGender = true;
                    }
                    else if(mathf::pointInRectangle(px, py, offX + 510, offY + 310, 90, 260)){
                        m_activeGender = false;
                    }

                    m_aniTime = 0.0;
                    m_lastStartAbsFrame = UINT32_MAX; // force playing sound effect when switching chars
                    break;
                }
            default:
                {
                    break;
                }
        }
    }
}

uint32_t ProcessCreateChar::charFrameCount(int job, bool gender)
{
    fflassert(jobf::jobValid(job), job);

    const static std::map<std::tuple<int, bool, int>, uint32_t> s_frameCount
    {
        #include "selectcharframecount.inc"
    };

    if(auto p = s_frameCount.find({jobf::firstJob(job), gender, 4}); p != s_frameCount.end()){
        return p->second;
    }
    return 0;
}

uint32_t ProcessCreateChar::charGfxBaseID(int job)
{
    fflassert(jobf::jobValid(job), job);
    const auto jobIndexList = jobf::jobGfxIndex(jobf::firstJob(job));

    // human gfxID with direction 0, job as id
    // shadow and magic overlay are in the shadow and layer bits of PNGTexOffDB::humanKey()

    return 0
        + (to_u32(jobIndexList.front()) << 9)
        + (to_u32(4                   ) << 3);
}

void ProcessCreateChar::onSubmit()
{
    CMCreateChar cmCC;
    std::memset(&cmCC, 0, sizeof(cmCC));
    const auto nameStr = m_nameBox.getRawString();

    if(nameStr.empty() || nameStr.size() >= cmCC.name.capacity()){
        m_notifyBoard.addMessage(u8"无效的角色名");
    }
    else{
        cmCC.name.assign(nameStr);
        cmCC.job = m_job;
        cmCC.gender = m_activeGender;
        g_client->send({CM_CREATECHAR, cmCC});
        m_notifyBoard.addMessage(u8"提交中");
    }
}

void ProcessCreateChar::onExit()
{
    g_client->requestProcess(PROCESSID_SELECTCHAR);
}

void ProcessCreateChar::setGUIActive(bool active)
{
    m_warrior.setActive(active);
    m_wizard .setActive(active);
    m_taoist .setActive(active);
    m_submit .setActive(active);
    m_exit   .setActive(active);
    m_nameBox.setActive(active);
}

void ProcessCreateChar::drawChar(bool gender, int drawX, int drawY) const
{
    const uint32_t frameCount = charFrameCount(m_job, gender);
    if(frameCount <= 0){
        return;
    }

    const bool active = (gender == m_activeGender);
    const uint32_t gfxID = charGfxBaseID(m_job);
    const int gfxFrame = active ? to_d(absFrame() % frameCount) : 0;

    // TODO hack code
    // seems for female warrior offset-y is mis-aligned
    if(gender == false && m_job == JOB_WARRIOR){
        drawY += 40;
    }

    const auto fnDrawTexture = [drawX, drawY, active, gfxFrame](uint32_t key, bool alpha = false) -> bool
    {
        if(const auto [texPtr, dx, dy] = g_selectCharDB->retrieve(key, gfxFrame); texPtr){
            const auto modColor = [active, alpha]() -> uint32_t
            {
                if(active){
                    return colorf::RGBA(255, 255, 255, alpha ? 150 : 255);
                }
                else{
                    return colorf::RGBA(128, 128, 128, alpha ? 150 : 255);
                }
            }();

            SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, modColor);
            g_sdlDevice->drawTexture(texPtr, drawX + dx, drawY + dy);
            return true;
        }
        return false;
    };

    if(fnDrawTexture(PNGTexOffDB::humanKey(gfxID, gender))){
        fnDrawTexture(PNGTexOffDB::humanKey(gfxID, gender, true), true);
        fnDrawTexture(PNGTexOffDB::humanKey(gfxID, gender));
        fnDrawTexture(PNGTexOffDB::humanKey(gfxID, gender, false, 1));
    }
}

void ProcessCreateChar::playMagicSoundEffect()
{
    fflassert(jobf::jobValid(m_job), m_job);

    const int offGender = to_d(m_activeGender);
    const int offJob = jobf::jobGfxIndex(jobf::firstJob(m_job)).front();

    const uint32_t seffID = UINT32_C(0X00010000) // base
        | (to_u32(offGender) << 4)               //
        | (to_u32(offJob   ) << 8)               //
        | (to_u32(0        ) << 0);              // 0 for create, 1 for select

    g_sdlDevice->playSoundEffect(g_seffDB->retrieve(seffID));
}
