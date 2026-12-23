#include <thread>
#include <chrono>
#include <vector>
#include <string>
#include <cstring>
#include <cstdarg>
#include <cstdlib>
#include <cinttypes>
#include <climits>
#include <csignal>
#include <optional>

#include "log.hpp"
#include "jobf.hpp"
#include "colorf.hpp"
#include "dbpod.hpp"
#include "chatdb.hpp"
#include "inventorydb.hpp"
#include "dbcomid.hpp"
#include "totype.hpp"
#include "filesys.hpp"
#include "message.hpp"
#include "monster.hpp"
#include "uidf.hpp"
#include "uidsf.hpp"
#include "mapbindb.hpp"
#include "fflerror.hpp"
#include "serdesmsg.hpp"
#include "actorpool.hpp"
#include "peerconfig.hpp"
#include "syncdriver.hpp"
#include "server.hpp"
#include "dispatcher.hpp"
#include "servicecore.hpp"
#include "serverargparser.hpp"
#include "serverconfig.hpp"
#include "platform.hpp"

#if MIR2X_PLATFORM_ANDROID
#include "zsdbassetreader.hpp"
#endif

extern std::unique_ptr<Server> g_server;

namespace
{
    volatile std::sig_atomic_t g_stopSignal = 0;
}

Server:: Server() = default;
Server::~Server() = default;

bool Server::hasGUI()
{
#ifdef MIR2X_BUILD_SERVER_GUI
    return !g_server->argParser->slave;
#else
    return false;
#endif
}

#ifndef MIR2X_BUILD_SERVER_GUI
void Server::notifyGUI(GUINotify)
{
    // no window to notify, the GUI build's is in servergui.cpp
}
#endif

void Server::addFatal(const char *format, ...)
{
    std::string s;
    str_format(format, s);

    std::string logLine;
    std::stringstream errStream(s);
    std::vector<std::string> multiLine;

    while(std::getline(errStream, logLine, '\n')){
        multiLine.push_back(std::move(logLine));
    }

    if(hasGUI()){
        {
            const std::lock_guard<std::mutex> lockGuard(m_logLock);
            for(const auto &line: multiLine){
                m_logBuf.push_back((char)(Log::LOGTYPEV_FATAL));
                m_logBuf.insert(m_logBuf.end(), line.c_str(), line.c_str() + line.size() + 1); // add extra '\0'
            }
        }
        notifyGUI(FlushBrowser{});
    }

    for(size_t i = 0; i + 1 < multiLine.size(); ++i){
        log->addLog(LOGTYPE_FATAL, "%s", multiLine.at(i).c_str());
        if(!hasGUI()){
            std::cerr << multiLine.at(i) << std::endl;
        }
    }

    std::cerr << multiLine.back() << std::endl;
    log->addFatal("%s", multiLine.back().c_str());
}

void Server::addLog(const Log::LogTypeLoc &typeLoc, const char *format, ...)
{
    std::string s;
    str_format(format, s);

    std::string logLine;
    std::stringstream errStream(s);
    std::vector<std::string> multiLine;

    while(std::getline(errStream, logLine, '\n')){
        multiLine.push_back(std::move(logLine));
    }

    if(hasGUI()){
        if(const int logType = std::get<0>(typeLoc); logType != Log::LOGTYPEV_TRACE){
            {
                const std::lock_guard<std::mutex> lockGuard(m_logLock);
                for(const auto &line: multiLine){
                    m_logBuf.push_back((char)(logType));
                    m_logBuf.insert(m_logBuf.end(), line.c_str(), line.c_str() + line.size() + 1); // add extra '\0'
                }
            }
            notifyGUI(FlushBrowser{});
        }
    }

    for(const auto &line: multiLine){
        log->addLog(typeLoc, "%s", line.c_str());
        if(!hasGUI()){
            std::cout << line << std::endl;
        }
    }
}

void Server::addCWLogString(uint32_t cwID, int logType, const char *prompt, const char *log)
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
        notifyGUI(FlushCWBrowser{});
    }
}

