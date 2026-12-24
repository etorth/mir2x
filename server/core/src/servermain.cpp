#include <mutex>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <cstdlib>
#include <iostream>
#include <optional>
#include "log.hpp"
#include "argf.hpp"
#include "server.hpp"
#include "totype.hpp"
#include "fflerror.hpp"
#include "raiitimer.hpp"
#include "peerconfig.hpp"
#include "serverconfig.hpp"
#include "servermain.hpp"
#include "serverobserver.hpp"
#include "serverargparser.hpp"

// owns all server modules, see Server
// the handle creates and frees it, a failed run keeps it, the process then ends by std::_Exit() without destroying it
std::unique_ptr<Server> g_server = nullptr;

namespace
{
    class ServerHandleImpl final: public ServerHandle
    {
        private:
            // a stop request, set by a signal handler too
            enum StopRequestType: int
            {
                STOPREQ_NONE     = 0,
                STOPREQ_GRACEFUL = 1,
                STOPREQ_FORCE    = 2,
            };

        private:
            std::atomic<int> m_status {SVRSTAT_NOTSTARTED};
            std::atomic<int> m_stopRequest {STOPREQ_NONE};

            static_assert(std::atomic<int>::is_always_lock_free);

        private:
            mutable std::mutex m_errorLock;
            std::string m_lastError;

        private:
            // server main thread only
            std::thread::id m_mainThreadID;
            ServerObserver *m_observer = nullptr;

            // g_server keeps pointers to them, a failed run keeps g_server and never frees them
            std::unique_ptr<ServerArgParser> m_argParser;
            std::unique_ptr<ServerConfigHolder> m_configHolder; // master only, nullptr if the caller gives its own

#if MIR2X_PLATFORM_ANDROID
        private:
            AAssetManager *m_assetManager = nullptr;
#endif

        public:
            int start(int argc, char *argv[], ServerObserver *observer, ServerConfigHolder *configHolder) override
            {
                if(int expected = SVRSTAT_NOTSTARTED; !m_status.compare_exchange_strong(expected, SVRSTAT_STARTING)){
                    return SVRERR_BUSY;
                }

                m_mainThreadID = std::this_thread::get_id();
                m_observer = observer;
                setLastError({});

                try{
                    m_argParser = std::make_unique<ServerArgParser>(argf::parser(argc, argv));
                    if(m_argParser->disableProfiler){
                        logDisableProfiler();
                    }

                    const ServerConfigHolder *configHolderPtr = nullptr;
                    if(!m_argParser->slave){
                        if(configHolder){
                            configHolderPtr = configHolder;
                        }
                        else{
                            m_configHolder = std::make_unique<ServerConfigHolder>(makeServerConfig(*m_argParser));
                            configHolderPtr = m_configHolder.get();
                        }
                    }

                    g_server = std::make_unique<Server>(*m_argParser, configHolderPtr, observer);
#if MIR2X_PLATFORM_ANDROID
                    g_server->assetManager = m_assetManager;
#endif
                    g_server->log = std::make_unique<Log>("mir2x-server-v0.1", m_argParser->logDir.empty() ? LOG_PATH : m_argParser->logDir.c_str());

                    if(m_argParser->slave){
                        g_server->peerConfig = std::make_unique<PeerConfig>();
                    }

                    g_server->prepareLaunch();
                    m_status = SVRSTAT_READY;
                    return SVRERR_NONE;
                }
                catch(...){
                    logError("Failed to start server", std::current_exception());
                    return cleanupAfterError(SVRSTAT_NOTSTARTED);
                }
            }

            int launch() override
            {
                if(m_status.load() != SVRSTAT_READY){
                    return SVRERR_BUSY;
                }

                checkMainThread();

                // a slave runs once its master connects, the master launches the slave's pool
                if(m_argParser->slave){
                    m_status = SVRSTAT_RUNNING;
                    return SVRERR_NONE;
                }

                if(m_stopRequest.load() != STOPREQ_NONE){
                    g_server->addLog(LOGTYPE_INFO, "Server is requested to stop, not launched");
                    return SVRERR_NONE;
                }

                m_status = SVRSTAT_STARTING;
                setLastError({});

                try{
                    g_server->launch();
                    m_status = SVRSTAT_RUNNING;
                    return SVRERR_NONE;
                }
                catch(...){
                    logError("Failed to launch server", std::current_exception());
                    return cleanupAfterError(SVRSTAT_READY);
                }
            }

            int poll() override
            {
                if(const auto status = m_status.load(); status != SVRSTAT_RUNNING){
                    return status;
                }

                checkMainThread();

                // a slave has no ServiceCore, its requestStop() fails, its pool is stopped directly
                if(m_stopRequest.load() != STOPREQ_NONE && !g_server->stopRequested()){
                    g_server->addLog(LOGTYPE_INFO, "Stop requested, stopping server");
                    if(!g_server->requestStop()){
                        g_server->addLog(LOGTYPE_WARNING, "Server is not running, stop actor pool directly");
                        m_stopRequest = STOPREQ_FORCE;
                    }
                }

                // also a stop not requested through the handle, e.g. by a GM in the game
                if(g_server->stopRequested()){
                    m_status = SVRSTAT_STOPPING;
                }
                return m_status.load();
            }

