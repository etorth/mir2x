#include <cstdio>
#include <ctime>
#include <cstdlib>

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_filesystem.h>

#include "log.hpp"
#include "fflerror.hpp"
#include "platform.hpp"
#include "client.hpp"
#include "pngtexdb.hpp"
#include "progusedb.hpp"
#include "fontexdb.hpp"
#include "mapbindb.hpp"
#include "emojidb.hpp"
#include "magicdb.hpp"
#include "imeboard.hpp"
#include "bgmusicdb.hpp"
#include "soundeffectdb.hpp"
#include "messagestackboard.hpp"
#include "pngtexoffdb.hpp"
#include "clientargparser.hpp"
#include "localserver.hpp"

ClientArgParser   *g_clientArgParser = nullptr;
Log               *g_mir2xLog        = nullptr; // log information handler, must be inited first
ProgUseDB         *g_progUseDB       = nullptr; // database for all proguse APNG
PNGTexDB          *g_itemDB          = nullptr; // database for all PNG texture only
PNGTexDB          *g_mapDB           = nullptr;
PNGTexOffDB       *g_heroDB          = nullptr; // database for hero
PNGTexOffDB       *g_hairDB          = nullptr; // database for hair
PNGTexOffDB       *g_monsterDB       = nullptr; // database for monster
PNGTexOffDB       *g_weaponDB        = nullptr; // database for weapon
PNGTexOffDB       *g_helmetDB        = nullptr; // database for helmet
PNGTexOffDB       *g_equipDB         = nullptr; // database for equipment in player status board
MagicDB           *g_magicDB         = nullptr; // database for magic
PNGTexOffDB       *g_standNPCDB      = nullptr; // database for NPC
PNGTexOffDB       *g_selectCharDB    = nullptr; // database for chars in ProcessSelectChar and ProcessCreateChar
EmojiDB           *g_emojiDB         = nullptr; // database for emoticons
BGMusicDB         *g_bgmDB           = nullptr; // database for bgm, contains .MP3/.WAV
SoundEffectDB     *g_seffDB          = nullptr; // database for sound effect, contains .WAV
MapBinDB          *g_mapBinDB        = nullptr;
FontexDB          *g_fontexDB        = nullptr;
SDLDevice         *g_sdlDevice       = nullptr; // for SDL hardware device
IMEBoard          *g_imeBoard        = nullptr; // created by Client::startup() after loading, needs the fonts
MessageStackBoard *g_notifyBoard     = nullptr; // created by Client::startup() after loading, needs the fonts
Client            *g_client          = nullptr; // gobal instance

#if !MIR2X_PLATFORM_MOBILE
LocalServer       *g_localServer     = nullptr; // the server in this process, not started till the player picks it
#endif

template<typename F> static SDL_AppResult runCallback(F &&f)
{
    try{
        return f();
    }
    catch(const std::exception &e){
        g_mir2xLog->addLog(LOGTYPE_FATAL, "Caught exception: %s", e.what());
    }
    catch(...){
        g_mir2xLog->addLog(LOGTYPE_FATAL, "Caught exception: unknown error");
    }
    return SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppInit(void **, int argc, char *argv[])
{
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    try{
        argf::parser cmdParser(argc, argv);
        g_clientArgParser = new ClientArgParser(cmdParser);

        if(g_clientArgParser->disableProfiler){
            logDisableProfiler();
        }
        if(g_clientArgParser->logDir.empty()){
#if MIR2X_PLATFORM_IOS
            // the app bundle is read-only
            // log to Documents, Info.plist shares it in the Files app as On My iPhone/mir2x
            if(const char *logDir = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)){
                g_mir2xLog = new Log("mir2x-client-v0.1", logDir);
            }
            else{
                throw fflpanic("SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS) failed: {}", SDL_GetError());
            }
#else
            g_mir2xLog = new Log("mir2x-client-v0.1");
#endif
        }
        else{
            g_mir2xLog = new Log("mir2x-client-v0.1", g_clientArgParser->logDir.c_str());
        }

#if !MIR2X_PLATFORM_MOBILE
        g_localServer = new LocalServer();
#endif
    }
    catch(const std::exception &e){
        std::fprintf(stderr, "Caught exception: %s\n", e.what());
        return SDL_APP_FAILURE;
    }
    catch(...){
        std::fprintf(stderr, "Caught exception: unknown error\n");
        return SDL_APP_FAILURE;
    }

    return runCallback([]
    {
        g_sdlDevice    = new SDLDevice();
        g_progUseDB    = new ProgUseDB(1024);
        g_itemDB       = new PNGTexDB(1024);
        g_mapDB        = new PNGTexDB(8192);
        g_heroDB       = new PNGTexOffDB(1024);
        g_hairDB       = new PNGTexOffDB(1024);
        g_monsterDB    = new PNGTexOffDB(1024);
        g_weaponDB     = new PNGTexOffDB(1024);
        g_helmetDB     = new PNGTexOffDB(1024);
        g_equipDB      = new PNGTexOffDB(1024);
        g_magicDB      = new MagicDB(1024);
        g_standNPCDB   = new PNGTexOffDB(1024);
        g_selectCharDB = new PNGTexOffDB(512);
        g_fontexDB     = new FontexDB(1024L * 1024 * 512);
        g_mapBinDB     = new MapBinDB();
        g_emojiDB      = new EmojiDB();
        g_bgmDB        = new BGMusicDB(5);
        g_seffDB       = new SoundEffectDB(128);
        g_client       = new Client(); // opens the loading screen, Client::startup() continues in SDL_AppIterate()
        return SDL_APP_CONTINUE;
    });
}

SDL_AppResult SDL_AppIterate(void *)
{
    return runCallback([]
    {
        return g_client->iterate();
    });
}

SDL_AppResult SDL_AppEvent(void *, SDL_Event *event)
{
    return runCallback([event]
    {
        g_client->processEvent(*event);
        return SDL_APP_CONTINUE;
    });
}

void SDL_AppQuit(void *, SDL_AppResult)
{
#if !MIR2X_PLATFORM_MOBILE
    // the players log out and the game world is saved, it takes a few seconds, the window is gone meanwhile
    if(g_localServer){
        if(g_localServer->running() && g_sdlDevice){
            g_sdlDevice->hideWindow();
        }
        g_localServer->stop();
    }
#endif
}