bool Server::hasDatabase() const
{
    return dbPod->createQuery(u8R"###(select name from sqlite_master where type='table')###").executeStep();
}

bool Server::hasCharacter(const char *charName) const
{
    if(!str_haschar(charName)){
        throw fflpanic("invalid char name: {}", to_cstr(charName));
    }
    return dbPod->createQuery(u8R"###(select fld_dbid from tbl_char where fld_name = '%s')###", charName).executeStep();
}

int Server::createAccount(const char *id, const char *password)
{
    if(!(str_haschar(id) && (str_haschar(password)))){
        throw fflpanic("bad account: id = {}, password = {}", to_cstr(id), to_cstr(password));
    }

    if(!hasDatabase()){
        throw fflpanic("no available database");
    }

    if(dbPod->createQuery(u8R"###(select fld_account from tbl_account where fld_account ='%s')###", id).executeStep()){
        return CRTACCERR_ACCOUNTEXIST;
    }

    dbPod->exec(u8R"###(insert into tbl_account(fld_account, fld_password) values ('%s', '%s'))###", id, password);
    return CRTACCERR_NONE;
}

bool Server::createAccountCharacter(const char *id, const char *charName, bool gender, int job)
{
    fflassert(str_haschar(id));
    fflassert(str_haschar(charName));
    fflassert(jobf::jobValid(job));
    fflassert(hasDatabase());

    if(hasCharacter(charName)){
        return false;
    }

    if(!dbPod->createQuery(u8R"###(select fld_account from tbl_account where fld_account ='%s')###", id).executeStep()){
        return false;
    }

    if(dbPod->createQuery(u8R"###(select fld_dbid from tbl_char where fld_account ='%s')###", id).executeStep()){
        return false;
    }

    const auto [mapID, mapx, mapy] = [job]() -> std::tuple<uint32_t, int, int>
    {
        if(job & (JOB_WIZARD | JOB_WARRIOR)){
            return {DBCOM_MAPID(u8"比奇县_0"), 441, 381};
        }

        if(job & JOB_TAOIST){
            return {DBCOM_MAPID(u8"道馆_1"), 405, 120};
        }

        throw fflpanic("invalid job {}", job);
    }();

    const auto dbid = [this, id, charName, gender, job, mapID, mapx, mapy]() -> uint32_t
    {
        auto queryInsert = dbPod->createQuery
        (
            u8R"###( insert into tbl_char(fld_account, fld_name, fld_gender, fld_job, fld_map, fld_mapx, fld_mapy, fld_hair, fld_haircolor) )###"
            u8R"###( values                                                                                                                 )###"
            u8R"###(     ('%s', '%s', %d, %d, %d, %d, %d, %d, %u)                                                                           )###"
            u8R"###( returning fld_dbid                                                                                                     )###",

            id,
            charName,
            to_d(gender),
            job,
            to_d(mapID),
            mapx,
            mapy,
            to_d(HAIR_BEGIN),
            colorf::YELLOW_A255
        );

        if(!queryInsert.executeStep()){
            throw fflpanic("insert into tbl_char returns no dbid");
        }
        return check_cast<uint32_t, unsigned>(queryInsert.getColumn("fld_dbid"));
    }();

    fflassert(dbid <= SYS_MAXDBID, dbid);

    dbSaveChatMessage(
        SDChatPeerID(CPR_SPECIAL, SYS_CHATDBID_SYSTEM),
        SDChatPeerID(CPR_PLAYER, dbid),
        cerealf::serialize(std::string("<layout><par>欢迎来到mir2x传奇的世界！</par></layout>")),
        std::nullopt);

    uint32_t seqID = 1;
    const auto fnAddInitItem = [dbid, &seqID](const char8_t *itemName, size_t count = 1)
    {
        SDItem item
        {
            .itemID = DBCOM_ITEMID(itemName),
            .seqID  = seqID++,
            .count  = count,
        };

        if(DBCOM_ITEMRECORD(item.itemID).isWeapon()){
            item.extAttrList.insert(SDItem::build_EA_DC(100));
            item.extAttrList.insert(SDItem::build_EA_MC(100));
            item.extAttrList.insert(SDItem::build_EA_SC(100));
        }

        fflassert(item);
        dbUpdateInventoryItem(dbid, item);
    };

    fnAddInitItem(u8"火球术（秘籍）");
    fnAddInitItem(u8"月魂断玉（秘籍）");
    fnAddInitItem(u8"召唤骷髅（秘籍）");

    fnAddInitItem(u8"木剑");
    fnAddInitItem(u8"金创药（小）", 10);
    fnAddInitItem(u8"魔法药（小）", 10);

    if(gender){
        fnAddInitItem(u8"布衣（男）");
    }
    else{
        fnAddInitItem(u8"布衣（女）");
    }
    return true;
}

