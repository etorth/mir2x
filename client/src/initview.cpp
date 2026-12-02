#include <mutex>
#include <memory>
#include <chrono>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "log.hpp"
#include "strf.hpp"
#include "mathf.hpp"
#include "rawbuf.hpp"
#include "bevent.hpp"
#include "client.hpp"
#include "initview.hpp"
#include "fontexdb.hpp"
#include "pngtexdb.hpp"
#include "progusedb.hpp"
#include "mapbindb.hpp"
#include "threadpool.hpp"
#include "emojidb.hpp"
#include "magicdb.hpp"
#include "bgmusicdb.hpp"
#include "soundeffectdb.hpp"
#include "pngtexoffdb.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

extern EmojiDB       *g_emojiDB;
extern MagicDB       *g_magicDB;
extern BGMusicDB     *g_bgmDB;
extern SoundEffectDB *g_seffDB;

extern PNGTexDB *g_mapDB;
extern MapBinDB *g_mapBinDB;
extern FontexDB *g_fontexDB;
extern ProgUseDB *g_progUseDB;
extern PNGTexDB *g_itemDB;

extern PNGTexOffDB *g_heroDB;
extern PNGTexOffDB *g_hairDB;
extern PNGTexOffDB *g_equipDB;
extern PNGTexOffDB *g_weaponDB;
extern PNGTexOffDB *g_helmetDB;
extern PNGTexOffDB *g_monsterDB;
extern PNGTexOffDB *g_standNPCDB;
extern PNGTexOffDB *g_selectCharDB;

InitView::InitView(uint8_t fontSize)
    : m_fontSize(fontSize)
    , m_taskList
      {
          {1, [this](size_t weight){ loadDB(weight, g_progUseDB,    g_clientArgParser->resPath, "texture/proguse.zsdb"   ); }},
          {1, [this](size_t weight){ loadDB(weight, g_itemDB,       g_clientArgParser->resPath, "texture/item.zsdb"      ); }},
          {1, [this](size_t weight){ loadDB(weight, g_mapDB,        g_clientArgParser->resPath, "texture/map.zsdb"       ); }},
          {1, [this](size_t weight){ loadDB(weight, g_heroDB,       g_clientArgParser->resPath, "texture/hero.zsdb"      ); }},
          {1, [this](size_t weight){ loadDB(weight, g_hairDB,       g_clientArgParser->resPath, "texture/hair.zsdb"      ); }},
          {1, [this](size_t weight){ loadDB(weight, g_monsterDB,    g_clientArgParser->resPath, "texture/monster.zsdb"   ); }},
          {1, [this](size_t weight){ loadDB(weight, g_weaponDB,     g_clientArgParser->resPath, "texture/weapon.zsdb"    ); }},
          {1, [this](size_t weight){ loadDB(weight, g_helmetDB,     g_clientArgParser->resPath, "texture/helmet.zsdb"    ); }},
          {1, [this](size_t weight){ loadDB(weight, g_magicDB,      g_clientArgParser->resPath, "texture/magic.zsdb"     ); }},
          {1, [this](size_t weight){ loadDB(weight, g_equipDB,      g_clientArgParser->resPath, "texture/equip.zsdb"     ); }},
          {1, [this](size_t weight){ loadDB(weight, g_standNPCDB,   g_clientArgParser->resPath, "texture/npc.zsdb"       ); }},
          {1, [this](size_t weight){ loadDB(weight, g_selectCharDB, g_clientArgParser->resPath, "texture/selectchar.zsdb"); }},
          {1, [this](size_t weight){ loadDB(weight, g_fontexDB,     g_clientArgParser->resPath, "font/fontex.zsdb"       ); }},
          {1, [this](size_t weight){ loadDB(weight, g_mapBinDB,     g_clientArgParser->resPath, "map/mapbin.zsdb"        ); }},
          {1, [this](size_t weight){ loadDB(weight, g_emojiDB,      g_clientArgParser->resPath, "emoji/emoji.zsdb"       ); }},
          {1, [this](size_t weight){ loadDB(weight, g_bgmDB,        g_clientArgParser->resPath, "sound/bgm.zsdb"         ); }},
          {1, [this](size_t weight){ loadDB(weight, g_seffDB,       g_clientArgParser->resPath, "sound/seff.zsdb"        ); }},
      }
{
    constexpr uint8_t boardData []
    {
        #embed "ivboard.png"
    };

    constexpr uint8_t buttonData []
    {
        #embed "ivbutton.png"
    };

    g_sdlDevice->setupInitViewWindow(m_boardW, m_boardH);

    m_boardTexture  = g_sdlDevice->loadPNGTexture(std::data( boardData), std::size( boardData));
    m_buttonTexture = g_sdlDevice->loadPNGTexture(std::data(buttonData), std::size(buttonData));

    fflassert(m_boardTexture);
    fflassert(m_buttonTexture);

    m_taskPool = std::make_unique<threadPool>(threadPool::limitedThreadCount(m_taskList.size()));
    for(size_t i = 0; i < m_taskList.size(); ++i){
        m_taskPool->addTask(m_hasError, [i, this](int)
        {
            const auto &[weight, taskFunc] = m_taskList.at(i);
            taskFunc(weight);
        });
    }
}

