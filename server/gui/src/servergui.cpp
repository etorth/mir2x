// the server's GUI, built with MIR2X_BUILD_SERVER only, see servergui.hpp

#include <mutex>
#include <string>
#include <vector>
#include <variant>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include "stdf.hpp"
#include "strf.hpp"
#include "uidsf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "fflerror.hpp"
#include "server.hpp"
#include "servergui.hpp"
#include "serverapi.hpp"
#include "mainwindow.hpp"
#include "scriptwindow.hpp"
#include "commandwindow.hpp"
#include "profilerwindow.hpp"
#include "podmonitorwindow.hpp"
#include "commandluamodule.hpp"
#include "actormonitorwindow.hpp"
#include "serverpasswordwindow.hpp"
#include "serverconfigurewindow.hpp"

extern ServerGUI *g_gui;
extern std::unique_ptr<Server> g_server;

// set by the stop signal handler, the GUI timer quits
// see signalQuit()
static std::atomic<bool> g_quitSignal {false};
static_assert(std::atomic<bool>::is_always_lock_free);

static void onTimer(void *)
{
    // a stop signal from the terminal quits like the Quit menu
    // main() lets the second one kill the process

    if(g_quitSignal.exchange(false)){
        if(g_server){
            g_server->addLog(LOGTYPE_INFO, "Received stop signal, quit server");
        }
        g_gui->requestQuit();
    }

    // send stop request to game world
    // the GUI thread is the server main thread

    getServerHandle()->poll();
    Fl::repeat_timeout(0.2, onTimer);
}

ServerGUI::ServerGUI(int argc, char *argv[], const ServerArgParser &argParserRef, ServerConfigHolder &configHolderRef)
    : m_argc(argc)
    , m_argv(argv)
    , argParser(&argParserRef)
    , configHolder(&configHolderRef)

    , scriptWindow      (new ScriptWindow         ())
    , profilerWindow    (new ProfilerWindow       ())
    , mainWindow        (new MainWindow           ())
    , passwordWindow    (new ServerPasswordWindow ())
    , configureWindow   (new ServerConfigureWindow())
    , podMonitorWindow  (new PodMonitorWindow     ())
    , actorMonitorWindow(new ActorMonitorWindow   ())
{
    // start FLTK multithreading support
    // for more details: https://www.fltk.org/doc-1.4/advanced.html
    Fl::lock();
}

void ServerGUI::onLog(int logType, const std::vector<std::string> &lines)
{
    if(logType == Log::LOGTYPEV_TRACE){
        return;
    }

    {
        const std::lock_guard<std::mutex> lockGuard(m_logLock);
        for(const auto &line: lines){
            m_logBuf.push_back((char)(logType));
            m_logBuf.insert(m_logBuf.end(), line.c_str(), line.c_str() + line.size() + 1); // add extra '\0'
        }
    }
    notify(FlushBrowser{});
}

void ServerGUI::onGameStopped()
{
    notify(GameStopped{});
}

void ServerGUI::onException()
{
    awake(AWAKEGUI_ABORT);
}

void ServerGUI::addCWLogString(uint32_t cwID, int logType, const char *prompt, const char *log)
{
    if(!str_haschar(prompt)){
        prompt = "";
    }

    if(cwID && (logType == 0 || logType == 1 || logType == 2)){
        // we should lock the internal buffer record
        // we won't assess any gui instance in this function
        {
            std::lock_guard<std::mutex> lockGuard(m_CWLogLock);
            m_CWLogBuf.insert(m_CWLogBuf.end(), (char *)(&cwID), (char *)(&cwID) + sizeof(cwID));
            m_CWLogBuf.push_back((char)(logType));

            const auto logString = to_cstr(log);
            m_CWLogBuf.insert(m_CWLogBuf.end(), prompt, prompt + std::strlen(prompt) + 1);
            m_CWLogBuf.insert(m_CWLogBuf.end(), logString, logString + std::strlen(logString) + 1);
        }
        notify(FlushCWBrowser{});
    }
}

