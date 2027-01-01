// the public API of the server core: a program links the core and includes only this header to run a server, e.g. the headless server, servergui, the client
// one server per process, its main thread is the caller's thread, the core runs no thread of its own for it
// the caller drives the server through ServerHandle, it never touches the game world directly, a ServerObserver gets its log and events

#pragma once
#include <string>
#include <vector>
#include "platform.hpp"

class ServerConfigHolder;

#if MIR2X_PLATFORM_ANDROID
struct AAssetManager;
#endif

// results of ServerHandle::initialize(), launch() and wait()
enum ServerErrorType: int
{
    SVRERR_NONE    = 0, // done, after wait(): the server stopped and is freed, initialize() can run again
    SVRERR_FAILED  = 1, // initialize() or launch() failed and cleaned up, the error is logged, see lastError()
    SVRERR_ABORTED = 2, // an actor thread failed, the server is stopped and freed without a graceful stop, initialize() can run again, see lastError()
    SVRERR_BUSY    = 3, // called in the wrong status, e.g. initialize() while a server is initialized, nothing done
};

// ServerHandle::queryStatus()
enum ServerStatusType: int
{
    SVRSTAT_NOTSTARTED = 0, // no server, initialize() can run
    SVRSTAT_STARTING   = 1, // inside initialize() or launch(), loading
    SVRSTAT_READY      = 2, // initialized, not launched: no game world, no client port
    SVRSTAT_RUNNING    = 3, // launched, the client port is open
    SVRSTAT_STOPPING   = 4, // a stop request reached the game world, it is being removed
    SVRSTAT_ABORTED    = 5, // no server, the last run ended by SVRERR_ABORTED, initialize() can run
};

// who manages the game from outside the core, e.g. the server GUI, the core never knows which one
// ServerHandle::initialize() passes it to the Server ctor, nullptr for none: Server then prints its log lines to the terminal
//
// Server calls it from any thread: actor threads, the net thread, the main thread
// an observer only queues the event and wakes the server main thread, the thread which called ServerHandle::initialize()
// it never calls back into Server or ServerHandle there, e.g. ServerHandle::wait() on an actor thread would join that thread itself
class ServerObserver
{
    public:
        // every line Server::addLog() and Server::addFatal() write to the log file, trace lines included
        // logType is a Log::LOGTYPEV_XXX, the observer picks the lines it shows
        virtual void onLog(int logType, const std::vector<std::string> &lines) = 0;

        // a stop request removed the game world, the server main thread calls ServerHandle::wait(), it returns at once and frees the server
        virtual void onGameStopped() = 0;

        // an actor thread failed, the server main thread calls ServerHandle::wait(), it logs the exception, frees the server and returns SVRERR_ABORTED
        virtual void onException() = 0;

    protected:
        // Server doesn't own it, it's never deleted through this type
        ~ServerObserver() = default;
};

// platform hook for the server's LAN discovery, e.g. Android holds a WifiManager.MulticastLock while replies are enabled
// the server calls it from its net/actor threads, nullptr means no platform action
class ServerLanDiscover
{
    public:
        // returns the device name advertised in LAN discovery replies, empty if unavailable
        virtual std::string getDeviceName() const = 0;
        virtual void setLanDiscover(bool) = 0;
        virtual ~ServerLanDiscover() = default;
};

class ServerHandle
{
    public:
        struct InitArgs final
        {
            // gets the log lines and events, nullptr prints the log lines to the terminal
            ServerObserver *observer = nullptr;

            // a master's config, nullptr creates it from the command line, the caller's must outlive the run, e.g. servergui changes it while the server runs
            ServerConfigHolder *configHolder = nullptr;

            // platform-specific LAN discovery controller, e.g. Android MulticastLock
            // not owned, it must outlive the run, nullptr if the platform needs no LAN discovery hook
            ServerLanDiscover *lanDiscover = nullptr;

#if MIR2X_PLATFORM_ANDROID
            // the APK's assets, the map and the scripts may be inside, it must stay valid till the process ends, nullptr if the server reads no asset
            AAssetManager *assetManager = nullptr;
#endif
        };

    public:
        // server main thread: the thread calling initialize(), the same thread calls launch(), poll() and wait()
        // never an actor thread, never from a ServerObserver callback

        // parses the command line, creates the server and its modules, loads nothing yet
        // SVRERR_NONE: SVRSTAT_READY
        virtual int initialize(int, char *[], InitArgs) = 0;

        // loads the map and the database, launches the game world and opens the client port
        // a slave launches when its master connects, this only marks it running
        // a stop requested before it doesn't launch, it stays SVRSTAT_READY
        // SVRERR_NONE: SVRSTAT_RUNNING, SVRERR_FAILED: cleaned up, SVRSTAT_READY again, it can launch again
        virtual int launch() = 0;

        // non-blocking, for a main thread running its own loop, e.g. servergui
        // passes a stop request to the game world, returns queryStatus()
        virtual int poll() = 0;

        // blocking, polls till the run ends: the game world is removed after a stop request, or an actor thread failed
        // after a stop request it waits 120 seconds for the game world at most
        // then stops the pool and frees the server, SVRSTAT_NOTSTARTED, initialize() can run again
        // returns at once if the run already ended, e.g. after ServerObserver::onGameStopped(), or for a server not launched
        // it does the cleanup in both cases, the result tells how the run ended
        // SVRERR_NONE: a normal stop, SVRERR_ABORTED: an actor thread failed, SVRSTAT_ABORTED, initialize() can run again too
        virtual int wait() = 0;

    public:
        // any thread, a signal handler too
        // graceful: players log out and the game world is removed in order, then wait() returns
        // force: wait() doesn't wait for the game world, it stops the pool at once
        // a request lasts till the run ends, a request before launch() stops launch(), the next run starts without one
        virtual void requestStop(bool force = false) = 0;

    public:
        // any thread
        virtual int queryStatus() const = 0;
        virtual std::string lastError() const = 0; // the first line of the last failure, empty if none

    protected:
        // owned by the core, never deleted
        ~ServerHandle() = default;
};

// the handle of the server of this process, created at the first call, never deleted
ServerHandle *getServerHandle();
