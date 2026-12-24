// who manages the game from outside the core, e.g. the server GUI, the core never knows which one
// ServerHandle::start() passes it to the Server ctor, nullptr for none: Server then prints its log lines to the terminal
//
// Server calls it from any thread: actor threads, the net thread, the main thread
// an observer only queues the event and wakes the server main thread, the thread which called ServerHandle::start()
// it never calls back into Server or ServerHandle there, e.g. ServerHandle::wait() on an actor thread would join that thread itself

#pragma once
#include <string>
#include <vector>

class ServerObserver
{
    public:
        // every line Server::addLog() and Server::addFatal() write to the log file, trace lines included
        // logType is a Log::LOGTYPEV_XXX, the observer picks the lines it shows
        virtual void onLog(int logType, const std::vector<std::string> &lines) = 0;

        // a stop request removed the game world, the server main thread calls ServerHandle::wait(), it returns at once and frees the server
        virtual void onGameStopped() = 0;

        // an actor thread failed, the server main thread calls ServerHandle::wait(), it logs the exception and returns SVRERR_ABORTED
        virtual void onException() = 0;

    protected:
        // Server doesn't own it, it's never deleted through this type
        ~ServerObserver() = default;
};
