#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <iostream>
#include <asio.hpp>
#include "log.hpp"
#include "argf.hpp"
#include "server.hpp"
#include "peerconfig.hpp"
#include "serverconfig.hpp"
#include "serverargparser.hpp"
#include "platform.hpp"
#include "main.hpp"

#ifdef MIR2X_BUILD_SERVER_GUI
#include "mainwindow.hpp"
#include "scriptwindow.hpp"
#include "profilerwindow.hpp"
#include "podmonitorwindow.hpp"
#include "serverpasswordwindow.hpp"
#include "serverconfigurewindow.hpp"
#endif

// owns all server modules, see Server
// serverMain() destroys it when the server stops, a failed run keeps it and main() ends the process without destroying it
std::unique_ptr<Server>   g_server;

#ifdef MIR2X_BUILD_SERVER_GUI
ScriptWindow             *g_scriptWindow;
ProfilerWindow           *g_profilerWindow;
MainWindow               *g_mainWindow;
ServerPasswordWindow     *g_serverPasswordWindow;
ServerConfigureWindow    *g_serverConfigureWindow;
PodMonitorWindow         *g_podMonitorWindow;
ActorMonitorWindow       *g_actorMonitorWindow;
#endif

static void printProfiling()
{
    logProfiling([](const std::string &s)
    {
        std::printf("%s", s.c_str());
    });
}

static void logMainError(const std::string &s)
{
    // use raw log directly
    // no gui available because we are out of gui event loop
    if(g_server && g_server->log){
        g_server->log->addLog(LOGTYPE_WARNING, "%s", s.c_str());
    }
    else{
        std::cerr << s << std::endl;
    }
}

int serverMain(int argc, char *argv[])
{
    std::srand((unsigned int)std::time(nullptr));
    try{
        g_server = std::make_unique<Server>();

        argf::parser cmdParser(argc, argv);
        g_server->argParser = std::make_unique<ServerArgParser>(cmdParser);

        if(g_server->argParser->disableProfiler){
            logDisableProfiler();
        }

        std::atexit(printProfiling);

#ifdef MIR2X_BUILD_SERVER_GUI
        if(!g_server->argParser->slave){
            // start FLTK multithreading support
            // for more details: https://www.fltk.org/doc-1.4/advanced.html
            Fl::lock();
        }
#endif

        if(!g_server->argParser->slave){
            const auto &masterConfig = g_server->argParser->masterConfig();
            g_server->configHolder = std::make_unique<ServerConfigHolder>(ServerConfig
            {
                .mapPath    = masterConfig.mapPath,
                .scriptPath = masterConfig.scriptPath,
                .password   = masterConfig.password,

                .maxPlayerCount = masterConfig.maxPlayerCount,
                .clientPort     = masterConfig.clientPort.first,
                .slavePort      = g_server->argParser->peerPort.first,

                .experienceRate = masterConfig.experienceRate,
                .dropRate       = masterConfig.dropRate,
                .goldRate       = masterConfig.goldRate,
            });
        }

        g_server->log = std::make_unique<Log>("mir2x-server-v0.1", g_server->argParser->logDir.empty() ? LOG_PATH : g_server->argParser->logDir.c_str());

        if(g_server->argParser->slave){
            g_server->peerConfig = std::make_unique<PeerConfig>();
        }

        g_server->prepareLaunch();

        if(!g_server->argParser->slave){
#ifdef MIR2X_BUILD_SERVER_GUI
            g_scriptWindow          = new ScriptWindow();
            g_profilerWindow        = new ProfilerWindow();
            g_mainWindow            = new MainWindow();
            g_serverPasswordWindow  = new ServerPasswordWindow();
            g_serverConfigureWindow = new ServerConfigureWindow();
            g_podMonitorWindow      = new PodMonitorWindow();
            g_actorMonitorWindow    = new ActorMonitorWindow();

            if(g_server->argParser->masterConfig().textFont >= 0){
                g_mainWindow->setGUIFont(g_server->argParser->masterConfig().textFont);
            }

            g_mainWindow->showAll();
            if(g_server->argParser->masterConfig().autoLaunch){
                g_server->launch();
            }
#else
            g_server->launch(); // launch immediately if no GUI is built
#endif
        }

        // EXIT_SUCCESS: a stop removed the game world, or the pool never launched, stop the pool and exit
        // EXIT_FAILURE: an actor thread failed, exit with the pool running, its state may be broken, keep g_server
        const int rc = g_server->mainLoop();
        if(rc == EXIT_SUCCESS){
            g_server->stop();
            g_server.reset();
        }
        return rc;
    }
    catch(const std::exception &e){
        logMainError(std::string("Exception in main thread: ") + e.what());
    }
    catch(...){
        logMainError("Unknown exception caught in main thread");
    }
    return EXIT_FAILURE;
}

#if !MIR2X_PLATFORM_ANDROID
int main(int argc, char *argv[])
{
    std::signal(SIGINT , Server::onStopSignal);
    std::signal(SIGTERM, Server::onStopSignal);

    const int rc = serverMain(argc, argv);
    if(g_server){
        // serverMain() failed and kept g_server, actor threads may still be running and use it
        // returning from main() would destroy it under them, end the process without destroying any static object
        // std::_Exit() runs no atexit function and flushes no stream, do what serverMain() registered at exit here
        if(g_server->argParser){
            printProfiling();
        }

        std::fflush(nullptr);
        std::_Exit(rc);
    }
    return rc;
}
#endif