int ServerGUI::mainLoop()
{
    Fl::add_timeout(0.2, onTimer);

    // gui event loop
    // Fl::wait() automatically calls Fl::unlock()
    while(Fl::wait() > 0){
        switch(const auto msg = to_d((uintptr_t)(Fl::thread_message()))){
            case AWAKEGUI_FLTK: // 0
                {
                    // FLTK will send 0 automatically
                    // to update the widgets and handle events
                    //
                    // if main loop or child thread need to flush
                    // call awake(AWAKEGUI_FLTK) to force Fl::wait() to terminate
                    break;
                }
            case AWAKEGUI_ABORT:
                {
                    // all threads call Server::propagateException() to propagate exception(s) caught, it wakes this loop by onException()
                    // wait() logs it and frees the server, show it and return to main(), which quits
                    hideMonitorWindows();
                    const auto handle = getServerHandle();
                    if(handle->wait() == SVRERR_ABORTED){
                        if(const auto error = handle->lastError(); error.empty()){
                            fl_alert("Fatal error");
                        }
                        else{
                            fl_alert("Fatal error: %s", error.c_str());
                        }
                        return EXIT_FAILURE;
                    }
                    break;
                }
            case AWAKEGUI_NOTIFY:
                {
                    // pase the gui requests in the queue
                    // notify() sends awake(AWAKEGUI_NOTIFY)
                    parseNotifyQ();
                    break;
                }
            case AWAKEGUI_EXIT:
                {
                    return EXIT_SUCCESS;
                }
            default:
                {
                    throw fflpanic("unknown Fl::thread_message(): {}", msg);
                }
        }
    }
    return EXIT_SUCCESS;
}

void ServerGUI::requestQuit()
{
    const auto handle = getServerHandle();
    switch(handle->queryStatus()){
        case SVRSTAT_RUNNING:
        case SVRSTAT_STOPPING:
            {
                if(!m_quitOnGameStopped){
                    m_quitOnGameStopped = true;
                    handle->requestStop();
                    g_server->addLog(LOGTYPE_INFO, "Stopping server before quit, quit again to quit at once");
                    return;
                }

                // main() calls wait()
                // it doesn't wait for the game world
                handle->requestStop(true);
                break;
            }
        default:
            {
                break;
            }
    }
    awake(AWAKEGUI_EXIT);
}

void ServerGUI::hideMonitorWindows()
{
    actorMonitorWindow->hideAll();
    podMonitorWindow->hideAll();
}

void ServerGUI::signalQuit()
{
    g_quitSignal = true;
}

void ServerGUI::awake(int message)
{
    Fl::awake((void *)(uintptr_t)(message));
}

void ServerGUI::notify(Notify notify)
{
    // the queue keeps the order sent, awake(AWAKEGUI_NOTIFY) wakes the GUI loop to run parseNotifyQ()
    {
        std::lock_guard<std::mutex> lockGuard(m_notifyLock);
        m_notifyQ.push(std::move(notify));
    }
    awake(AWAKEGUI_NOTIFY);
}

void ServerGUI::parseNotifyQ()
{
    while(true){
        Notify notify;
        {
            std::lock_guard<std::mutex> lockGuard(m_notifyLock);
            if(m_notifyQ.empty()){
                break;
            }

            notify = std::move(m_notifyQ.front());
            m_notifyQ.pop();
        }

        std::visit(stdf::VarDispatcher
        {
            [this](const FlushBrowser &)
            {
                flushBrowser();
            },

            [this](const FlushCWBrowser &)
            {
                flushCWBrowser();
            },

            [this](const ExitCW &exitCW)
            {
                if(exitCW.cwid){
                    mainWindow->DeleteCommandWindow(to_d(exitCW.cwid));
                }
            },

            [this](const GameStopped &)
            {
                // workers only use the non-blocking Fl::awake(), the GUI thread can join them
                // wait() returns at once, it frees the server, an actor exception is handled by AWAKEGUI_ABORT
                const auto handle = getServerHandle();
                if(handle->wait() != SVRERR_NONE){
                    hideMonitorWindows();
                    return;
                }

                MainWindow::setLaunched(false);
                if(m_quitOnGameStopped){
                    awake(AWAKEGUI_EXIT);
                    return;
                }

                // a new server for the next run, the config survives
                if(handle->initialize(m_argc, m_argv, {.observer = this, .configHolder = configHolder}) != SVRERR_NONE){
                    fl_alert("Failed to restart server: %s", handle->lastError().c_str());
                    awake(AWAKEGUI_EXIT);
                    return;
                }
                g_server->addLog(LOGTYPE_INFO, "Server stopped and restarted, it can launch again");
            },
        }, notify);
    }
}

