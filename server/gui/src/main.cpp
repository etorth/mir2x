// main() of servergui, the server with its FLTK GUI, see ServerGUI
// the GUI is only the frontend, the game core is the same as the headless server's
// the GUI thread is the server main thread, a slave has no GUI and runs as the headless server

#include <ctime>
#include <cstdio>
#include <memory>
#include <csignal>
#include <cstdlib>
#include <string>
#include <exception>
#include "argf.hpp"
#include "logprof.hpp"
#include "servergui.hpp"
#include "mainwindow.hpp"
#include "serverapi.hpp"
#include "serverconfig.hpp"
#include "serverargparser.hpp"

ServerGUI *g_gui = nullptr;
ServerHandle *g_handle = getServerHandle();

// SIGINT/SIGTERM
// the GUI quits as by the Quit menu, a slave stops, a second signal ends the process

static void onStopSignal(int sig)
{
    g_handle->requestStop();
    ServerGUI::signalQuit();
    std::signal(sig, SIG_DFL);
}

static int runSlave(int argc, char *argv[])
{
    int rc = g_handle->initialize(argc, argv, {});
    if(rc == SVRERR_NONE){
        const int launchRc = g_handle->launch();
        const int   waitRc = g_handle->  wait();
        rc = (waitRc != SVRERR_NONE) ? waitRc : launchRc;
    }
    return rc;
}

static int runMaster(int argc, char *argv[], const ServerArgParser &argParser, ServerConfigHolder &configHolder)
{
    // create gui before the server
    // the GUI is not part of the game, every log line of the server goes to its log browser
    g_gui = new ServerGUI(argc, argv, argParser, configHolder);

    if(const int rc = g_handle->initialize(argc, argv, {.observer = g_gui, .configHolder = &configHolder}); rc != SVRERR_NONE){
        std::fprintf(stderr, "Failed to initialize server: %s\n", g_handle->lastError().c_str());
        return rc;
    }

    if(argParser.masterConfig().textFont >= 0){
        g_gui->mainWindow->setGUIFont(argParser.masterConfig().textFont);
    }

    g_gui->mainWindow->showAll();
    if(argParser.masterConfig().autoLaunch){
        if(g_handle->launch() == SVRERR_NONE && g_handle->queryStatus() == SVRSTAT_RUNNING){
            MainWindow::setLaunched(true);
        }
    }

    g_gui->mainLoop();

    // the GUI quit
    // e.g. the last window closed, a run left is stopped at once
    if(const auto status = g_handle->queryStatus(); status == SVRSTAT_RUNNING || status == SVRSTAT_STOPPING){
        g_handle->requestStop(true);
    }
    return g_handle->wait();
}

int main(int argc, char *argv[])
{
    std::srand((unsigned int)std::time(nullptr));

    std::signal(SIGINT , onStopSignal);
    std::signal(SIGTERM, onStopSignal);

    // the GUI reads the command line too, the server parses it again for each run
    // the GUI owns the config, its configure window changes it, it survives the server's runs
    std::unique_ptr<ServerArgParser> argParser;
    std::unique_ptr<ServerConfigHolder> configHolder; // master only

    try{
        argParser = std::make_unique<ServerArgParser>(argf::parser(argc, argv));
        if(!argParser->slave){
            configHolder = std::make_unique<ServerConfigHolder>(makeServerConfig(*argParser));
        }
    }
    catch(const std::exception &e){
        std::fprintf(stderr, "%s\n", e.what());
        return EXIT_FAILURE;
    }

    const int rc = argParser->slave ? runSlave(argc, argv) : runMaster(argc, argv, *argParser, *configHolder);
    logProfiling([](const std::string &s)
    {
        std::printf("%s", s.c_str());
    });

    if(rc == SVRERR_ABORTED){
        // the server is kept, its actor threads may still run and use it, the config too
        // returning from main() would destroy it under them, end the process without destroying any static object
        std::fflush(nullptr);
        std::_Exit(EXIT_FAILURE);
    }
    return (rc == SVRERR_NONE) ? EXIT_SUCCESS : EXIT_FAILURE;
}
