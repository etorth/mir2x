// the server's GUI, built with MIR2X_BUILD_SERVER_GUI only
// it manages and shows the game, it is not part of it, the game core is Server
// servergui's main() creates g_gui for a master before it starts the server, see main.cpp, a slave or the headless server has none
// the core never uses g_gui, it only knows g_gui as its ServerObserver
// the GUI thread is the server main thread, it drives the server through ServerHandle, see servermain.hpp

#pragma once
#include <mutex>
#include <atomic>
#include <queue>
#include <string>
#include <vector>
#include <variant>
#include <cstdint>
#include "serverobserver.hpp"

enum AwakeGUIType: int
{
    AWAKEGUI_FLTK   = 0, // FLTK's own wakeup
    AWAKEGUI_NOTIFY = 1,
    AWAKEGUI_ABORT  = 2,
    AWAKEGUI_EXIT   = 3,
};

class MainWindow;
class ScriptWindow;
class ProfilerWindow;
class ServerArgParser;
class PodMonitorWindow;
class ServerConfigHolder;
class CommandLuaModule;
class ActorMonitorWindow;
class ServerPasswordWindow;
class ServerConfigureWindow;

class ServerGUI final: public ServerObserver
{
    public:
        // requests from any thread to the GUI loop, see notify()
        struct FlushBrowser   {};                       // show m_logBuf in the main window's log browser
        struct FlushCWBrowser {};                       // show m_CWLogBuf in the command windows
        struct ExitCW         { uint32_t cwid = 0; };   // close a command window
        struct GameStopped    {};                       // a stop request removed the game world, free the server and start it again

        using Notify = std::variant<FlushBrowser, FlushCWBrowser, ExitCW, GameStopped>;

    private:
        std::mutex m_logLock;
        std::vector<char> m_logBuf;

    private:
        std::mutex m_CWLogLock;
        std::vector<char> m_CWLogBuf;

    private:
        std::mutex m_notifyLock;
        std::queue<Notify> m_notifyQ;

    private:
        bool m_quitOnGameStopped = false;

    private:
        // the command line, servergui's main() keeps it, ServerHandle::start() parses it again for each run
        const int m_argc;
        char ** const m_argv;

    private:
        // set by the stop signal handler, the GUI timer quits, see signalQuit()
        static std::atomic<bool> s_quitSignal;
        static_assert(std::atomic<bool>::is_always_lock_free);

    public:
        // not owned, servergui's main() creates them, they survive the server's runs
        // the game core reads them too, the configure window and Launch change the config
        const ServerArgParser * const argParser;
        ServerConfigHolder    * const configHolder;

    public:
        // the ctor creates them, never deleted, FLTK manages their widgets, they live till the process ends as g_gui does
        // their ctors run while g_gui is still null and before g_server is created, must use neither
        ScriptWindow          * const scriptWindow;
        ProfilerWindow        * const profilerWindow;
        MainWindow            * const mainWindow;
        ServerPasswordWindow  * const passwordWindow;
        ServerConfigureWindow * const configureWindow;
        PodMonitorWindow      * const podMonitorWindow;
        ActorMonitorWindow    * const actorMonitorWindow;

    public:
        // GUI thread, starts FLTK's multithreading support, before any thread calls awake()
        ServerGUI(int, char *[], const ServerArgParser &, ServerConfigHolder &);

    public:
        // ServerObserver, any thread
        void onLog(int, const std::vector<std::string> &) override; // to the main window's log browser, trace lines skipped
        void onGameStopped() override;                              // notify(GameStopped{})
        void onException() override;                                // awake(AWAKEGUI_ABORT)

    public:
        // any thread
        void addCWLogString(uint32_t, int, const char *, const char *); // a line to a command window

    public:
        // any thread
        void notify(Notify);
        static void awake(int); // Fl::awake()

    public:
        // GUI thread, it returns when the GUI quits
        // EXIT_FAILURE: an actor thread failed, ServerHandle::wait() returned SVRERR_ABORTED, the process must end by std::_Exit()
        // EXIT_SUCCESS: the caller calls ServerHandle::wait() to free the server, a run left is stopped at once
        int mainLoop();

        // Quit menu and stop signal: a graceful stop first if the server is running, then quit, a second Quit quits at once
        void requestQuit();

    public:
        // any thread, a signal handler too, the GUI quits as by the Quit menu
        static void signalQuit();

        // GUI thread, true once per signalQuit()
        static bool takeQuitSignal();

    public:
        void regLuaExport(CommandLuaModule *, uint32_t); // the command windows' Lua functions

    private:
        void parseNotifyQ();
        void flushBrowser();
        void flushCWBrowser();
};
