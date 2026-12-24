// who manages the game from outside the core, e.g. the server GUI, the core never knows which one
// serverMain() passes it to the Server ctor, nullptr for none: Server then prints its log lines to the terminal
//
// Server calls it from any thread: actor threads, the net thread, the main thread
// an observer only queues the event and wakes its own thread, it never calls back into Server there
// e.g. g_server->stop() on an actor thread joins that thread itself

#pragma once
#include <string>
#include <vector>

class ServerObserver
{
    public:
        // every line Server::addLog() and Server::addFatal() write to the log file, trace lines included
        // logType is a Log::LOGTYPEV_XXX, the observer picks the lines it shows
        virtual void onLog(int logType, const std::vector<std::string> &lines) = 0;

        // a stop requested by Server::requestStop() removed the game world, the observer's thread calls g_server->stop()
        virtual void onGameStopped() = 0;

        // an actor thread failed, the observer's thread calls g_server->checkException()
        virtual void onException() = 0;

    protected:
        // Server doesn't own it, it's never deleted through this type
        ~ServerObserver() = default;
};