void Server::createDefaultDatabase()
{
    constexpr static unsigned char sqlCmd[]
    {
        #embed "server.sql" suffix(,)
        '\0'
    };

    {
        auto dbTrans = dbPod->createTransaction();
        dbPod->exec("%s", to_rawcstr(sqlCmd));
        dbTrans.commit();
    }

    createAccount("test", "123456");
    createAccount("good", "123456");
    createAccount("id_1", "123456");
    createAccount("id_2", "123456");
    createAccount("id_3", "123456");
    createAccount("id_4", "123456");

    createAccountCharacter("test", to_cstr(u8"亚当"),  true, JOB_TAOIST  | JOB_WIZARD);
    createAccountCharacter("good", to_cstr(u8"夏娃"), false, JOB_WARRIOR | JOB_WIZARD);
    createAccountCharacter("id_1", to_cstr(u8"逗逼"),  true, JOB_WIZARD);
    createAccountCharacter("id_2", to_cstr(u8"盖亚"),  true, JOB_WIZARD);
    createAccountCharacter("id_3", to_cstr(u8"逗夏"),  true, JOB_TAOIST);
    createAccountCharacter("id_4", to_cstr(u8"盖当"), false, JOB_TAOIST);

    addLog(LOGTYPE_INFO, "Create default sqlite3 database done");
}

