// the server embedded in the client, "使用本地服务器" or --local-server runs it, see ProcessConnectionCenter
// a full server on its own thread in this process: the host plays through 127.0.0.1, players in the LAN can join
// the client controls it only through ServerHandle, see serverapi.hpp, it never touches the game world
// Android: the server reads the map and the scripts from the APK
// iOS: from the app bundle, it logs to Documents next to the client's log

#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "serverapi.hpp"

class LocalServer final: public ServerObserver
{
    private:
        // the server main thread, runs ServerHandle::initialize(), launch() and wait(), one run per thread
        std::thread m_thread;
        std::atomic<bool> m_threadDone {false};

    private:
        // the run's command line, ServerHandle::initialize() parses it on the server main thread
        std::vector<std::string> m_args;
        std::vector<char *> m_argv;

    private:
        // the SVRERR_xxx of the last run, set by the server main thread before m_threadDone
        int m_result = 0;

    private:
        std::string m_adminKey;

    private:
        // Android: holds the WifiManager.MulticastLock while the local server replies to LAN discovery
        std::unique_ptr<ServerLanDiscoveryPlatform> m_lanDiscoveryPlatform;

    public:
        LocalServer() = default;

    public:
        ~LocalServer();

    private:
        void joinThread();

    public:
        // ServerObserver, any thread
        void onLog(int, const std::vector<std::string> &) override; // to the client's log, trace lines skipped, Android skips all
        void onGameStopped() override {}                            // the server main thread waits in ServerHandle::wait(), it wakes by itself
        void onException() override {}

    public:
        // SDL thread

        // starts a run listening on the port, false if a run is on, the server aborted, or the platform gives no assets (Android) or log dir (iOS)
        // discoverable: false passes --disable-lan-discoverable to the server, it stays hidden from LAN discovery until toggled
        bool start(int, bool discoverable = true);

        // a run is on: loading, running or stopping, a finished run's thread is joined
        bool running();

        // SVRSTAT_xxx, the client connects when it's SVRSTAT_RUNNING
        int status() const;

        // the admin key of the current run, empty before the first start
        const std::string &adminKey() const
        {
            return m_adminKey;
        }

        // the last run failed to start or launch, or aborted, the error is in the client's log
        bool failed();

        // blocking, graceful stop of a run, at quit
        // an aborted run keeps the server and its threads, it ends the process by std::_Exit()
        void stop();
};