void ServerGUI::flushBrowser()
{
    std::lock_guard<std::mutex> stLockGuard(m_logLock);
    {
        auto nCurrLoc = (size_t)(0);
        while(nCurrLoc < m_logBuf.size()){
            mainWindow->addLog(to_d(m_logBuf[nCurrLoc]), &(m_logBuf[nCurrLoc + 1]));
            nCurrLoc += (1 + 1 + std::strlen(&(m_logBuf[nCurrLoc + 1])));
        }
        m_logBuf.clear();
    }
}

void ServerGUI::flushCWBrowser()
{
    std::lock_guard<std::mutex> stLockGuard(m_CWLogLock);
    {
        // internal structure of CWLogBuf:
        // [xxxx][x][..0][....0][xxxx][x][..0][....0] ....
        //
        // [xxxx]  : CWID
        // [x]     : LogType: 0 ~ 2
        // [..0]   : szPrompt
        // [....0] : szLogInfo

        size_t nCurrLoc = 0;
        while(nCurrLoc < m_CWLogBuf.size()){
            uint32_t nCWID = 0;
            std::memcpy(&nCWID, &(m_CWLogBuf[nCurrLoc]), sizeof(nCWID));

            auto nInfoLen0 = std::strlen(&(m_CWLogBuf[nCurrLoc + sizeof(nCWID) + 1]));
            auto nInfoLen1 = std::strlen(&(m_CWLogBuf[nCurrLoc + sizeof(nCWID) + 1 + nInfoLen0 + 1]));

            auto pInfo0 = &(m_CWLogBuf[nCurrLoc + sizeof(nCWID) + 1]);
            auto pInfo1 = &(m_CWLogBuf[nCurrLoc + sizeof(nCWID) + 1 + nInfoLen0 + 1]);

            mainWindow->addCWLogString(nCWID, to_d(m_CWLogBuf[nCurrLoc + sizeof(nCWID)]), pInfo0, pInfo1);
            nCurrLoc += (sizeof(nCWID) + 1 + nInfoLen0 + 1 + nInfoLen1 + 1);
        }
        m_CWLogBuf.clear();
    }
}

