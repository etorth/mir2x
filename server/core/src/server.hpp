#pragma once
#include <ctime>
#include <mutex>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <type_traits>
#include <sol/sol.hpp>
#include <unordered_map>

#include "log.hpp"
#include "message.hpp"
#include "totype.hpp"
#include "platform.hpp"
#include "raiitimer.hpp"

class DBPod;
class MapBinDB;
class ActorPool;
class PeerConfig;
class ServiceCore;
class ServerObject;
class ServerObserver;
class ServerArgParser;
class ServerConfigHolder;
class ServerLanDiscover;

#if MIR2X_PLATFORM_ANDROID
struct AAssetManager;
#endif

// the game core, the GUI is not part of it, it watches the core through ServerObserver
class Server final
{
    private:
        ServiceCore *m_serviceCore = nullptr;

    private:
        std::atomic_flag m_hasExcept;
        std::mutex m_exceptionLock;
        std::exception_ptr m_currException; // the first one

    private:
        // a graceful stop of the current run
        // teardown() resets them

        std::atomic<bool> m_stopRequested {false};
        std::atomic<bool> m_gameFrozen    {false};
        std::atomic<bool> m_gameStopped   {false};

    private:
        hres_timer m_hrtimer;

        // wall clock when the server came up, which is all the in-game clock needs as an
        // origin. elapsed time comes off m_hrtimer instead so that adjusting the system
        // clock can not move the game's day and night around
        // launch() restarts both, before any actor thread runs
        std::time_t m_launchTime = std::time(nullptr);

    public:
        // creates no module, ServerHandle::initialize() and prepareLaunch() fill the members below, unit tests set only the ones they use
        // keeps pointers to the command line, the config (master only, nullptr for a slave) and the observer (nullptr for none)
        // they must outlive the server
        // unit tests that use none of them take the default ctor
        // ~Server() must not use g_server, g_server.reset() nulls it before ~Server() runs
       /* ctor */  Server();
       /* ctor */  Server(ServerArgParser &, const ServerConfigHolder *, ServerObserver *);
       /* dtor */ ~Server();

    public:
        // a run needs mapBinDB, dbPod (master) and actorPool, each run gets new ones, the other modules stay
        // prepareLaunch() creates them, before launch(): slaves connect to the pool's peer port before the master launches
        // teardown() stops the pool and destroys them, call prepareLaunch() again to launch another run in this process
        void prepareLaunch();
        void launch();
        void teardown();

    public:
        // graceful stop, from any thread, idempotent, false if there is no running pool to stop
        // ServiceCore removes the game world in order, see ServiceCore::on_AM_STOPSERVER(), then calls notifyGameStopped()
        // the server main thread waits for it in ServerHandle::wait(), which calls teardown(), the observer gets onGameStopped()
        bool requestStop();
        bool stopRequested() const
        {
            return m_stopRequested.load();
        }

    public:
        // set in the first stop phase, no new player, monster, NPC or map is created after it
        void freezeGame()
        {
            m_gameFrozen = true;
        }

        bool gameFrozen() const
        {
            return m_gameFrozen.load();
        }

    public:
        void notifyGameStopped();
        bool gameStopped() const
        {
            return m_gameStopped.load();
        }

    private:
        void RunASIO();
        void createDBConnection();

    public:
        void loadMapBinDB();

    private:
        bool hasDatabase() const;
        bool hasCharacter(const char *) const;

    private:
        void createDefaultDatabase();

    public:
        int  createAccount(const char *, const char *);
        bool createAccountCharacter(const char *, const char *, bool, int);

    public:
        // an actor thread failed, its state may be broken, see propagateException()
        bool hasException() const
        {
            return m_hasExcept.test();
        }

        void checkException();
        void propagateException() noexcept;
        void logException(const std::exception &, std::string * = nullptr) noexcept;

    public:
        [[noreturn]] void addFatal(const char *, ...);

    public:
        void addLog(const Log::LogTypeLoc &, const char *, ...);

    public:
        bool loadBaseMap(uint32_t);
        std::vector<int> getMapList();
        sol::optional<size_t> getMonsterCount(uint32_t, uint64_t);

    public:
        bool addMonster(uint32_t,       // monster id
                uint32_t,               // map id
                int,                    // x
                int,                    // y
                bool);                  // use strict loc

    public:
        uint32_t getCurrTick() const
        {
            return to_u32(m_hrtimer.diff_msec());
        }

    public:
        std::time_t launchTime() const
        {
            return m_launchTime;
        }

        // seconds the server has been up, monotonic. getCurrTick() is a uint32 of msec and
        // wraps after seven weeks, this does not
        uint64_t uptime() const
        {
            return m_hrtimer.diff_sec();
        }

    public:
        uint64_t sleepExt(uint64_t);

    public:
        // not owned, the command line, ServerHandle::initialize() parses it, ServerGUI reads it too
        // not const, a slave gets its MasterSharedConfig from the master, see ServerArgParser::setSharedConfig()
        ServerArgParser * const argParser = nullptr;

        // not owned, master only, from ServerHandle::initialize(), the caller's or created from the command line, ServerGUI's configure window changes it
        const ServerConfigHolder * const configHolder = nullptr;

        // not owned, who manages the game from outside, e.g. the GUI, nullptr for none, see ServerObserver
        ServerObserver * const observer = nullptr;

        // not owned, from ServerHandle::initialize(), platform-specific LAN discovery controller, e.g. Android MulticastLock
        ServerLanDiscover *lanDiscover = nullptr;

#if MIR2X_PLATFORM_ANDROID
    public:
        // the APK's assets, the map and the scripts are inside, see ZSDBAssetReader and scriptfs
        // not owned, from ServerHandle::initialize(), nullptr if the caller gives none: the server must not read any asset then
        AAssetManager *assetManager = nullptr;
#endif

    public:
        // server modules, declared last to die first, while the members above are alive
        // log is declared first to outlive the other modules
        std::unique_ptr<Log       > log;
        std::unique_ptr<PeerConfig> peerConfig;           // slave only
        std::unique_ptr<MapBinDB  > mapBinDB;
        std::unique_ptr<DBPod     > dbPod;                // master only
        std::unique_ptr<ActorPool > actorPool;
};
