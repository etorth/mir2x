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
#include "servergui.hpp"
#include "mainwindow.hpp"
ServerGUI *g_gui = nullptr;
#endif

// owns all server modules, see Server
// serverMain() destroys it when the server stops, a failed run keeps it and main() ends the process without destroying it
std::unique_ptr<Server> g_server = nullptr;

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

#if MIR2X_PLATFORM_ANDROID
int serverMain(int argc, char *argv[], AAssetManager *assetManager)
#else
int serverMain(int argc, char *argv[])
#endif
{
    std::srand((unsigned int)std::time(nullptr));

    // g_gui and g_server keep a pointer to them
    // both not own them

    std::unique_ptr<ServerArgParser> argParser;
    std::unique_ptr<ServerConfigHolder> configHolder; // master only

    int rc = EXIT_FAILURE;
    try{
        argParser = std::make_unique<ServerArgParser>(argf::parser(argc, argv));
        if(argParser->disableProfiler){
            logDisableProfiler();
        }

        std::atexit(printProfiling);

        if(!argParser->slave){
            const auto &masterConfig = argParser->masterConfig();
            configHolder = std::make_unique<ServerConfigHolder>(ServerConfig
            {
                .mapPath    = masterConfig.mapPath,
                .scriptPath = masterConfig.scriptPath,
                .password   = masterConfig.password,

                .maxPlayerCount = masterConfig.maxPlayerCount,
                .clientPort     = masterConfig.clientPort.first,
                .slavePort      = argParser->peerPort.first,

                .experienceRate = masterConfig.experienceRate,
                .dropRate       = masterConfig.dropRate,
                .goldRate       = masterConfig.goldRate,
            });

#ifdef MIR2X_BUILD_SERVER_GUI
            // created once, never deleted, see ServerGUI
            // before g_server, the GUI is not part of the game, every log line of the server goes to its log browser
            g_gui = new ServerGUI(*argParser, *configHolder);
#endif
        }

#ifdef MIR2X_BUILD_SERVER_GUI
        ServerObserver * const observer = g_gui; // nullptr for a slave
#else
        ServerObserver * const observer = nullptr;
#endif

        g_server = std::make_unique<Server>(*argParser, configHolder.get(), observer);
#if MIR2X_PLATFORM_ANDROID
        g_server->assetManager = assetManager;
#endif

        g_server->log = std::make_unique<Log>("mir2x-server-v0.1", argParser->logDir.empty() ? LOG_PATH : argParser->logDir.c_str());

        if(argParser->slave){
            g_server->peerConfig = std::make_unique<PeerConfig>();
        }

        g_server->prepareLaunch();

        if(!argParser->slave){
#ifdef MIR2X_BUILD_SERVER_GUI
            if(argParser->masterConfig().textFont >= 0){
                g_gui->mainWindow->setGUIFont(argParser->masterConfig().textFont);
            }

            g_gui->mainWindow->showAll();
            if(argParser->masterConfig().autoLaunch){
                g_server->launch();
                MainWindow::setLaunched(true);
            }
#else
            g_server->launch(); // launch immediately if no GUI is built
#endif
        }

        // EXIT_SUCCESS: a stop removed the game world, or the pool never launched, stop the pool and exit
        // EXIT_FAILURE: an actor thread failed, exit with the pool running, its state may be broken, keep g_server
#ifdef MIR2X_BUILD_SERVER_GUI
        rc = g_gui ? g_gui->mainLoop() : g_server->mainLoop();
#else
        rc = g_server->mainLoop();
#endif
        if(rc == EXIT_SUCCESS){
            g_server->stop();
            g_server.reset();
        }
    }
    catch(const std::exception &e){
        logMainError(std::string("Exception in main thread: ") + e.what());
        rc = EXIT_FAILURE;
    }
    catch(...){
        logMainError("Unknown exception caught in main thread");
        rc = EXIT_FAILURE;
    }

    if(g_server){
        // a failed run keeps g_server, its actor threads may still be running and read them, never free them
        argParser.release();
        configHolder.release();
    }
    return rc;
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
        printProfiling();

        std::fflush(nullptr);
        std::_Exit(rc);
    }
    return rc;
}
#endif