void ServerGUI::regLuaExport(CommandLuaModule *modulePtr, uint32_t nCWID)
{
    if(!(modulePtr && nCWID)){
        throw fflpanic("invalid argument: module = {:p}, window ID = {}", to_cvptr(modulePtr), nCWID);
    }

    // register command quit
    // exit current command window and free all related resource
    modulePtr->bindFunction("quit", [this, nCWID]()
    {
        // 1. show exiting messages
        addCWLogString(nCWID, 0, "> ", "Command window is requested to exit now...");

        // 2. flush command windows
        //    we need to flush message before exit the command window
        //    otherwise next created command window may get them if it uses the same CWID
        notify(FlushCWBrowser{});
        notify(ExitCW
        {
            .cwid = nCWID,
        });
    });

    // register command addCWLogString
    // print one line in command window, won't add message to log system
    modulePtr->bindFunction("addCWLogString", [this, nCWID](sol::object logType, sol::object prompt, sol::object logInfo)
    {
        if(true
                && logType.is<int>()
                && prompt.is<std::string>()
                && logInfo.is<std::string>()){
            addCWLogString(nCWID, logType.as<int>(), prompt.as<std::string>().c_str(), logInfo.as<std::string>().c_str());
            return;
        }

        // invalid argument provided
        addCWLogString(nCWID, 2, ">>> ", "addCWLogString(logType: int, prompt: string, logInfo: string)");
    });

    // register command countMonster(monsterID, mapID)
    modulePtr->bindFunction("countMonster", [this, nCWID](int nMonsterID, int nMapID) -> lua_Integer
    {
        if(nMonsterID <= 0){
            addCWLogString(nCWID, 2, ">>> ", "countMonster(MonsterID: int, mapID: int) failed: invalid argument: MonsterID");
            return -1;
        }

        if(nMapID <= 0){
            addCWLogString(nCWID, 2, ">>> ", "countMonster(MonsterID: int, mapID: int) failed: invalid argument: MapID");
            return -1;
        }

        auto nRet = g_server->getMonsterCount(to_u32(nMonsterID), uidsf::getBaseMapUID(nMapID));
        if(!nRet.has_value()){
            addCWLogString(nCWID, 2, ">>> ", "countMonster(MonsterID: int, mapID: int) failed");
            return -1;
        }

        return (lua_Integer)(nRet.value());
    });

    // register command addMonster
    // will support add monster by monster name and map name
    // here we need to register a function to do the monster creation
    //      1. fnAddMonster(sol::variadic_args stVariadicArgs)
    //      2. fnAddMonster(int nMonsterID, int nMapID, sol::variadic_args stVariadicArgs)
    // I want to use method-1 in future, method-2 is more readable but can't handle the parameter issue:
    //      for i in mapList()
    //      do
    //          addMonster(i)
    //      end
    // here we get an exception from lua caught by sol2: ``std::bad_alloc"
    // but we want more detailed information like print the function usage out
    modulePtr->bindFunction("addMonster", [this, nCWID](int nMonsterID, int nMapID, sol::variadic_args stVariadicArgs) -> bool
    {
        auto fnPrintUsage = [this, nCWID]()
        {
            addCWLogString(nCWID, 2, ">>> ", "addMonster(MonsterID: int, mapID: int)");
            addCWLogString(nCWID, 2, ">>> ", "addMonster(MonsterID: int, mapID: int, X: int, Y: int)");
            addCWLogString(nCWID, 2, ">>> ", "addMonster(MonsterID: int, mapID: int, X: int, Y: int, Random: bool)");
        };

        std::vector<sol::object> stArgList(stVariadicArgs.begin(), stVariadicArgs.end());
        switch(stArgList.size()){
            case 0:
                {
                    return g_server->addMonster(to_u32(nMonsterID), to_u32(nMapID), -1, -1, false);
                }
            case 1:
                {
                    fnPrintUsage();
                    return false;
                }
            case 2:
                {
                    if(true
                            && stArgList[0].is<int>()
                            && stArgList[1].is<int>()){
                        return g_server->addMonster(to_u32(nMonsterID), to_u32(nMapID), stArgList[0].as<int>(), stArgList[1].as<int>(), false);
                    }
                    else{
                        fnPrintUsage();
                        return false;
                    }
                }
            case 3:
                {
                    if(true
                            && stArgList[0].is<int >()
                            && stArgList[1].is<int >()
                            && stArgList[2].is<bool>()){
                        return g_server->addMonster(to_u32(nMonsterID), to_u32(nMapID), stArgList[0].as<int>(), stArgList[1].as<int>(), stArgList[2].as<bool>());
                    }
                    else{
                        fnPrintUsage();
                        return false;
                    }
                }
            default:
                {
                    fnPrintUsage();
                    return false;
                }
        }
    });

    // register command mapList
    // return a table (userData) to lua for ipairs() check
    modulePtr->bindFunction("getMapIDList", [](sol::this_state stThisLua)
    {
        return sol::make_object(sol::state_view(stThisLua), g_server->getMapList());
    });

    modulePtr->bindFunction("loadMap", [](sol::object mapName)
    {
        const auto mapID = [&mapName]() -> uint32_t
        {
            if(mapName.is<std::string>()) return DBCOM_MAPID(mapName.as<std::string>().c_str());
            if(mapName.is<lua_Integer>()) return static_cast<uint32_t>(mapName.as<lua_Integer>());
            throw fflpanic("invalid sol::object type");
        }();

        fflassert(mapID);
        return g_server->loadBaseMap(mapID);
    });

    modulePtr->bindFunction("getCWID", [nCWID]() -> int
    {
        return nCWID;
    });

    modulePtr->bindFunction("history", [nCWID, this]()
    {
        for(const auto &s: mainWindow->getCWHistory(nCWID)){
            if(!s.empty()){
                addCWLogString(nCWID, 0, "> ", s.c_str());
            }
        }
    });

    constexpr static unsigned char luaScript []
    {
        #embed "server.lua" suffix(,)
        '\0'
    };
    modulePtr->pfrCheck(modulePtr->execRawString(to_rawcstr(luaScript)));
}
