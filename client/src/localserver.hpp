// the server embedded in the desktop client, "使用本地服务器" or --local-server runs it, see ProcessConnectionError
// a full server on its own thread in this process: the host plays through 127.0.0.1, players in the LAN can join
// the client controls it only through ServerHandle, see servermain.hpp, it never touches the game world
// Android runs it in LocalServerService's process for now, iOS has none

#pragma once
#include "platform.hpp"

#if !MIR2X_PLATFORM_MOBILE
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include "serverobserver.hpp"

class LocalServer final: public ServerObserver
{
    private:
        // the server main thread, runs ServerHandle::start(), launch() and wait(), one run per thread
        std::thread m_thread;
        std::atomic<bool> m_threadDone {false};

    private:
        // the run's command line, ServerHandle::start() parses it on the server main thread
        std::vector<std::string> m_args;
        std::vector<char *> m_argv;

    private:
        // the SVRERR_xxx of the last run, set by the server main thread before m_threadDone
        int m_result = 0;

    public:
        LocalServer() = default;

    private:
        void joinThread();

    public:
        // ServerObserver, any thread
        void onLog(int, const std::vector<std::string> &) override; // to the client's log, trace lines skipped
        void onGameStopped() override {}                            // the server main thread waits in ServerHandle::wait(), it wakes by itself
        void onException() override {}

    public:
        // SDL thread

        // starts a run listening on the port, false if a run is on or the server aborted, see failed()
        bool start(int);

        // a run is on: loading, running or stopping, a finished run's thread is joined
        bool running();

        // SVRSTAT_xxx, the client connects when it's SVRSTAT_RUNNING
        int status() const;

        // the last run failed to start or launch, or aborted, the error is in the client's log
        bool failed();

        // blocking, graceful stop of a run, at quit
        // an aborted run keeps the server and its threads, it ends the process by std::_Exit()
        void stop();
};
#endif