void Server::createDBConnection()
{
    const char *dbName = argParser->masterConfig().dbPath.c_str();
    dbPod->launch(dbName);
    dbPod->createFunction("jobValid", 1, true, +[](sqlite3_context *context, int argCount, sqlite3_value **argList)
    {
        if(argCount != 1 || sqlite3_value_type(argList[0]) != SQLITE_INTEGER){
            sqlite3_result_int(context, 0);
            return;
        }

        const auto job = sqlite3_value_int64(argList[0]);
        sqlite3_result_int(context, job >= 0 && job <= INT_MAX && jobf::jobValid(to_d(job)));
    });

    dbPod->createFunction("SYS_PLY_VIEWR" , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(SYS_PLY_VIEWR              )); });
    dbPod->createFunction("SYS_MAXDBID"   , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(SYS_MAXDBID                )); });
    dbPod->createFunction("SYS_MAXDBID_GM", 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(SYS_MAXDBID_GM             )); });
    dbPod->createFunction("JOB_WARRIOR"   , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(JOB_WARRIOR                )); });
    dbPod->createFunction("JOB_TAOIST"    , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(JOB_TAOIST                 )); });
    dbPod->createFunction("JOB_WIZARD"    , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(JOB_WIZARD                 )); });
    dbPod->createFunction("SYS_DEFMAP"    , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(DBCOM_MAPID(SYS_DEFMAPNAME))); });
    dbPod->createFunction("SYS_DEFMAPX"   , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(SYS_DEFMAPX                )); });
    dbPod->createFunction("SYS_DEFMAPY"   , 0, true, +[](sqlite3_context *context, int, sqlite3_value **) { sqlite3_result_int(context, to_d(SYS_DEFMAPY                )); });

    dbPod->createFunction("checkAuctionCategory", 2, true, +[](sqlite3_context *context, int argCount, sqlite3_value **argList)
    {
        if(true
                && argCount == 2
                && sqlite3_value_type(argList[0]) == SQLITE_INTEGER
                && sqlite3_value_type(argList[1]) == SQLITE_INTEGER){

            const auto itemID   = sqlite3_value_int64(argList[0]);
            const auto category = sqlite3_value_int64(argList[1]);

            if(true
                    && itemID > 0
                    && itemID < to_lld(DBCOM_ITEMENDID())
                    && category >= AUCTIONCAT_BEGIN
                    && category <  AUCTIONCAT_END){

                const auto &ir = DBCOM_ITEMRECORD(static_cast<uint32_t>(itemID));
                const auto categoryMatch = [&ir](int itemCategory) -> int
                {
                    switch(itemCategory){
                        case AUCTIONCAT_DRESS   : return ir.isDress();
                        case AUCTIONCAT_WEAPON  : return ir.isWeapon();
                        case AUCTIONCAT_NECKLACE: return ir.canWear(WLG_NECKLACE);
                        case AUCTIONCAT_HELMET  : return ir.isHelmet();
                        case AUCTIONCAT_RING    : return ir.isRing();
                        case AUCTIONCAT_ARMRING : return ir.canWear(WLG_ARMRING0);
                        case AUCTIONCAT_SHOES   : return ir.canWear(WLG_SHOES);
                        case AUCTIONCAT_POTION  : return ir.isPotion() || ir.isDope() || ir.isPowder();
                        case AUCTIONCAT_BOOK    : return ir.isBook();
                        default                 : return false;
                    }
                };

                if(category == AUCTIONCAT_ALL){
                    sqlite3_result_int(context, 1);
                    return;
                }

                if(category == AUCTIONCAT_OTHER){
                    for(int knownCategory = AUCTIONCAT_ALL + 1; knownCategory < AUCTIONCAT_OTHER; ++knownCategory){
                        if(categoryMatch(knownCategory)){
                            sqlite3_result_int(context, 0);
                            return;
                        }
                    }
                    sqlite3_result_int(context, 1);
                    return;
                }

                sqlite3_result_int(context, categoryMatch(static_cast<int>(category)));
                return;
            }
        }

        sqlite3_result_int(context, 0);
    });

    if(!hasDatabase()){
        createDefaultDatabase();
    }

    dbPod->exec("PRAGMA foreign_keys = ON");
    addLog(LOGTYPE_INFO, "Connect to database %s successfully", dbName);
}

void Server::loadMapBinDB()
{
    const auto mapPath = [this]() -> std::string
    {
        if(argParser->slave){
            return "map/mapbin.zsdb";
        }
        else{
            return configHolder->get().mapPath;
        }
    }();

#if MIR2X_PLATFORM_ANDROID
    using MapBinReader = ZSDBAssetReader; // the map is inside the APK, mapPath is an asset path, e.g. res/map/mapbin.zsdb
#else
    using MapBinReader = ZSDBFileReader;
#endif

    if(!mapBinDB->load(std::make_unique<MapBinReader>(mapPath.c_str()))){
        throw fflpanic("Failed to load mapbindb");
    }
}

