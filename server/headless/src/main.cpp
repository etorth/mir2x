// main() of the headless server, a master launches at once and logs to the terminal
// servergui is the same server with a GUI, see server/gui/src/main.cpp

#include <ctime>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <string>
#include "logprof.hpp"
#include "serverapi.hpp"

// SIGINT/SIGTERM support
// a graceful stop, a second signal ends the process

static ServerHandle *g_serverHandle = getServerHandle();
static void onStopSignal(int sig)
{
    g_serverHandle->requestStop();
    std::signal(sig, SIG_DFL);
}

int main(int argc, char *argv[])
{
    std::srand((unsigned int)std::time(nullptr));

    std::signal(SIGINT , onStopSignal);
    std::signal(SIGTERM, onStopSignal);

    int rc = g_serverHandle->initialize(argc, argv, {});
    if(rc == SVRERR_NONE){
        const int launchRc = g_serverHandle->launch();
        const int   waitRc = g_serverHandle->  wait();
        rc = (waitRc != SVRERR_NONE) ? waitRc : launchRc;
    }

    logProfiling([](const std::string &s)
    {
        std::printf("%s", s.c_str());
    });

    if(rc == SVRERR_ABORTED){
        // the server is kept, its actor threads may still run and use it
        // returning from main() would destroy it under them, end the process without destroying any static object
        std::fflush(nullptr);
        std::_Exit(EXIT_FAILURE);
    }
    return (rc == SVRERR_NONE) ? EXIT_SUCCESS : EXIT_FAILURE;
}
