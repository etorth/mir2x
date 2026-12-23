#pragma once
#include <ctime>
#include <mutex>
#include <queue>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <variant>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <type_traits>
#include <sol/sol.hpp>
#include <unordered_map>

#include "log.hpp"
#include "message.hpp"
#include "totype.hpp"
#include "raiitimer.hpp"
#include "commandluamodule.hpp"

enum AwakeGUIType: int
{
    AWAKEGUI_FLTK   = 0, // FLTK's own wakeup
    AWAKEGUI_NOTIFY = 1,
    AWAKEGUI_ABORT  = 2,
    AWAKEGUI_EXIT   = 3,
};

class DBPod;
class MapBinDB;
class ActorPool;
class PeerConfig;
class ServiceCore;
class ServerObject;
class ServerArgParser;
class ServerConfigHolder;

class Server final
{
    public:
        // requests from any thread to the GUI loop, see notifyGUI()
        struct FlushBrowser   {};                       // show m_logBuf in the main window's log browser
        struct FlushCWBrowser {};                       // show m_CWLogBuf in the command windows
        struct ExitCW         { uint32_t cwid = 0; };   // close a command window

        using GUINotify = std::variant<FlushBrowser, FlushCWBrowser, ExitCW>;

    private:
        std::mutex m_logLock;
        std::vector<char> m_logBuf;

    private:
        std::mutex m_CWLogLock;
        std::vector<char> m_CWLogBuf;

    private:
        std::mutex m_notifyGUILock;
        std::queue<GUINotify> m_notifyGUIQ;

    private:
        ServiceCore *m_serviceCore = nullptr;

    private:
        std::atomic_flag m_hasExcept;
        std::exception_ptr m_currException;

    private:
        hres_timer m_hrtimer;

        // wall clock when the server came up, which is all the in-game clock needs as an
        // origin. elapsed time comes off m_hrtimer instead so that adjusting the system
        // clock can not move the game's day and night around
        // launch() restarts both, before any actor thread runs
        std::time_t m_launchTime = std::time(nullptr);

    public:
        static bool hasGUI();

    public:
        void notifyGUI(GUINotify); // no-op without the GUI

    public:
        // GUI build only, defined in servergui.cpp
        void parseNotifyGUIQ();
        void flushBrowser();
        void flushCWBrowser();
        static void awakeGUI(int); // Fl::awake()

    private:
        // GUI build only, defined in servergui.cpp
        int runGUILoop(); // see mainLoop()

    public:
        // creates no module, serverMain() and prepareLaunch() fill the members below, unit tests set only the ones they use
        // ~Server() must not use g_server, it points to the dying object, or is already null
       /* ctor */  Server();
       /* dtor */ ~Server();

    public:
       int mainLoop();

    public:
        // a run needs mapBinDB, dbPod (master) and actorPool, each run gets new ones, the other modules stay
        // prepareLaunch() creates them, before launch(): slaves connect to the pool's peer port before the master launches
        // stop() stops the pool and destroys them, call prepareLaunch() again to launch another run in this process
        void prepareLaunch();
        void launch();
        void stop();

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
        void checkException();
        void propagateException() noexcept;
        void logException(const std::exception &, std::string * = nullptr) noexcept;

    public:
        void addCWLogString(uint32_t, int, const char *, const char *);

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
        void regLuaExport(CommandLuaModule *, uint32_t); // GUI build only, for the command windows, defined in servergui.cpp

    public:
        uint64_t sleepExt(uint64_t);

    public:
        // server modules, declared last to die first, while the members above are alive
        // log is declared first to outlive the other modules
        std::unique_ptr<Log> log;
        std::unique_ptr<ServerArgParser> argParser;
        std::unique_ptr<ServerConfigHolder> configHolder; // master only
        std::unique_ptr<PeerConfig> peerConfig;           // slave only
        std::unique_ptr<MapBinDB> mapBinDB;
        std::unique_ptr<DBPod> dbPod;                     // master only
        std::unique_ptr<ActorPool> actorPool;
};
