#include <ctime>
#include <asio.hpp>
#include "log.hpp"
#include "argf.hpp"
#include "dbpod.hpp"
#include "server.hpp"
#include "mapbindb.hpp"
#include "actorpool.hpp"
#include "peerconfig.hpp"
#include "serverconfig.hpp"
#include "serverargparser.hpp"
#include "platform.hpp"

#ifdef MIR2X_BUILD_SERVER_GUI
#include "mainwindow.hpp"
#include "scriptwindow.hpp"
#include "profilerwindow.hpp"
#include "podmonitorwindow.hpp"
#include "serverpasswordwindow.hpp"
#include "serverconfigurewindow.hpp"
#endif

ServerArgParser          *g_serverArgParser;
ServerConfigHolder       *g_serverConfigHolder;
PeerConfig               *g_peerConfig;
Log                      *g_mir2xLog;
ActorPool                *g_actorPool;
DBPod                    *g_dbPod;

MapBinDB                 *g_mapBinDB;
Server                   *g_server;

#ifdef MIR2X_BUILD_SERVER_GUI
ScriptWindow             *g_scriptWindow;
ProfilerWindow           *g_profilerWindow;
MainWindow               *g_mainWindow;
ServerPasswordWindow     *g_serverPasswordWindow;
ServerConfigureWindow    *g_serverConfigureWindow;
PodMonitorWindow         *g_podMonitorWindow;
ActorMonitorWindow       *g_actorMonitorWindow;
#endif

// the server's main(), Android has none, LocalServerService calls it by JNI, see serverjni.cpp
int serverMain(int argc, char *argv[])
{
    std::srand((unsigned int)std::time(nullptr));
    try{
        argf::parser cmdParser(argc, argv);
        g_serverArgParser = new ServerArgParser(cmdParser);

        if(g_serverArgParser->disableProfiler){
            logDisableProfiler();
        }

        std::atexit(+[]()
        {
            logProfiling([](const std::string &s)
            {
                std::printf("%s", s.c_str());
            });
        });

#ifdef MIR2X_BUILD_SERVER_GUI
        if(!g_serverArgParser->slave){
            // start FLTK multithreading support
            // for more details: https://www.fltk.org/doc-1.4/advanced.html
            Fl::lock();
        }
#endif

        if(!g_serverArgParser->slave){
            const auto &masterConfig = g_serverArgParser->masterConfig();
            g_serverConfigHolder = new ServerConfigHolder(ServerConfig
            {
                .mapPath    = masterConfig.mapPath,
                .scriptPath = masterConfig.scriptPath,
                .password   = masterConfig.password,

                .maxPlayerCount = masterConfig.maxPlayerCount,
                .clientPort     = masterConfig.clientPort.first,
                .slavePort      = g_serverArgParser->peerPort.first,

                .experienceRate = masterConfig.experienceRate,
                .dropRate       = masterConfig.dropRate,
                .goldRate       = masterConfig.goldRate,
            });
        }

        g_mir2xLog  = new Log("mir2x-server-v0.1", g_serverArgParser->logDir.empty() ? LOG_PATH : g_serverArgParser->logDir.c_str());
        g_server    = new Server();
        g_mapBinDB  = new MapBinDB();
        g_actorPool = new ActorPool(g_serverArgParser->actorPoolThread);

        if(g_serverArgParser->slave){
            g_peerConfig = new PeerConfig();
        }

        if(!g_serverArgParser->slave){
            g_dbPod = new DBPod();
        }

        if(!g_serverArgParser->slave){
#ifdef MIR2X_BUILD_SERVER_GUI
            g_scriptWindow          = new ScriptWindow();
            g_profilerWindow        = new ProfilerWindow();
            g_mainWindow            = new MainWindow();
            g_serverPasswordWindow  = new ServerPasswordWindow();
            g_serverConfigureWindow = new ServerConfigureWindow();
            g_podMonitorWindow      = new PodMonitorWindow();
            g_actorMonitorWindow    = new ActorMonitorWindow();

            if(g_serverArgParser->masterConfig().textFont >= 0){
                g_mainWindow->setGUIFont(g_serverArgParser->masterConfig().textFont);
            }

            g_mainWindow->showAll();
            if(g_serverArgParser->masterConfig().autoLaunch){
                g_server->launch();
            }
#else
            g_server->launch(); // launch immediately if no GUI is built
#endif
        }

        return g_server->mainLoop();
    }
    catch(const std::exception &e){
        // use raw log directly
        // no gui available because we are out of gui event loop
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Exception in main thread: %s", e.what());
    }
    catch(...){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Unknown exception caught in main thread");
    }
    return EXIT_FAILURE;
}

#if !MIR2X_PLATFORM_ANDROID
int main(int argc, char *argv[])
{
    return serverMain(argc, argv);
}
#endif
