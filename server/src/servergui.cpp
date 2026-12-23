// the server's GUI side, built with MIR2X_BUILD_SERVER_GUI only
// the windows show what these flush, a slave or a server built without the GUI has none of them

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
#include "uidsf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "fflerror.hpp"
#include "server.hpp"
#include "mainwindow.hpp"
#include "commandwindow.hpp"
#include "commandluamodule.hpp"

extern std::unique_ptr<Server> g_server;
extern MainWindow *g_mainWindow;

namespace
{
    void checkStopSignal(void *)
    {
        // handles the first signal only, onStopSignal() lets the second one kill the process
        if(Server::stopSignaled()){
            g_server->addLog(LOGTYPE_INFO, "Received stop signal, quit server");
            g_server->requestQuit();
        }
        else{
            Fl::repeat_timeout(0.2, checkStopSignal);
        }
    }
}

int Server::runGUILoop()
{
    // a stop signal from the terminal quits like the Quit menu, see onStopSignal()
    Fl::add_timeout(0.2, checkStopSignal);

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
                    // call awakeGUI(AWAKEGUI_FLTK) to force Fl::wait() to terminate
                    break;
                }
            case AWAKEGUI_ABORT:
                {
                    // propagate all exceptions to main thread
                    // then log it in main thread, show it and return to main(), which ends the server
                    //
                    // won't handle exception in threads
                    // all threads need to call awakeGUI(AWAKEGUI_ABORT) to propagate exception(s) caught, see propagateException()
                    try{
                        g_server->checkException();
                    }
                    catch(const std::exception &e){
                        std::string firstExceptStr;
                        g_server->logException(e, &firstExceptStr);

                        if(firstExceptStr.empty()){
                            fl_alert("Fatal error");
                        }
                        else{
                            fl_alert("Fatal error: %s", firstExceptStr.c_str());
                        }
                        return EXIT_FAILURE;
                    }
                    break;
                }
            case AWAKEGUI_NOTIFY:
                {
                    // pase the gui requests in the queue
                    // notifyGUI() sends awakeGUI(AWAKEGUI_NOTIFY)
                    g_server->parseNotifyGUIQ();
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

void Server::requestQuit()
{
    if(!m_quitOnGameStopped && requestStop()){
        m_quitOnGameStopped = true;
        addLog(LOGTYPE_INFO, "Stopping server before quit, quit again to quit at once");
        return;
    }
    awakeGUI(AWAKEGUI_EXIT);
}

void Server::awakeGUI(int message)
{
    Fl::awake((void *)(uintptr_t)(message));
}

void Server::notifyGUI(GUINotify notify)
{
    // the queue keeps the order sent, awakeGUI(AWAKEGUI_NOTIFY) wakes the GUI loop to run parseNotifyGUIQ()
    {
        std::lock_guard<std::mutex> lockGuard(m_notifyGUILock);
        m_notifyGUIQ.push(std::move(notify));
    }
    awakeGUI(AWAKEGUI_NOTIFY);
}

void Server::parseNotifyGUIQ()
{
    while(true){
        GUINotify notify;
        {
            std::lock_guard<std::mutex> lockGuard(m_notifyGUILock);
            if(m_notifyGUIQ.empty()){
                break;
            }

            notify = std::move(m_notifyGUIQ.front());
            m_notifyGUIQ.pop();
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

            [](const ExitCW &exitCW)
            {
                if(exitCW.cwid){
                    g_mainWindow->DeleteCommandWindow(to_d(exitCW.cwid));
                }
            },

            [this](const GameStopped &)
            {
                // workers only use the non-blocking Fl::awake()
                // the GUI thread can join them

                stop();
                if(m_quitOnGameStopped){
                    awakeGUI(AWAKEGUI_EXIT);
                    return;
                }

                prepareLaunch();
                MainWindow::setLaunched(false);
                addLog(LOGTYPE_INFO, "Server stopped, it can launch again");
            },
        }, notify);
    }
}

void Server::flushBrowser()
{
    std::lock_guard<std::mutex> stLockGuard(m_logLock);
    {
        auto nCurrLoc = (size_t)(0);
        while(nCurrLoc < m_logBuf.size()){
            g_mainWindow->addLog(to_d(m_logBuf[nCurrLoc]), &(m_logBuf[nCurrLoc + 1]));
            nCurrLoc += (1 + 1 + std::strlen(&(m_logBuf[nCurrLoc + 1])));
        }
        m_logBuf.clear();
    }
}

void Server::flushCWBrowser()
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

            g_mainWindow->addCWLogString(nCWID, to_d(m_CWLogBuf[nCurrLoc + sizeof(nCWID)]), pInfo0, pInfo1);
            nCurrLoc += (sizeof(nCWID) + 1 + nInfoLen0 + 1 + nInfoLen1 + 1);
        }
        m_CWLogBuf.clear();
    }
}

void Server::regLuaExport(CommandLuaModule *modulePtr, uint32_t nCWID)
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
        notifyGUI(FlushCWBrowser{});
        notifyGUI(ExitCW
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

        auto nRet = getMonsterCount(to_u32(nMonsterID), uidsf::getBaseMapUID(nMapID));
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
                    return addMonster(to_u32(nMonsterID), to_u32(nMapID), -1, -1, false);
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
                        return addMonster(to_u32(nMonsterID), to_u32(nMapID), stArgList[0].as<int>(), stArgList[1].as<int>(), false);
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
                        return addMonster(to_u32(nMonsterID), to_u32(nMapID), stArgList[0].as<int>(), stArgList[1].as<int>(), stArgList[2].as<bool>());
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
    modulePtr->bindFunction("getMapIDList", [this](sol::this_state stThisLua)
    {
        return sol::make_object(sol::state_view(stThisLua), getMapList());
    });

    modulePtr->bindFunction("loadMap", [this](sol::object mapName)
    {
        const auto mapID = [&mapName]() -> uint32_t
        {
            if(mapName.is<std::string>()) return DBCOM_MAPID(mapName.as<std::string>().c_str());
            if(mapName.is<lua_Integer>()) return static_cast<uint32_t>(mapName.as<lua_Integer>());
            throw fflpanic("invalid sol::object type");
        }();

        fflassert(mapID);
        return loadBaseMap(mapID);
    });

    modulePtr->bindFunction("getCWID", [nCWID]() -> int
    {
        return nCWID;
    });

    modulePtr->bindFunction("history", [nCWID, this]()
    {
        for(const auto &s: g_mainWindow->getCWHistory(nCWID)){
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