InitView::~InitView()
{
    // join the loaders before touching m_logSink, they still add log entries while running
    if(m_taskPool){
        m_taskPool->finish();
    }

    for(auto &entry: m_logSink){
        if(entry.texture){
            SDL_DestroyTexture(entry.texture);
        }
    }

    if(m_boardTexture){
        SDL_DestroyTexture(m_boardTexture);
    }

    if(m_buttonTexture){
        SDL_DestroyTexture(m_buttonTexture);
    }
}

std::tuple<int, int> InitView::boardOffset() const
{
    // PC     : window is in the board size, offset is (0, 0)
    // android: fullscreen window, the board is in the window center
    const auto [viewW, viewH] = g_sdlDevice->getWindowLogicalSize();
    return {(viewW - m_boardW) / 2, (viewH - m_boardH) / 2};
}

bool InitView::inButton(float x, float y) const
{
    const auto [offX, offY] = boardOffset();
    return mathf::pointInRectangle(to_d(x), to_d(y), offX + m_buttonX, offY + m_buttonY, m_buttonW, m_buttonH);
}

void InitView::processEvent(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                if(inButton(event.button.x, event.button.y)){
                    if(m_buttonState == BEVENT_DOWN){
                        g_client->requestProcess(PROCESSID_EXIT);
                    }
                    else{
                        m_buttonState = BEVENT_ON;
                    }
                }
                else{
                    m_buttonState = BEVENT_OFF;
                }
                break;
            }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                switch(event.button.button){
                    case SDL_BUTTON_LEFT:
                        {
                            if(inButton(event.button.x, event.button.y)){
                                m_buttonState = BEVENT_DOWN;
                            }
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                if(inButton(event.motion.x, event.motion.y)){
                    m_buttonState = BEVENT_ON;
                }
                else{
                    m_buttonState = BEVENT_OFF;
                }
                break;
            }
        default:
            {
                break;
            }
    }
}

void InitView::addIVLog(int logType, const char *format, ...)
{
    std::string logStr;
    str_format(format, logStr);

    switch(logType){
        case LOGIV_INFO   : g_mir2xLog->addLog(LOGTYPE_INFO,    "%s", logStr.c_str()); break;
        case LOGIV_WARNING: g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", logStr.c_str()); break;
        default           : g_mir2xLog->addLog(LOGTYPE_FATAL,   "%s", logStr.c_str()); break;
    }

    {
        std::lock_guard<std::mutex> lockGuard(m_lock);
        m_logSink.push_back(LogEntry
        {
            .type = logType,
            .log  = std::move(logStr),
        });
    }
}

void InitView::draw()
{
    SDLDeviceHelper::RenderNewFrame newFrame;

    const auto [offX, offY] = boardOffset();
    g_sdlDevice->drawTexture(m_boardTexture, offX, offY);

    switch(m_buttonState){
        case BEVENT_ON:
            {
                g_sdlDevice->drawTexture(m_buttonTexture, offX + m_buttonX, offY + m_buttonY,  0, 0, 32, 30);
                break;
            }
        case BEVENT_DOWN:
            {
                g_sdlDevice->drawTexture(m_buttonTexture, offX + m_buttonX, offY + m_buttonY, 32, 0, 32, 30);
                break;
            }
        default:
            {
                break;
            }
    }

    const auto fnBuildLogTexture = [this](int logType, const std::string &log) -> SDL_Texture *
    {
        const auto color = [logType]() -> SDL_Color
        {
            switch(logType){
                case LOGIV_INFO   : return {0XFF, 0XFF, 0XFF, 0XFF};
                case LOGIV_WARNING: return {0XFF, 0XFF, 0X00, 0XFF};
                default           : return {0XFF, 0X00, 0X00, 0XFF};
            }
        }();

        SDL_Texture *texPtr = nullptr;
        if(auto surfPtr = TTF_RenderText_Blended(g_sdlDevice->defaultTTF(m_fontSize), log.c_str(), 0, color)){
            texPtr = g_sdlDevice->createTextureFromSurface(surfPtr);
            SDL_DestroySurface(surfPtr);
        }
        return texPtr;
    };

    std::array<SDL_Texture *, 6> texList;
    texList.fill(nullptr);
    {
        std::lock_guard<std::mutex> lockGuard(m_lock);
        {
            size_t startIndex = 0;
            if(m_logSink.size() > texList.size()){
                startIndex = m_logSink.size() - texList.size();
            }

            for(size_t i = startIndex, texIndex = 0; i < m_logSink.size(); ++i, ++texIndex){
                if(!m_logSink[i].texture){
                    m_logSink[i].texture = fnBuildLogTexture(m_logSink[i].type, m_logSink[i].log);
                }

                fflassert(m_logSink[i].texture);
                texList[texIndex] = m_logSink[i].texture;
            }
        }
    }

    int startX = offX + 25;
    int startY = offY + 25;

    for(auto texPtr: texList){
        if(texPtr){
            g_sdlDevice->drawTexture(texPtr, startX, startY);
            startY += (SDLDeviceHelper::getTextureHeight(texPtr) + 5);
        }
    }
}