            int wait() override
            {
                switch(m_status.load()){
                    case SVRSTAT_NOTSTARTED: return SVRERR_NONE;
                    case SVRSTAT_ABORTED   : return SVRERR_ABORTED;
                    default                : break;
                }

                checkMainThread();
                if(m_status.load() != SVRSTAT_READY){
                    constexpr uint64_t stopTimeout = 120;
                    std::optional<hres_timer> stopTimer;

                    while(true){
                        if(g_server->hasException()){
                            return abortRun();
                        }

                        poll();
                        if(m_stopRequest.load() == STOPREQ_FORCE){
                            g_server->addLog(LOGTYPE_INFO, "Server is requested to stop at once, stop actor pool directly");
                            break;
                        }

                        if(g_server->gameStopped()){
                            break;
                        }

                        if(g_server->stopRequested() && !stopTimer.has_value()){
                            stopTimer.emplace();
                        }

                        if(stopTimer.has_value() && stopTimer->diff_sec() > stopTimeout){
                            g_server->addLog(LOGTYPE_WARNING, "Server stop timed out after %llu seconds, stop actor pool directly", to_llu(stopTimeout));
                            break;
                        }

                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                }

                try{
                    g_server->stop();
                    g_server.reset();
                }
                catch(...){
                    logError("Failed to stop server", std::current_exception());
                    return abortRun();
                }

                m_argParser.reset();
                m_configHolder.reset();

                // the request was for this run, the next run starts without one
                // not cleared at start(): a request sent before the thread reached start() would be lost
                m_stopRequest = STOPREQ_NONE;
                m_status = SVRSTAT_NOTSTARTED;
                return SVRERR_NONE;
            }

        public:
            void requestStop(bool force) override
            {
                if(force){
                    m_stopRequest = STOPREQ_FORCE;
                }
                else{
                    int expected = STOPREQ_NONE;
                    m_stopRequest.compare_exchange_strong(expected, STOPREQ_GRACEFUL);
                }
            }

        public:
            int queryStatus() const override
            {
                return m_status.load();
            }

            std::string lastError() const override
            {
                const std::lock_guard<std::mutex> lockGuard(m_errorLock);
                return m_lastError;
            }

#if MIR2X_PLATFORM_ANDROID
        public:
            void setAssetManager(AAssetManager *assetManager) override
            {
                m_assetManager = assetManager;
            }
#endif

        private:
            void checkMainThread() const
            {
                fflassert(std::this_thread::get_id() == m_mainThreadID, "call it in the thread which called start()");
            }

            void setLastError(std::string error)
            {
                const std::lock_guard<std::mutex> lockGuard(m_errorLock);
                m_lastError = std::move(error);
            }

            void addErrorLine(const std::string &line)
            {
                if(g_server && g_server->log){
                    g_server->addLog(LOGTYPE_WARNING, "%s", line.c_str());
                }
                else if(m_observer){
                    m_observer->onLog(Log::LOGTYPEV_WARNING, {line});
                }
                else{
                    std::cerr << line << std::endl;
                }
            }

            void logError(const char *prefix, std::exception_ptr eptr)
            {
                std::string error;
                try{
                    std::rethrow_exception(eptr);
                }
                catch(const std::exception &e){
                    error = e.what();
                }
                catch(...){
                    error = "unknown exception";
                }

                addErrorLine(std::string(prefix) + ": " + error);
                setLastError(std::move(error));
            }

            int abortRun()
            {
                // an actor thread failed: its state may be broken, the server is kept and never freed
                if(g_server && g_server->hasException()){
                    try{
                        g_server->checkException();
                    }
                    catch(const std::exception &e){
                        std::string firstExceptStr;
                        g_server->logException(e, &firstExceptStr);
                        setLastError(std::move(firstExceptStr));
                    }
                }

                m_argParser.release();
                m_configHolder.release();
                m_status = SVRSTAT_ABORTED;
                return SVRERR_ABORTED;
            }

            int cleanupAfterError(int status)
            {
                // an exception in the server main thread, e.g. a startup failure, leaves the actor threads sound
                // stop the pool, a launch failure creates the next one, a start failure frees the server
                if(g_server){
                    if(g_server->hasException()){
                        return abortRun();
                    }

                    try{
                        g_server->stop();
                        if(status == SVRSTAT_READY){
                            g_server->prepareLaunch();
                        }
                        else{
                            g_server.reset();
                        }
                    }
                    catch(...){
                        logError("Failed to clean up server", std::current_exception());
                        return abortRun();
                    }
                }

                if(status == SVRSTAT_NOTSTARTED){
                    m_argParser.reset();
                    m_configHolder.reset();
                    m_stopRequest = STOPREQ_NONE;
                }

                m_status = status;
                return SVRERR_FAILED;
            }
    };
}

ServerHandle *getServerHandle()
{
    static auto handle = new ServerHandleImpl();
    return handle;
}