int Server::mainLoop()
{
#ifdef MIR2X_BUILD_SERVER_GUI
    if(hasGUI()){
        return runGUILoop();
    }
#endif

    // no window: returns EXIT_FAILURE if a thread propagates an exception, serverMain() then exits with the pool running
    // returns EXIT_SUCCESS when the game world is removed after a stop request, serverMain() then stops the pool
    constexpr uint64_t stopTimeout = 120;
    std::optional<hres_timer> stopTimer;

    while(true){
        if(m_hasExcept.test()){
            try{
                checkException();
            }
            catch(const std::exception &e){
                logException(e);
            }
            return EXIT_FAILURE;
        }

        if(g_stopSignal && !stopRequested()){
            addLog(LOGTYPE_INFO, "Received stop signal, stopping server");
            if(!requestStop()){
                addLog(LOGTYPE_WARNING, "Server is not running, stop actor pool directly");
                return EXIT_SUCCESS;
            }
        }

        if(gameStopped()){
            return EXIT_SUCCESS;
        }

        if(stopRequested() && !stopTimer.has_value()){
            stopTimer.emplace();
        }

        if(stopTimer.has_value() && stopTimer->diff_sec() > stopTimeout){
            addLog(LOGTYPE_WARNING, "Server stop timed out after %llu seconds, stop actor pool directly", to_llu(stopTimeout));
            return EXIT_SUCCESS;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void Server::prepareLaunch()
{
    fflassert(!actorPool);
    mapBinDB  = std::make_unique<MapBinDB>();
    actorPool = std::make_unique<ActorPool>(argParser->actorPoolThread);

    if(!argParser->slave){
        dbPod = std::make_unique<DBPod>();
    }
}

void Server::launch()
{
    fflassert(actorPool, "call prepareLaunch() before launch()");

    m_hrtimer.reset();
    m_launchTime = std::time(nullptr);

    createDBConnection();
    loadMapBinDB();
    actorPool->launch();
}

void Server::stop()
{
    // stop the pool before destroying it, the actors it deletes still use it through g_server->actorPool
    if(actorPool){
        actorPool->stop();
    }

    actorPool.reset();
    dbPod.reset();
    mapBinDB.reset();

    // the run is gone, requestStop() for the next run
    m_stopRequested = false;
    m_gameFrozen    = false;
    m_gameStopped   = false;
}

bool Server::requestStop()
{
    if(!actorPool){
        return false;
    }

    if(m_stopRequested.exchange(true)){
        return true;
    }

    // ServiceCore runs the stop, it is created when the master's pool launches
    if(!Dispatcher().post(uidf::getServiceCoreUID(), AM_STOPSERVER)){
        m_stopRequested = false;
        return false;
    }
    return true;
}

void Server::notifyGameStopped()
{
    if(m_gameStopped.exchange(true)){
        return;
    }

    addLog(LOGTYPE_INFO, "Game world stopped");
    if(hasGUI()){
        notifyGUI(GameStopped{});
    }
}

void Server::onStopSignal(int sig)
{
    g_stopSignal = 1;
    std::signal(sig, SIG_DFL);
}

bool Server::stopSignaled()
{
    return g_stopSignal;
}

void Server::propagateException() noexcept
{
    // TODO
    // add multi-thread protection
    try{
        if(!std::current_exception()){
            addLog(LOGTYPE_WARNING, "call Server::propagateException() without exception captured");
            return;
        }

        // we do have an exception
        // but may not be std::exception, nest it...
        std::throw_with_nested(fflpanic("rethrow in Server::propagateException()"));
    }
    catch(...){
        // must have one exception...
        // now we are sure main thread will always capture an std::exception
        m_currException = std::current_exception();

#ifdef MIR2X_BUILD_SERVER_GUI
        if(hasGUI()){
            awakeGUI(AWAKEGUI_ABORT);
            return;
        }
#endif

        // no window, wakes mainLoop(), it logs the exception and quits
        m_hasExcept.test_and_set();
        m_hasExcept.notify_all();
    }
}

void Server::checkException()
{
    if(m_currException){
        std::rethrow_exception(m_currException);
    }
}

void Server::logException(const std::exception &except, std::string *strPtr) noexcept
{
    addLog(LOGTYPE_WARNING, "%s", except.what());
    try{
        if(strPtr){
            strPtr->assign(except.what());
        }
        std::rethrow_if_nested(except);
    }
    catch(const std::exception &nextedExcept){
        logException(nextedExcept, strPtr);
    }
    catch(...){
        addLog(LOGTYPE_WARNING, "Can't recognize exception, skipped...");
    }
}

bool Server::addMonster(uint32_t monsterID, uint32_t mapID, int x, int y, bool strictLoc)
{
    addLog(LOGTYPE_INFO, "Try to add monster, monsterID %llu.", to_llu(monsterID));

    const auto mapUID = uidsf::getBaseMapUID(mapID);
    const auto peerIndex = uidf::peerIndex(mapUID);

    SDInitCharObject sdICO = SDInitMonster
    {
        .monsterID = monsterID,
        .mapUID = mapUID,
        .x = x,
        .y = y,
        .strictLoc = strictLoc,
        .direction = DIR_BEGIN, // monster may ignore
    };

    switch(auto rmpk = SyncDriver().forward(uidf::getPeerCoreUID(peerIndex), {AM_ADDCO, cerealf::serialize(sdICO)}, 0, 0); rmpk.type()){
        case AM_UID:
            {
                if(const auto amUID = rmpk.conv<AMUID>(); amUID.uid){
                    addLog(LOGTYPE_INFO, "Add monster succeeds.");
                    return true;
                }
                break;
            }
        default:
            {
                break;
            }
    }

    addLog(LOGTYPE_WARNING, "Add monster failed.");
    return false;
}

bool Server::loadBaseMap(uint32_t mapID)
{
    if(!DBCOM_MAPRECORD(mapID)){
        addLog(LOGTYPE_WARNING, "Invalid map id: %llu", to_llu(mapID));
        return false;
    }

    AMLoadMap amLM;
    std::memset(&amLM, 0, sizeof(amLM));

    amLM.mapUID = uidsf::getBaseMapUID(mapID);
    switch(const auto rmpk = SyncDriver().forward(uidf::getServiceCoreUID(), {AM_LOADMAP, amLM}); rmpk.type()){
        case AM_LOADMAPOK:
            {
                addLog(LOGTYPE_INFO, "Load map done: %s", uidf::getUIDString(amLM.mapUID).c_str());
                return true;
            }
        default:
            {
                addLog(LOGTYPE_WARNING, "Load map failed: %llu", to_llu(mapID));
                return false;
            }
    }
}

std::vector<int> Server::getMapList()
{
    switch(auto stRMPK = SyncDriver().forward(uidf::getServiceCoreUID(), AM_QUERYMAPLIST); stRMPK.type()){
        case AM_MAPLIST:
            {
                AMMapList amML;
                std::memcpy(&amML, stRMPK.data(), sizeof(amML));

                std::vector<int> stMapList;
                for(size_t nIndex = 0; nIndex < std::extent<decltype(amML.MapList)>::value; ++nIndex){
                    if(amML.MapList[nIndex]){
                        stMapList.push_back(to_d(amML.MapList[nIndex]));
                    }
                    else{
                        break;
                    }
                }
                return stMapList;
            }
        default:
            {
                return {};
            }
    }
}

sol::optional<size_t> Server::getMonsterCount(uint32_t argMonsterID, uint64_t argMapUID)
{
    // argMonsterID : 0 means check all types
    // argMapUID    : 0 means check all monsters

    AMQueryCOCount amQCOC;
    std::memset(&amQCOC, 0, sizeof(amQCOC));

    amQCOC.mapUID               = argMapUID;
    amQCOC.Check.Monster        = true;
    amQCOC.CheckParam.MonsterID = argMonsterID;

    switch(auto stRMPK = SyncDriver().forward(uidf::getServiceCoreUID(), {AM_QUERYCOCOUNT, amQCOC}); stRMPK.type()){
        case AM_COCOUNT:
            {
                return stRMPK.conv<AMCOCount>().Count;
            }
        case AM_ERROR:
        default:
            {
                return std::nullopt;
            }
    }
}

uint64_t Server::sleepExt(uint64_t tickCount)
{
    const auto enterTime = std::chrono::steady_clock::now();
    const auto excptTime = enterTime + std::chrono::milliseconds(tickCount);

    if(tickCount > 20){
        std::this_thread::sleep_for(std::chrono::milliseconds(tickCount - 10));
    }

    while(true){
        if(const auto currTime = std::chrono::steady_clock::now(); currTime >= excptTime){
            return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(currTime - enterTime).count());
        }
        else{
            std::this_thread::sleep_for((excptTime - currTime) / 2);
        }
    }
    return 0;
}
