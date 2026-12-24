// runs a server in the calling thread till it ends
// the program running it, its frontend, picks the observer and how the server runs, nullptr for the headless server

#pragma once
#include "platform.hpp"

class ServerObserver;
class ServerArgParser;
class ServerConfigHolder;

// what the program running the server adds to serverMain(), e.g. the server GUI
class ServerFrontend
{
    public:
        // after the command line and the config, before g_server exists
        // the config is nullptr for a slave, the frontend may keep a pointer to it, serverMain() owns it
        // returns the observer g_server reports to, nullptr for none
        virtual ServerObserver *createObserver(const ServerArgParser &, ServerConfigHolder *) = 0;

        // after g_server->prepareLaunch(), launches the game or lets the user do it, runs till the server ends
        // returns EXIT_SUCCESS after a stop or if the game never launched, EXIT_FAILURE if an actor thread failed, as Server::mainLoop()
        virtual int run(const ServerArgParser &) = 0;

    protected:
        // serverMain() doesn't own it
        ~ServerFrontend() = default;
};

// a nullptr frontend runs the headless server: no observer, a master launches at once, Server::mainLoop()
// g_server is destroyed after a stop, a failed run keeps it, its actor threads may still be running, see standaloneServerMain()
#if MIR2X_PLATFORM_ANDROID
struct AAssetManager;
int serverMain(int, char *[], ServerFrontend *, AAssetManager *); // the APK's assets, see serverjni.cpp
#else
int serverMain(int, char *[], ServerFrontend *);

// main() of the standalone servers, the headless server and servergui
// installs the stop signals, runs serverMain(), ends the process without destroying any static object if the run failed
int standaloneServerMain(int, char *[], ServerFrontend *);
#endif
