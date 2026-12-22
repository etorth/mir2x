#include <regex>
#include <sstream>
#include <fstream>
#include <algorithm>
#include "totype.hpp"
#include "uidf.hpp"
#include "uidsf.hpp"
#include "npchar.hpp"
#include "player.hpp"
#include "dbcomid.hpp"
#include "monster.hpp"
#include "actorpod.hpp"
#include "scriptfs.hpp"
#include "raiitimer.hpp"
#include "mathf.hpp"
#include "sysconst.hpp"
#include "fflerror.hpp"
#include "mapbindb.hpp"
#include "servermap.hpp"
#include "charobject.hpp"
#include "server.hpp"
#include "rotatecoord.hpp"
#include "serverargparser.hpp"
#include "serverconfig.hpp"

extern MapBinDB *g_mapBinDB;
extern Server *g_server;
extern ServerArgParser *g_serverArgParser;
extern ServerConfigHolder *g_serverConfigHolder;

static std::vector<std::array<int, 4>> parseRectList(const sol::table &rectList)
{
    std::vector<std::array<int, 4>> result;
    for(size_t i = 1; i <= rectList.size(); ++i){
        const sol::object entry = rectList[i];
        fflassert(entry.is<sol::table>(), i);

        const sol::table rect = entry.as<sol::table>();
        const sol::object xObj = rect["x"];
        const sol::object yObj = rect["y"];

        fflassert(xObj.valid() && xObj.is<lua_Integer>(), luaf::luaObjTypeString(xObj));
        fflassert(yObj.valid() && yObj.is<lua_Integer>(), luaf::luaObjTypeString(yObj));

        const int x = check_cast<int>(xObj.as<lua_Integer>());
        const int y = check_cast<int>(yObj.as<lua_Integer>());

        const int w = rect["w"].get_or<int, int>(1);
        const int h = rect["h"].get_or<int, int>(1);

        fflassert(w > 0, w);
        fflassert(h > 0, h);

        result.push_back({x, y, w, h});
    }
    return result;
}

static std::vector<std::array<int, 3>> parseCircleList(const sol::table &circleList)
{
    std::vector<std::array<int, 3>> result;
    for(size_t i = 1; i <= circleList.size(); ++i){
        const sol::object entry = circleList[i];
        fflassert(entry.is<sol::table>(), i);

        const sol::table circle = entry.as<sol::table>();
        const sol::object xObj = circle["x"];
        const sol::object yObj = circle["y"];
        const sol::object rObj = circle["r"];

        fflassert(xObj.valid() && xObj.is<lua_Integer>(), luaf::luaObjTypeString(xObj));
        fflassert(yObj.valid() && yObj.is<lua_Integer>(), luaf::luaObjTypeString(yObj));
        fflassert(rObj.valid() && rObj.is<lua_Integer>(), luaf::luaObjTypeString(rObj));

        const int x = check_cast<int>(xObj.as<lua_Integer>());
        const int y = check_cast<int>(yObj.as<lua_Integer>());
        const int r = check_cast<int>(rObj.as<lua_Integer>());

        fflassert(r > 0, r);
        result.push_back({x, y, r});
    }
    return result;
}

ServerMap::LuaThreadRunner::LuaThreadRunner(ServerMap *serverMapPtr)
    : ServerObject::LuaThreadRunner(serverMapPtr)
{
    auto classTable = createClassTable("servermap", "serverobject");

    bindFunction(classTable, "rollKey", [this]() -> uint64_t
    {
        return getServerMap()->m_threadKey++;
    });

    bindFunction(classTable, "getMapID", [this]() -> int
    {
        return to_d(getServerMap()->ID());
    });

    bindFunction(classTable, "getMapName", [this]() -> std::string
    {
        return std::string(to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name));
    });

    bindFunction(classTable, "getMapSize", [this]()
    {
        return sol::as_returns(std::vector<size_t>{getServerMap()->mapBin()->w(), getServerMap()->mapBin()->h()});
    });

    bindFunction(classTable, "getCanThroughGridCount", [this, gridCount = to_d(-1)]() mutable -> int
    {
        if(gridCount >= 0){
            return gridCount;
        }

        gridCount = 0;
        for(int x = 0; x < to_d(getServerMap()->mapBin()->w()); ++x){
            for(int y = 0; y < to_d(getServerMap()->mapBin()->h()); ++y){
                if(getServerMap()->mapBin()->groundValid(x, y)){
                    gridCount++;
                }
            }
        }
        return gridCount;
    });

    bindFunction(classTable, "getRandLoc", [this]()
    {
        std::array<int, 2> loc;
        while(true){
            const int x = mathf::rand() % getServerMap()->mapBin()->w();
            const int y = mathf::rand() % getServerMap()->mapBin()->h();

            if(getServerMap()->mapBin()->groundValid(x, y)){
                loc[0] = x;
                loc[1] = y;
                break;
            }
        }
        return sol::as_returns(loc);
    });

    bindFunction(classTable, "countGLoc", [this](sol::variadic_args args)
    {
        const std::vector<sol::object> argList(args.begin(), args.end());
        const auto [useFullMap, regionX, regionY, regionW, regionH] = [&argList, this]() -> std::tuple<bool, int, int, int, int>
        {
            switch(argList.size()){
                case 0:
                    {
                        return
                        {
                            true,
                            0,
                            0,
                            getServerMap()->mapBin()->w(),
                            getServerMap()->mapBin()->h(),
                        };
                    }
                case 4:
                    {
                        return
                        {
                            false,
                            argList[0].as<int>(),
                            argList[1].as<int>(),
                            argList[2].as<int>(),
                            argList[3].as<int>(),
                        };
                    }
                default:
                    {
                        throw fflpanic("invalid argument count: {}", argList.size());
                    }
            }
        }();

        fflassert(regionW > 0);
        fflassert(regionH > 0);

        int roiX = regionX;
        int roiY = regionY;
        int roiW = regionW;
        int roiH = regionH;

        if(!mathf::rectangleOverlapRegion<int>(0, 0, getServerMap()->mapBin()->w(), getServerMap()->mapBin()->h(), roiX, roiY, roiW, roiH)){
            throw fflpanic("invalid region: map = {}, x = {}, y = {}, w = {}, h = {}", to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name), regionX, regionY, regionW, regionH);
        }

        int count = 0;
        for(int yi = roiY; yi < roiY + roiH; ++yi){
            for(int xi = roiX; xi < roiX + roiW; ++xi){
                if(getServerMap()->mapBin()->groundValid(xi, yi)){
                    count++;
                }
            }
        }

        return count;
    });

    bindFunction(classTable, "randGLoc", [this](sol::variadic_args args)
    {
        const std::vector<sol::object> argList(args.begin(), args.end());
        const auto [useFullMap, regionX, regionY, regionW, regionH] = [&argList, this]() -> std::tuple<bool, int, int, int, int>
        {
            switch(argList.size()){
                case 0:
                    {
                        return
                        {
                            true,
                            0,
                            0,
                            getServerMap()->mapBin()->w(),
                            getServerMap()->mapBin()->h(),
                        };
                    }
                case 4:
                    {
                        return
                        {
                            false,
                            argList[0].as<int>(),
                            argList[1].as<int>(),
                            argList[2].as<int>(),
                            argList[3].as<int>(),
                        };
                    }
                default:
                    {
                        throw fflpanic("invalid argument count: {}", argList.size());
                    }
            }
        }();

        // randGLoc doesn't check CO's on map, only check mapBin()->groundValid()
        // given region should have been checked by countGLoc to make sure it has valid grid

        // give a maximal loop count
        // script may give bad region without checking

        constexpr int maxTryCount = 1024;
        for(int i = 0; i < maxTryCount; ++i){
            if(const auto locopt = getServerMap()->getRCValidGrid(false, false, 1, regionX, regionY, regionW, regionH); locopt.has_value()){
                return sol::as_returns(std::array<int, 2>
                {
                    std::get<0>(locopt.value()),
                    std::get<1>(locopt.value()),
                });
            }
        }

        // failed to pick a random location
        // try brutle force to get a location, shall always succeeds if given region has valid grid(s)

        if(const auto locopt = getServerMap()->getRCValidGrid(false, false, -1, regionX, regionY, regionW, regionH); locopt.has_value()){
            return sol::as_returns(std::array<int, 2>
            {
                std::get<0>(locopt.value()),
                std::get<1>(locopt.value()),
            });
        }

        // give detailed failure message
        // need it to validate map monster gen coroutine, otherwise this can throw

        if(useFullMap){
            throw fflpanic("no valid grid on map: map = {}", to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name));
        }
        else{
            throw fflpanic("no valid grid in region: map = {}, x = {}, y = {}, w = {}, h = {}", to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name), regionX, regionY, regionW, regionH);
        }
    });

    bindFunction(classTable, "getNPCharUID", [this](std::string npcName, sol::this_state s) -> sol::object
    {
        if(auto p = getServerMap()->m_npcList.find(npcName); (p != getServerMap()->m_npcList.end()) && p->second){
            return luaf::buildLuaObj(sol::state_view(s), static_cast<lua_Integer>(p->second));
        }
        return sol::lua_nil;
    });

    // servermap.addNPChar() of servermap.lua checks the arguments
    // gives the uid, nothing if the NPC can't be spawned, or nil and an error for a script bug
    bindCoop("_RSVD_NAME_addNPChar", [thisptr = this](this auto, LuaCoopResumer onDone, std::string npcName, int lookID, int x, int y, int gfxDir, bool strictLoc, std::string scriptCode) -> corof::awaitable<>
    {
        const auto mapPtr = thisptr->getServerMap();
        if(mapPtr->m_npcList.contains(npcName)){
            onDone(sol::lua_nil, std::string("NPC name is taken on this map"));
            co_return;
        }

        if(mapPtr->m_closing){
            onDone();
            co_return;
        }

        const SDInitNPChar sdINPC
        {
            .lookID = check_cast<uint16_t>(lookID),
            .npcName = npcName,
            .scriptCode = std::move(scriptCode),

            .mapUID = mapPtr->UID(),
            .x = x,
            .y = y,

            .strictLoc = strictLoc,
            .gfxDir = gfxDir,
        };

        if(!uidf::peerIndex(mapPtr->UID())){
            if(const auto npcPtr = mapPtr->m_addCO->addCO(sdINPC)){
                mapPtr->m_npcList.emplace(npcName, npcPtr->UID());
                onDone(npcPtr->UID());
            }
            else{
                onDone();
            }
            co_return;
        }

        // NPCs need the database and live on the master server, see loadNPChar()
        // the name is taken before the wait so another call can't take it meanwhile, getNPCharUID() skips the 0
        mapPtr->m_npcList.emplace(npcName, 0);

        bool closed = false;
        onDone.pushOnClose([&closed](){ closed = true; });

        const auto mpk = co_await mapPtr->m_actorPod->send(uidf::getServiceCoreUID(), {AM_ADDCO, cerealf::serialize<SDInitCharObject>(sdINPC)});
        if(!closed){
            onDone.popOnClose();
        }

        auto npcUID = (mpk.type() == AM_UID) ? mpk.template conv<AMUID>().uid : 0;
        if(npcUID && mapPtr->m_closing){
            // the map started closing during the wait and may have sent its NPCs off already
            co_await mapPtr->m_actorPod->send(npcUID, AM_FORCEOFF);
            npcUID = 0;
        }

        if(npcUID){
            mapPtr->m_npcList[npcName] = npcUID;
        }
        else{
            mapPtr->m_npcList.erase(npcName);
        }

        if(!closed){
            if(npcUID){
                onDone(npcUID);
            }
            else{
                onDone();
            }
        }
    });

    bindFunction(classTable, "getMonsterCount", [this](sol::variadic_args args) -> int
    {
        const std::vector<sol::object> argList(args.begin(), args.end());
        switch(argList.size()){
            case 0:
                {
                    return getServerMap()->getMonsterCount(0);
                }
            case 1:
                {
                    if(argList[0].is<int>()){
                        if(const int monID = argList[0].as<int>(); monID >= 0){
                            return getServerMap()->getMonsterCount(monID);
                        }
                    }

                    else if(argList[0].is<std::string>()){
                        if(const int monID = DBCOM_MONSTERID(argList[0].as<std::string>().c_str()); monID >= 0){
                            return getServerMap()->getMonsterCount(monID);
                        }
                    }
                    break;
                }
            default:
                {
                    break;
                }
        }
        return -1;
    });

    // put every monster on the map down, legacy's Monclear
    //
    // nothing drops: this is a script resetting an arena, not the players killing anything, and
    // the loot would just be litter
    bindFunction(classTable, "clearMonster", [this]() -> int
    {
        std::vector<uint64_t> uidList;
        for(int x = 0; static_cast<size_t>(x) < getServerMap()->mapBin()->w(); ++x){
            for(int y = 0; static_cast<size_t>(y) < getServerMap()->mapBin()->h(); ++y){
                if(getServerMap()->mapBin()->validC(x, y)){
                    for(const auto uid: getServerMap()->getGrid(x, y).uidList){
                        if(uidf::isMonster(uid)){
                            uidList.push_back(uid);
                        }
                    }
                }
            }
        }

        for(const auto uid: uidList){
            AMForceDie amFD;
            std::memset(&amFD, 0, sizeof(amFD));

            amFD.drop = false;
            getServerMap()->m_actorPod->post(uid, {AM_FORCEDIE, amFD});
        }
        return to_d(uidList.size());
    });

    bindFunction(classTable, "addMonster", [this](sol::object monInfo, sol::variadic_args args) -> uint64_t
    {
        const auto fnGetMonsterUID = [](const CharObject *monPtr) -> uint64_t
        {
            return monPtr ? monPtr->UID() : 0;
        };

        const uint32_t monID = [&monInfo]() -> uint32_t
        {
            if(monInfo.is<int>()){
                return monInfo.as<int>();
            }

            if(monInfo.is<std::string>()){
                return DBCOM_MONSTERID(monInfo.as<std::string>().c_str());
            }

            return 0;
        }();

        if(monID){
            const std::vector<sol::object> argList(args.begin(), args.end());
            switch(argList.size()){
                case 0:
                    {
                        return fnGetMonsterUID(getServerMap()->m_addCO->addCO(SDInitMonster
                        {
                            .monsterID = monID,
                            .mapUID = getServerMap()->UID(),
                            .x = -1,
                            .y = -1,
                            .strictLoc = false,
                            .direction = DIR_BEGIN,
                        }));
                    }
                case 2:
                    {
                        if(true
                                && argList[0].is<int>()
                                && argList[1].is<int>()){

                            const auto nX = argList[0].as<int>();
                            const auto nY = argList[1].as<int>();
                            return fnGetMonsterUID(getServerMap()->m_addCO->addCO(SDInitMonster
                            {
                                .monsterID = monID,
                                .mapUID = getServerMap()->UID(),
                                .x = nX,
                                .y = nY,
                                .strictLoc = false,
                                .direction = DIR_BEGIN,
                            }));
                        }
                        break;
                    }
                case 3:
                    {
                        if(true
                                && argList[0].is<int >()
                                && argList[1].is<int >()
                                && argList[2].is<bool>()){

                            const auto nX = argList[0].as<int >();
                            const auto nY = argList[1].as<int >();
                            const auto bStrictLoc = argList[2].as<bool>();
                            return fnGetMonsterUID(getServerMap()->m_addCO->addCO(SDInitMonster
                            {
                                .monsterID = monID,
                                .mapUID = getServerMap()->UID(),
                                .x = nX,
                                .y = nY,
                                .strictLoc = bStrictLoc,
                                .direction = DIR_BEGIN,
                            }));
                        }
                        break;
                    }
                case 4:
                    {
                        // the last one is the name players see, the monster record name is still used by drops and triggers
                        if(true
                                && argList[0].is<int        >()
                                && argList[1].is<int        >()
                                && argList[2].is<bool       >()
                                && argList[3].is<std::string>()){

                            return fnGetMonsterUID(getServerMap()->m_addCO->addCO(SDInitMonster
                            {
                                .monsterID = monID,
                                .altName = argList[3].as<std::string>(),

                                .mapUID = getServerMap()->UID(),
                                .x = argList[0].as<int>(),
                                .y = argList[1].as<int>(),

                                .strictLoc = argList[2].as<bool>(),
                                .direction = DIR_BEGIN,
                            }));
                        }
                        break;
                    }
                default:
                    {
                        break;
                    }
            }
        }
        return fnGetMonsterUID(nullptr);
    });

    bindFunction(classTable, "addGuard", [this](sol::object monInfo, int x, int y, int direction) -> uint64_t
    {
        // we don't need uid of added guard
        // this is a function, not a coroutine like addMonster

        const uint32_t monsterID = [&monInfo]() -> uint32_t
        {
            if(monInfo.is<int>()){
                return monInfo.as<int>();
            }

            else if(monInfo.is<std::string>()){
                return DBCOM_MONSTERID(monInfo.as<std::string>().c_str());
            }

            else{
                throw fflpanic("invalid argument: addGuard()");
            }
        }();

        if(monsterID){
            if(auto coPtr = getServerMap()->m_addCO->addCO(SDInitGuard
            {
                .monsterID = monsterID,
                .mapUID = getServerMap()->UID(),
                .x = x,
                .y = y,
                .strictLoc = false,
                .direction = direction,
            })){
                return coPtr->UID();
            }
        }
        return 0;
    });

    // grid triggers
    //
    // a grid in switchList normally sends a player straight through, these let a script
    // take that decision over. every trigger owns a rect array (each {x, y, w, h}), gets a
    // unique gridTriggerId from allocateGridTriggerId() and can be removed by that id, a
    // quest can install several triggers covering the same grid

    bindFunction("_RSVD_NAME_allocateGridTriggerId", [this](sol::table rectList) -> int
    {
        return getServerMap()->allocateGridTriggerId(parseRectList(rectList));
    });

    bindFunction("_RSVD_NAME_removeGridTriggerId", [this](int gridTriggerID)
    {
        getServerMap()->removeGridTriggerId(gridTriggerID);
    });

    bindFunction("_RSVD_NAME_allocateSafeZoneId", [this](sol::table rectList, sol::table circleList) -> int
    {
        return getServerMap()->allocateSafeZoneId(SDSafeZone
        {
            .rectList = parseRectList(rectList),
            .circleList = parseCircleList(circleList),
        });
    });

    bindFunction("_RSVD_NAME_updateSafeZoneId", [this](int safeZoneID, sol::table rectList, sol::table circleList) -> bool
    {
        return getServerMap()->updateSafeZoneId(safeZoneID, SDSafeZone
        {
            .rectList = parseRectList(rectList),
            .circleList = parseCircleList(circleList),
        });
    });

    bindFunction("_RSVD_NAME_removeSafeZoneId", [this](int safeZoneID)
    {
        getServerMap()->removeSafeZoneId(safeZoneID);
    });

    bindFunction(classTable, "isSafeGrid", [this](int x, int y) -> bool
    {
        return getServerMap()->isSafeGrid(x, y);
    });

    bindFunction("_RSVD_NAME_getGridTriggerIDList", [this](int x, int y)
    {
        std::vector<int> idList;
        if(getServerMap()->mapBin()->validC(x, y)){
            idList = getServerMap()->getGrid(x, y).triggerList;
        }
        return sol::as_table(std::move(idList));
    });

    bindFunction(classTable, "hasGridSwitchDest", [this](int x, int y) -> bool
    {
        return getServerMap()->mapBin()->validC(x, y) && getServerMap()->getGrid(x, y).mapUID;
    });

    // send a player through the destination configured for a grid, this is what the
    // automatic switch would have done
    bindFunction(classTable, "uidGridMapSwitch", [this](uint64_t uid, int x, int y) -> bool
    {
        if(!(uidf::isPlayer(uid) && getServerMap()->mapBin()->validC(x, y) && getServerMap()->getGrid(x, y).mapUID)){
            return false;
        }

        AMMapSwitchTrigger amMST;
        std::memset(&amMST, 0, sizeof(amMST));

        amMST.mapUID = getServerMap()->getGrid(x, y).mapUID;
        amMST.X      = getServerMap()->getGrid(x, y).switchX;
        amMST.Y      = getServerMap()->getGrid(x, y).switchY;

        getServerMap()->m_actorPod->post(uid, {AM_MAPSWITCHTRIGGER, amMST});
        return true;
    });

    // send a player anywhere, for a gate that does not follow switchList
    bindFunction(classTable, "uidMapSwitch", [this](uint64_t uid, std::string mapName, int x, int y) -> bool
    {
        const auto mapID = DBCOM_MAPID(mapName.c_str());
        if(!(uidf::isPlayer(uid) && mapID)){
            return false;
        }

        AMMapSwitchTrigger amMST;
        std::memset(&amMST, 0, sizeof(amMST));

        amMST.mapUID = uidsf::getBaseMapUID(mapID);
        amMST.X      = x;
        amMST.Y      = y;

        getServerMap()->m_actorPod->post(uid, {AM_MAPSWITCHTRIGGER, amMST});
        return true;
    });

    constexpr static unsigned char luaScript []
    {
        #embed "servermap.lua" suffix(,)
        '\0'
    };
    pfrCheck(execRawString(to_rawcstr(luaScript)));

    if(!g_serverArgParser->sharedConfig().disableMapScript){
        const auto scriptName = [this]() -> std::string
        {
            const auto configScriptPath = g_serverArgParser->slave ? std::string{} : g_serverConfigHolder->get().scriptPath;
            const auto scriptPath = configScriptPath.empty() ? std::string("script/map") : (configScriptPath + "/map");

            const auto scriptName = str_printf("%s/%s.lua", scriptPath.c_str(), to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name));
            if(scriptfs::hasFile(scriptName.c_str())){
                return scriptName;
            }

            const auto defaultScriptName = scriptPath + "/default.lua";
            if(scriptfs::hasFile(defaultScriptName.c_str())){
                return defaultScriptName;
            }
            throw fflpanic("can't load proper script for map {}", to_cstr(DBCOM_MAPRECORD(getServerMap()->ID()).name));
        }();
        pfrCheck(execFile(scriptName.c_str(), scriptfs::readFile(scriptName.c_str())));
    }
}

ServerMap::ServerPathFinder::ServerPathFinder(const ServerMap *mapPtr, int argMaxStep, int argCheckCO)
    : AStarPathFinder(0, argMaxStep, [this](int srcX, int srcY, int srcDir, int dstX, int dstY) -> std::optional<double>
      {
          // treat checkCO and checkLock same
          // from server's view occupied and to-be-occupied are equivlent
          fflassert(pathf::hopValid(maxStep(), srcX, srcY, dstX, dstY));
          return m_map->oneStepCost(m_checkCO, m_checkCO, srcX, srcY, srcDir, dstX, dstY);
      })

    , m_map(mapPtr)
    , m_checkCO(argCheckCO)
{
    fflassert(m_map);

    fflassert(m_checkCO >= 0, m_checkCO);
    fflassert(m_checkCO <= 2, m_checkCO);

    fflassert(maxStep() >= 1, maxStep());
    fflassert(maxStep() <= 3, maxStep());
}

ServerMap::EnableServerMapAddCO::EnableServerMapAddCO(ActorPod *actorPod)
    : EnableAddCO(actorPod)
{}

corof::awaitable<> ServerMap::EnableServerMapAddCO::onMsgAddCO(const ActorMsgPack &mpk)
{
    if(static_cast<ServerMap *>(m_actorPod->getSO())->m_closing){
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
        return {};
    }
    else{
        return EnableAddCO::onMsgAddCO(mpk);
    }
}

ServerMap::ServerMap(uint64_t argMapUID)
    : ServerObject(argMapUID)
    , m_mapBin([argMapUID]()
      {
          if(auto p = g_mapBinDB->retrieve(uidf::getMapID(argMapUID))){
              return p;
          }
          throw fflpanic("failed to load map: mapID {}, name {}", uidf::getMapID(argMapUID), to_cstr(DBCOM_MAPRECORD(uidf::getMapID(argMapUID)).name));
      }())
{
    m_gridList.resize(mapBin()->w() * mapBin()->h());
    for(const auto &entry: DBCOM_MAPRECORD(ID()).switchList){
        if(true
                && entry.w > 0
                && entry.h > 0
                && mapBin()->validC(entry.x, entry.y)){

            for(int nW = 0; nW < entry.w; ++nW){
                for(int nH = 0; nH < entry.h; ++nH){
                    if(const auto mapID = DBCOM_MAPID(entry.endName)){
                        getGrid(entry.x + nW, entry.y + nH).mapUID  = uidsf::getBaseMapUID(mapID);
                        getGrid(entry.x + nW, entry.y + nH).switchX = entry.endX;
                        getGrid(entry.x + nW, entry.y + nH).switchY = entry.endY;
                    }
                }
            }
        }
        else{
            break;
        }
    }
}

corof::awaitable<> ServerMap::onActorMsg(const ActorMsgPack &rstMPK)
{
    switch(rstMPK.type()){
        case AM_PICKUP:
            {
                return on_AM_PICKUP(rstMPK);
            }
        case AM_DROPITEMLIST:
            {
                return on_AM_DROPITEMLIST(rstMPK);
            }
        case AM_CLOSEMAP:
            {
                return on_AM_CLOSEMAP(rstMPK);
            }
        case AM_TRYLEAVE:
            {
                return on_AM_TRYLEAVE(rstMPK);
            }
        case AM_OBSERVERNETPACKAGE:
            {
                return on_AM_OBSERVERNETPACKAGE(rstMPK);
            }
        case AM_DEADFADEOUT:
            {
                return on_AM_DEADFADEOUT(rstMPK);
            }
        case AM_ACTION:
            {
                return on_AM_ACTION(rstMPK);
            }
        case AM_BADACTORPOD:
            {
                return on_AM_BADACTORPOD(rstMPK);
            }
        case AM_TRYJUMP:
            {
                return on_AM_TRYJUMP(rstMPK);
            }
        case AM_TRYMOVE:
            {
                return on_AM_TRYMOVE(rstMPK);
            }
        case AM_FIXGRIDMISMATCH:
            {
                return on_AM_FIXGRIDMISMATCH(rstMPK);
            }
        case AM_COHIDDEN:
            {
                return on_AM_COHIDDEN(rstMPK);
            }
        case AM_PATHFIND:
            {
                return on_AM_PATHFIND(rstMPK);
            }
        case AM_TRYMAPSWITCH:
            {
                return on_AM_TRYMAPSWITCH(rstMPK);
            }
        case AM_TRYSPACEMOVE:
            {
                return on_AM_TRYSPACEMOVE(rstMPK);
            }
        case AM_CASTFIREWALL:
            {
                return on_AM_CASTFIREWALL(rstMPK);
            }
        case AM_QUERYCOCOUNT:
            {
                return on_AM_QUERYCOCOUNT(rstMPK);
            }
        case AM_QUERYOBSERVED:
            {
                return on_AM_QUERYOBSERVED(rstMPK);
            }
        case AM_VIEWRANGE:
            {
                return on_AM_VIEWRANGE(rstMPK);
            }
        case AM_QUERYGROUNDLIST:
            {
                return on_AM_QUERYGROUNDLIST(rstMPK);
            }
        case AM_OFFLINE:
            {
                return on_AM_OFFLINE(rstMPK);
            }
        case AM_REMOTECALL:
            {
                return on_AM_REMOTECALL(rstMPK);
            }
        case AM_STRIKEFIXEDLOCDAMAGE:
            {
                return on_AM_STRIKEFIXEDLOCDAMAGE(rstMPK);
            }
        default:
            {
                throw fflvalue(rstMPK.str());
            }
    }
}

bool ServerMap::canMove(bool bCheckCO, bool bCheckLock, int nX, int nY, bool grace) const
{
    if(mapBin()->groundValid(nX, nY)){
        if(bCheckCO){
            for(auto nUID: getUIDList(nX, nY)){
                if(auto nType = uidf::getUIDType(nUID); nType == UID_PLY || nType == UID_MON){
                    if(grace){
                        if(const auto p = m_enterTimeList.find(nUID); p != m_enterTimeList.end() && hres_tstamp().to_msec() < p->second + SYS_ENTERGRACETIME){
                            continue;
                        }
                    }
                    return false;
                }
            }
        }

        if(bCheckLock){
            if(getGrid(nX, nY).locked){
                return false;
            }
        }
        return true;
    }
    return false;
}

std::optional<double> ServerMap::oneStepCost(int checkCO, int checkLock, int srcX, int srcY, int srcDir, int dstX, int dstY) const
{
    fflassert(checkCO >= 0, checkCO);
    fflassert(checkCO <= 2, checkCO);

    fflassert(checkLock >= 0, checkLock);
    fflassert(checkLock <= 2, checkLock);

    int hopSize = -1;
    switch(mathf::LDistance2(srcX, srcY, dstX, dstY)){
        case  1:
        case  2: hopSize = 1; break;
        case  4:
        case  8: hopSize = 2; break;
        case  9:
        case 18: hopSize = 3; break;
        case  0: return .0;
        default: return {};
    }

    double gridExtraPen = 0.00;
    const auto hopDir = pathf::getOffDir(srcX, srcY, dstX, dstY);

    for(int stepSize = 1; stepSize <= hopSize; ++stepSize){
        const auto [currX, currY] = pathf::getFrontGLoc(srcX, srcY, hopDir, stepSize);
        switch(const auto pfGrid = checkPathGrid(currX, currY)){
            case PF_FREE:
                {
                    break;
                }
            case PF_OCCUPIED:
                {
                    switch(checkCO){
                        case 0:
                            {
                                break;
                            }
                        case 1:
                            {
                                gridExtraPen += 100.00;
                                break;
                            }
                        case 2:
                            {
                                return {};
                            }
                        default:
                            {
                                throw fflvalue(checkCO);
                            }
                    }
                    break;
                }
            case PF_LOCKED:
                {
                    if(stepSize == hopSize){
                        switch(checkLock){
                            case 0:
                                {
                                    break;
                                }
                            case 1:
                                {
                                    gridExtraPen += 100.00;
                                    break;
                                }
                            case 2:
                                {
                                    return {};
                                }
                            default:
                                {
                                    throw fflvalue(checkLock);
                                }
                        }
                    }
                    break;
                }
            case PF_NONE:
            case PF_OBSTACLE:
                {
                    return {};
                }
            default:
                {
                    throw fflvalue(currX, currY, pfGrid);
                }
        }
    }

    return 1.00 + hopSize * 0.10 + gridExtraPen + pathf::getDirAbsDiff(srcDir, hopDir) * 0.01;
}

std::optional<std::tuple<int, int>> ServerMap::getRCGLoc(bool checkCO, bool checkLock, int checkCount, int centerX, int centerY, int regionX, int regionY, int regionW, int regionH) const
{
    fflassert(regionW > 0);
    fflassert(regionH > 0);

    int roiX = regionX;
    int roiY = regionY;
    int roiW = regionW;
    int roiH = regionH;

    if(!mathf::rectangleOverlapRegion<int>(0, 0, mapBin()->w(), mapBin()->h(), roiX, roiY, roiW, roiH)){
        throw fflpanic("invalid region: map = {}, x = {}, y = {}, w = {}, h = {}", to_cstr(DBCOM_MAPRECORD(ID()).name), regionX, regionY, regionW, regionH);
    }

    RotateCoord rc
    {
        centerX,
        centerY,
        roiX,
        roiY,
        roiW,
        roiH,
    };

    for(int i = 0; (checkCount <= 0) || (i < checkCount); ++i){
        const int currX = rc.x();
        const int currY = rc.y();

        if(in(UID(), currX, currY) && canMove(checkCO, checkLock, currX, currY)){
            return std::make_tuple(currX, currY);
        }

        if(!rc.forward()){
            break;
        }
    }
    return {};
}

std::optional<std::tuple<int, int>> ServerMap::getRCValidGrid(bool checkCO, bool checkLock, int checkCount) const
{
    return getRCValidGrid(checkCO, checkLock, checkCount, 0, 0, mapBin()->w(), mapBin()->h());
}

std::optional<std::tuple<int, int>> ServerMap::getRCValidGrid(bool checkCO, bool checkLock, int checkCount, int startX, int startY) const
{
    return getRCGLoc(checkCO, checkLock, checkCount, startX, startY, 0, 0, mapBin()->w(), mapBin()->h());
}

std::optional<std::tuple<int, int>> ServerMap::getRCValidGrid(bool checkCO, bool checkLock, int checkCount, int regionX, int regionY, int regionW, int regionH) const
{
    fflassert(regionW > 0);
    fflassert(regionH > 0);
    return getRCGLoc(checkCO, checkLock, checkCount, regionX + mathf::rand() % regionW, regionY + mathf::rand() % regionH, regionX, regionY, regionW, regionH);
}

int ServerMap::allocateGridTriggerId(const std::vector<std::array<int, 4>> &rectList)
{
    const int gridTriggerID = ++m_gridTriggerID;

    // ids come from the monotonic counter so the entry is fresh, operator[] creates the
    // vector when it is missing
    m_gridTriggerList[gridTriggerID] = rectList;

    for(const auto &[x, y, w, h] : rectList){
        for(int nW = 0; nW < w; ++nW){
            for(int nH = 0; nH < h; ++nH){
                if(mapBin()->validC(x + nW, y + nH)){
                    getGrid(x + nW, y + nH).triggerList.push_back(gridTriggerID);
                }
            }
        }
    }
    return gridTriggerID;
}

void ServerMap::removeGridTriggerId(int gridTriggerID)
{
    const auto it = m_gridTriggerList.find(gridTriggerID);
    if(it == m_gridTriggerList.end()){
        return;
    }

    for(const auto &[x, y, w, h] : it->second){
        for(int nW = 0; nW < w; ++nW){
            for(int nH = 0; nH < h; ++nH){
                if(mapBin()->validC(x + nW, y + nH)){
                    std::erase(getGrid(x + nW, y + nH).triggerList, gridTriggerID);
                }
            }
        }
    }
    m_gridTriggerList.erase(it);
}

void ServerMap::dispatchGridSwitch(uint64_t playerUID, int x, int y)
{
    if(!(uidf::isPlayer(playerUID) && mapBin()->validC(x, y))){
        return;
    }

    // a trigger owns this grid, it decides whether the player goes anywhere and can say why
    // not, switchList is deliberately ignored here
    if(!getGrid(x, y).triggerList.empty()){
        m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_runGridTrigger(%llu, %d, %d)", to_llu(playerUID), x, y));
        return;
    }

    if(getGrid(x, y).mapUID){
        AMMapSwitchTrigger amMST;
        std::memset(&amMST, 0, sizeof(amMST));

        amMST.mapUID = getGrid(x, y).mapUID;
        amMST.X      = getGrid(x, y).switchX;
        amMST.Y      = getGrid(x, y).switchY;
        m_actorPod->post(playerUID, {AM_MAPSWITCHTRIGGER, amMST});
    }
}

void ServerMap::updateGridObserver(uint64_t uid, int x, int y, bool add)
{
    if(mapBin()->validC(x, y)){
        if(auto &observers = getGrid(x, y).observerList; add){
            if(std::ranges::find(observers, uid) == observers.end()){
                observers.push_back(uid);
                notifyGridObserved(uid, x, y);
            }
        }
        else{
            if(auto p = std::ranges::find(observers, uid); p != observers.end()){
                std::swap(*p, observers.back());
                observers.pop_back();

                if(observers.size() * 2 < observers.capacity()){
                    observers.shrink_to_fit();
                }
            }
        }
    }
}

void ServerMap::updateGridObserverCircle(std::pair<uint64_t, int> uidRange, int x, int y, bool add)
{
    if(const auto [uid, range] = uidRange; range >= 0){
        doCircle(x, y, range, [this, uid, add](int gridX, int gridY)
        {
            updateGridObserver(uid, gridX, gridY, add);
            return false;
        });
    }
}

void ServerMap::moveGridObserverCircle(std::pair<uint64_t, int> uidRange, int srcX, int srcY, int dstX, int dstY)
{
    // only update grids that leave or enter the observer circle
    // a newly entered grid notifies its COs that this CO starts observing them

    const auto [uid, range] = uidRange;
    const int step = std::max<int>(std::abs(dstX - srcX), std::abs(dstY - srcY));

    if(range < 0 || step == 0){
        return;
    }

    if(const int dir = pathf::getOffDir(srcX, srcY, dstX, dstY); pathf::dirValid(dir)){
        if(const auto [frontX, frontY] = pathf::getFrontGLoc(srcX, srcY, dir, step); (frontX == dstX) && (frontY == dstY)){
            if(const auto delta = m_addDeleteGridList.find({dir, step, range}); delta != m_addDeleteGridList.end()){
                for(const auto &[dx, dy]: delta->second.second){
                    updateGridObserver(uid, srcX + dx, srcY + dy, false);
                }

                for(const auto &[dx, dy]: delta->second.first){
                    updateGridObserver(uid, srcX + dx, srcY + dy, true);
                }
                return;
            }
        }
    }

    const auto fnInCircle = [range](int x, int y, int cx, int cy)
    {
        return vrf::inView(x, y, cx, cy, range);
    };

    doCircle(srcX, srcY, range, [uid, dstX, dstY, &fnInCircle, this](int x, int y)
    {
        if(!fnInCircle(x, y, dstX, dstY)){
            updateGridObserver(uid, x, y, false);
        }
        return false;
    });

    doCircle(dstX, dstY, range, [uid, srcX, srcY, &fnInCircle, this](int x, int y)
    {
        if(!fnInCircle(x, y, srcX, srcY)){
            updateGridObserver(uid, x, y, true);
        }
        return false;
    });
}

void ServerMap::resizeGridObserverCircle(uint64_t uid, int x, int y, int oldRange, int newRange)
{
    // same center, only update grids between the two circles
    // grids already observed are not notified again

    const auto fnInCircle = [x, y](int gridX, int gridY, int range)
    {
        return vrf::inView(gridX, gridY, x, y, range);
    };

    if(oldRange > newRange){
        doCircle(x, y, oldRange, [uid, newRange, &fnInCircle, this](int gridX, int gridY)
        {
            if(!fnInCircle(gridX, gridY, newRange)){
                updateGridObserver(uid, gridX, gridY, false);
            }
            return false;
        });
    }
    else if(oldRange < newRange){
        doCircle(x, y, newRange, [uid, oldRange, &fnInCircle, this](int gridX, int gridY)
        {
            if(!fnInCircle(gridX, gridY, oldRange)){
                updateGridObserver(uid, gridX, gridY, true);
            }
            return false;
        });
    }
}

void ServerMap::notifyGridObserved(uint64_t observerUID, int x, int y)
{
    if(!mapBin()->validC(x, y)){
        return;
    }

    AMObserve amO;
    std::memset(&amO, 0, sizeof(amO));
    amO.UID = observerUID;

    for(const auto uid: getUIDList(x, y)){
        if(uid != observerUID){
            m_actorPod->post(uid, {AM_OBSERVE, amO});
        }
    }
}

void ServerMap::forwardObserverAction(const AMAction &amA, int x, int y)
{
    // forward an action to every CO whose view range currently covers grid (x, y)
    // this is exactly the set of COs that can see the actor, so no doCircle scan is needed

    if(!mapBin()->validC(x, y)){
        return;
    }

    if(m_hiddenCOList.contains(amA.UID)){
        return;
    }

    for(const auto observerUID: getGrid(x, y).observerList){
        if(observerUID != amA.UID){
            m_actorPod->post(observerUID, {AM_ACTION, amA});
        }
    }
}

void ServerMap::notifyCODisappear(uint64_t uid, int x, int y)
{
    if(!mapBin()->validC(x, y)){
        return;
    }

    AMCODisappear amCOD;
    std::memset(&amCOD, 0, sizeof(amCOD));

    amCOD.UID = uid;
    amCOD.mapUID = UID();

    for(const auto observerUID: getGrid(x, y).observerList){
        if(observerUID != uid){
            m_actorPod->post(observerUID, {AM_CODISAPPEAR, amCOD});
        }
    }
}

void ServerMap::forwardObserverAction(const AMAction &amA, int srcX, int srcY, int dstX, int dstY)
{
    // forward a move/jump/spacemove to the union of observers of the source and destination grids
    // src-only observers lose sight of the actor and remove it, dst observers gain or keep sight of it

    if(m_hiddenCOList.contains(amA.UID)){
        return;
    }

    std::unordered_set<uint64_t> postedUIDList;
    const auto fnForwardGrid = [&amA, &postedUIDList, this](int x, int y)
    {
        if(!mapBin()->validC(x, y)){
            return;
        }

        for(const auto observerUID: getGrid(x, y).observerList){
            if((observerUID != amA.UID) && postedUIDList.insert(observerUID).second){
                m_actorPod->post(observerUID, {AM_ACTION, amA});
            }
        }
    };

    fnForwardGrid(srcX, srcY);
    fnForwardGrid(dstX, dstY);
}

void ServerMap::moveGridUID(std::pair<uint64_t, int> uidRange, int srcX, int srcY, int dstX, int dstY)
{
    if(!removeGridUID(uidRange, srcX, srcY, false)){
        throw fflpanic("CO location error: (UID = {}, X = {}, Y = {})", uidRange.first, srcX, srcY);
    }
    addGridUID(uidRange, dstX, dstY, true, false);
    moveGridObserverCircle(uidRange, srcX, srcY, dstX, dstY);
}

void ServerMap::addGridUID(std::pair<uint64_t, int> uidRange, int nX, int nY, bool bForce, bool updateObservers)
{
    if(!mapBin()->validC(nX, nY)){
        throw fflpanic("invalid location: ({}, {})", nX, nY);
    }

    const auto [uid, range] = uidRange;
    if(bForce || mapBin()->groundValid(nX, nY)){
        if(!hasGridUID(uid, nX, nY)){
            getUIDList(nX, nY).push_back(uid);
            m_enterTimeList[uid] = hres_tstamp().to_msec();

            if(updateObservers){
                updateGridObserverCircle({uid, range}, nX, nY, true);
            }
        }
    }
}

bool ServerMap::hasGridUID(uint64_t uid, int nX, int nY) const
{
    if(!mapBin()->validC(nX, nY)){
        throw fflpanic("invalid location: ({}, {})", nX, nY);
    }

    const auto &uidList = getUIDList(nX, nY);
    return std::find(uidList.begin(), uidList.end(), uid) != uidList.end();
}

bool ServerMap::removeGridUID(std::pair<uint64_t, int> uidRange, int nX, int nY, bool updateObservers)
{
    if(!mapBin()->validC(nX, nY)){
        throw fflpanic("invalid location: ({}, {})", nX, nY);
    }

    const auto [uid, range] = uidRange;
    auto &uidList = getUIDList(nX, nY);
    auto p = std::find(uidList.begin(), uidList.end(), uid);

    if(p == uidList.end()){
        return false; // observer memberships are not cleaned up if CO not found
    }

    std::swap(uidList.back(), *p);
    uidList.pop_back();
    m_enterTimeList.erase(uid);

    if(uidList.size() * 2 < uidList.capacity()){
        uidList.shrink_to_fit();
    }

    if(updateObservers){
        updateGridObserverCircle({uid, range}, nX, nY, false);
    }
    return true;
}

bool ServerMap::DoCenterCircle(int nCX0, int nCY0, int nCR, bool bPriority, const std::function<bool(int, int)> &fnOP)
{
    if(!bPriority){
        return doCircle(nCX0, nCY0, nCR, fnOP);
    }

    int nW = 2 * nCR + 1;
    int nH = 2 * nCR + 1;

    int nX0 = nCX0 - nCR;
    int nY0 = nCY0 - nCR;

    if(true
            && nW > 0
            && nH > 0
            && mathf::rectangleOverlapRegion<int>(0, 0, mapBin()->w(), mapBin()->h(), nX0, nY0, nW, nH)){

        // get the clip region over the map
        // if no valid region we won't do the rest

        RotateCoord rc(nCX0, nCY0, nX0, nY0, nW, nH);
        do{
            const int nX = rc.x();
            const int nY = rc.y();

            if(mapBin()->validC(nX, nY)){
                if(vrf::inView(nX, nY, nCX0, nCY0, nCR)){
                    if(!fnOP){
                        return false;
                    }

                    if(fnOP(nX, nY)){
                        return true;
                    }
                }
            }
        }while(rc.forward());
    }
    return false;
}

bool ServerMap::DoCenterSquare(int nCX, int nCY, int nW, int nH, bool bPriority, const std::function<bool(int, int)> &fnOP)
{
    if(!bPriority){
        return doSquare(nCX - nW / 2, nCY - nH / 2, nW, nH, fnOP);
    }

    int nX0 = nCX - nW / 2;
    int nY0 = nCY - nH / 2;

    if(true
            && nW > 0
            && nH > 0
            && mathf::rectangleOverlapRegion<int>(0, 0, mapBin()->w(), mapBin()->h(), nX0, nY0, nW, nH)){

        // get the clip region over the map
        // if no valid region we won't do the rest

        RotateCoord rc(nCX, nCY, nX0, nY0, nW, nH);
        do{
            const int nX = rc.x();
            const int nY = rc.y();

            if(mapBin()->validC(nX, nY)){
                if(!fnOP){
                    return false;
                }

                if(fnOP(nX, nY)){
                    return true;
                }
            }
        }while(rc.forward());
    }
    return false;
}

bool ServerMap::hasGridItemID(uint32_t itemID, int x, int y) const
{
    return getGridItemIDCount(itemID, x, y) > 0;
}

bool ServerMap::isSafeGrid(int x, int y) const
{
    if(!mapBin()->validC(x, y)){
        return false;
    }

    return std::ranges::any_of(m_safeZoneList, [x, y](const auto &entry)
    {
        return entry.second.contains(x, y);
    });
}

int ServerMap::allocateSafeZoneId(SDSafeZone zone)
{
    fflassert(!zone.empty());

    const int safeZoneID = ++m_safeZoneID;
    m_safeZoneList[safeZoneID] = std::move(zone);

    postSafeZoneList();
    return safeZoneID;
}

bool ServerMap::updateSafeZoneId(int safeZoneID, SDSafeZone zone)
{
    fflassert(!zone.empty());

    const auto it = m_safeZoneList.find(safeZoneID);
    if(it == m_safeZoneList.end()){
        return false;
    }

    it->second = std::move(zone);
    postSafeZoneList();
    return true;
}

void ServerMap::removeSafeZoneId(int safeZoneID)
{
    if(m_safeZoneList.erase(safeZoneID)){
        postSafeZoneList();
    }
}

std::string ServerMap::buildSafeZoneListBuf() const
{
    SDSafeZoneList sdSZL;
    sdSZL.mapUID = UID();

    for(const auto &[safeZoneID, zone]: m_safeZoneList){
        sdSZL.zone.rectList  .insert(sdSZL.zone.rectList  .end(), zone.rectList  .begin(), zone.rectList  .end());
        sdSZL.zone.circleList.insert(sdSZL.zone.circleList.end(), zone.circleList.begin(), zone.circleList.end());
    }
    return cerealf::serialize(sdSZL);
}

void ServerMap::postSafeZoneList(uint64_t uid)
{
    // only battle objects take part in combat
    // an actor joining a map starts with no safe zone, so an empty list needs no post

    if(!m_safeZoneList.empty() && (uidf::isPlayer(uid) || uidf::isMonster(uid))){
        m_actorPod->post(uid, {AM_SAFEZONELIST, buildSafeZoneListBuf()});
    }
}

void ServerMap::postSafeZoneList()
{
    const auto buf = buildSafeZoneListBuf();
    for(const auto &grid: m_gridList){
        for(const auto uid: grid.uidList){
            if(uidf::isPlayer(uid) || uidf::isMonster(uid)){
                m_actorPod->post(uid, {AM_SAFEZONELIST, buf});
            }
        }
    }
}

size_t ServerMap::getGridItemIDCount(uint32_t itemID, int x, int y) const
{
    if(!mapBin()->validC(x, y)){
        return 0;
    }

    size_t count = 0;
    for(const auto id: getGridItemIDList(x, y)){
        if(id == itemID){
            count++;
        }
    }
    return count;
}

void ServerMap::addGridItem(SDItem item, uint64_t groundSeq, int x, int y, bool post)
{
    fflassert(item);
    fflassert(item.itemID != DBCOM_ITEMID(u8"金币"), item.count); // must be 金币（小/中/大/特/超）on ground
    fflassert(mapBin()->groundValid(x, y));

    getGridItemList(x, y).push_back(DroppedItemNode
    {
        .item = std::move(item),
        .groundSeq = groundSeq,
    });

    if(post){
        postGridItemIDList(x, y);
    }
}

void ServerMap::addGridItemID(uint32_t itemID, int x, int y, bool post)
{
    fflassert(DBCOM_ITEMRECORD(itemID));
    fflassert(mapBin()->groundValid(x, y));

    const auto groundSeq = m_groundSeq++;
    addGridItem(SDItem
    {
        .itemID = itemID,
        .seqID  = 1,
    },
    groundSeq, x, y, post);

    expireGridItemLater(groundSeq, {{x, y}});
}

void ServerMap::expireGridItemLater(uint64_t groundSeq, std::set<std::pair<int, int>> dropItemGLocs)
{
    addDelay(120 * 1000, [groundSeq, dropItemGLocs = std::move(dropItemGLocs), this](bool)
    {
        for(const auto &[x, y]: dropItemGLocs){
            if(std::erase_if(getGridItemList(x, y), [groundSeq](const auto &node){ return node.groundSeq == groundSeq; }) > 0){
                postGridItemIDList(x, y);
            }
        }
    });
}

void ServerMap::removeGridItemID(uint32_t itemID, int x, int y, bool post)
{
    if(!hasGridItemID(itemID, x, y)){
        return;
    }

    auto &itemList = getGridItemList(x, y);
    for(auto p = itemList.rbegin(); p != itemList.rend(); ++p){
        if(p->item.itemID == itemID){
            itemList.erase(std::next(p).base());
            if(post){
                postGridItemIDList(x, y);
            }
            return;
        }
    }
}

SDGroundItemIDList ServerMap::getGroundItemIDList(int x, int y, int r)
{
    fflassert(r >= 0, r);

    // center (x, y) can be invalid
    // an invalid center can cover valid grids

    SDGroundItemIDList groundItemIDList;
    groundItemIDList.mapUID = UID();

    doCircle(x, y, r, [&groundItemIDList, this](int x, int y) -> bool
    {
        if(mapBin()->groundValid(x, y)){
            groundItemIDList.gridItemIDList.push_back(SDGroundItemIDList::GridItemIDList
            {
                .x = x,
                .y = y,
                .itemIDList = getGridItemIDList(x, y),
            });
        }
        return false;
    });
    return groundItemIDList;
}

void ServerMap::postGridItemIDList(int x, int y)
{
    fflassert(mapBin()->groundValid(x, y));
    const auto sdBuf = cerealf::serialize(getGroundItemIDList(x, y, 0), true);

    for(const auto uid: getGrid(x, y).observerList){
        if(uidf::isPlayer(uid)){
            forwardNetPackage(uid, SM_GROUNDITEMIDLIST, sdBuf);
        }
    }
}

void ServerMap::postGroundItemIDList(std::pair<uint64_t, int> uidRange, int x, int y)
{
    fflassert(mapBin()->groundValid(x, y));
    fflassert(uidf::isPlayer(uidRange.first));

    fflassert(uidRange.second > 0, uidRange.second);
    fflassert(uidRange.second <= SYS_MAX_VIEWR, uidRange.second);

    forwardNetPackage(uidRange.first, SM_GROUNDITEMIDLIST, cerealf::serialize(getGroundItemIDList(x, y, uidRange.second)));
}

SDGroundFireWallList ServerMap::getGroundFireWallList(int x, int y, int r)
{
    fflassert(r >= 0, r);

    // center (x, y) can be invalid
    // an invalid center can cover valid grids

    SDGroundFireWallList groundFireWallList;
    groundFireWallList.mapUID = UID();

    doCircle(x, y, r, [&groundFireWallList, this](int x, int y) -> bool
    {
        if(mapBin()->groundValid(x, y)){
            groundFireWallList.fireWallList.push_back(SDGridFireWall
            {
                .x = x,
                .y = y,
                .count = to_d(getGrid(x, y).fireWallList.size()),
            });
        }
        return false;
    });
    return groundFireWallList;
}

void ServerMap::postGridFireWallList(int x, int y)
{
    fflassert(mapBin()->groundValid(x, y));
    const auto sdBuf = cerealf::serialize(getGroundFireWallList(x, y, 0), true);

    for(const auto uid: getGrid(x, y).observerList){
        if(uidf::isPlayer(uid)){
            forwardNetPackage(uid, SM_GROUNDFIREWALLLIST, sdBuf);
        }
    }
}

void ServerMap::postGroundFireWallList(std::pair<uint64_t, int> uidRange, int x, int y)
{
    fflassert(mapBin()->groundValid(x, y));
    fflassert(uidf::isPlayer(uidRange.first));

    fflassert(uidRange.second > 0, uidRange.second);
    fflassert(uidRange.second <= SYS_MAX_VIEWR, uidRange.second);

    forwardNetPackage(uidRange.first, SM_GROUNDFIREWALLLIST, cerealf::serialize(getGroundFireWallList(x, y, uidRange.second)));
}

int ServerMap::getMonsterCount(uint32_t monsterID)
{
    int result = 0;
    for(int nX = 0; nX < to_d(mapBin()->w()); ++nX){
        for(int nY = 0; nY < to_d(mapBin()->h()); ++nY){
            for(auto nUID: getUIDList(nX, nY)){
                if(uidf::getUIDType(nUID) == UID_MON){
                    if(monsterID){
                        result += ((uidf::getMonsterID(nUID) == monsterID) ? 1 : 0);
                    }
                    else{
                        result++;
                    }
                }
            }
        }
    }
    return result;
}

int ServerMap::checkPathGrid(int argX, int argY) const
{
    if(!mapBin()->validC(argX, argY)){
        return PF_NONE;
    }

    if(!mapBin()->cell(argX, argY).land.canThrough()){
        return PF_OBSTACLE;
    }

    if(!getUIDList(argX, argY).empty()){
        return PF_OCCUPIED;
    }

    if(getGrid(argX, argY).locked){
        return PF_LOCKED;
    }

    return PF_FREE;
}

void ServerMap::runFireWall(int x, int y, uint64_t groundSeq)
{
    defer([x, y, groundSeq, this](this auto) -> corof::awaitable<>
    {
        while(true){
            auto &fireWallList = getGrid(x, y).fireWallList;
            const auto p = std::ranges::find(fireWallList, groundSeq, &FireWallMagicNode::groundSeq);

            if(p == fireWallList.end()){
                co_return;
            }

            const auto currTime = hres_tstamp().to_msec();
            const auto expireTime = p->startTime + p->duration;

            if(currTime >= expireTime){
                fireWallList.erase(p);
                postGridFireWallList(x, y);
                co_return;
            }

            uint64_t waitTime = expireTime - currTime;
            if(p->dps > 0){
                const uint64_t attackGap = std::max<uint64_t>(1, 1000 / p->dps);
                if(currTime >= p->lastAttackTime + attackGap){
                    attackFireWall(x, y, *p);
                    p->lastAttackTime = currTime;
                }
                waitTime = std::min<uint64_t>(waitTime, p->lastAttackTime + attackGap - currTime);
            }

            co_await asyncWait(std::max<uint64_t>(1, waitTime)); // asyncWait(0) waits forever
        }
    });
}

void ServerMap::attackFireWall(int x, int y, const FireWallMagicNode &node)
{
    AMAttack amA;
    std::memset(&amA, 0, sizeof(amA));

    amA.UID = node.uid;
    amA.mapUID = UID();
    amA.X = x;
    amA.Y = y;

    amA.damage = MagicDamage
    {
        .magicID = to_d(DBCOM_MAGICID(u8"火墙")),
        .damage = mathf::rand<int>(node.minDC, node.maxDC + 1),
        .mcHit = node.mcHit,
    };

    doUIDList(x, y, [amA, this](uint64_t uid) -> bool
    {
        if(uid != amA.UID){
            switch(uidf::getUIDType(uid)){
                case UID_PLY:
                case UID_MON:
                    {
                        m_actorPod->post(uid, {AM_ATTACK, amA});
                        break;
                    }
                default:
                    {
                        break;
                    }
            }
        }
        return false;
    });
}

void ServerMap::beforeActivate()
{
    ServerObject::beforeActivate();
    m_addCO = std::make_unique<EnableServerMapAddCO>(m_actorPod);
}

corof::awaitable<> ServerMap::onActivate()
{
    co_await ServerObject::onActivate();
    co_await loadNPChar();

    m_luaRunner = std::make_unique<ServerMap::LuaThreadRunner>(this);
    if(!g_serverArgParser->sharedConfig().disableMapScript){
        m_luaRunner->spawn(m_mainScriptThreadKey, "return main()");
    }
}

corof::awaitable<> ServerMap::loadNPChar()
{
    if(g_serverArgParser->sharedConfig().disableNPCSpawn){
        co_return;
    }

    const auto cfgScriptPath = g_serverArgParser->slave ? std::string{}: g_serverConfigHolder->get().scriptPath;
    const auto scriptPath = cfgScriptPath.empty() ? std::string("script/npc") : (cfgScriptPath + "/npc");

    // npc script file has format:
    // <MAP名称>.GLOC_x_y_dir.<NPC名称>.LOOK_id.lua

    const auto expr = str_printf(R"#(%s\.(.*)\.GLOC_(\d+)_(\d+)_(\d+)\.LOOK_(\d+)\.lua)#", to_cstr(DBCOM_MAPRECORD(ID()).name));
    //                               --  ----       ----- -----  ----       -----
    //                               ^    ^           ^     ^     ^           ^
    //                               |    |           |     |     |           |
    //                               |    |           |     |     |           +------- look id
    //                               |    |           |     |     +------------------- npc stand gfx dir (may not be 8-dir)
    //                               |    |           |     +------------------------- npc grid y
    //                               |    |           +------------------------------- npc grid x
    //                               |    +------------------------------------------- npc name
    //                               +------------------------------------------------ map name
    const std::regex regExpr(expr);
    for(const auto &fileName: scriptfs::getFileList(scriptPath.c_str(), expr.c_str())){
        std::match_results<std::string::const_iterator> result;
        if(std::regex_match(fileName.begin(), fileName.end(), result, regExpr)){
            SDInitNPChar sdINPC
            {
                .scriptName = scriptPath + "/" + fileName,
                .mapUID = UID(),
            };

            for(int i = 0; const auto &m: result){
                switch(i++){
                    case 1 : sdINPC.npcName =           m.str() ; break;
                    case 2 : sdINPC.x       = std::stoi(m.str()); break;
                    case 3 : sdINPC.y       = std::stoi(m.str()); break;
                    case 4 : sdINPC.gfxDir  = std::stoi(m.str()); break;
                    case 5 : sdINPC.lookID  = std::stoi(m.str()); break;
                    default:                                    ; break;
                }
            }

            // spawn NPC on master server, even servermap itself can spawn COs
            // because npc needs access to database

            if(uidf::peerIndex(UID())){
                switch(const auto mpk = co_await m_actorPod->send(uidf::getServiceCoreUID(), {AM_ADDCO, cerealf::serialize<SDInitCharObject>(sdINPC)}); mpk.type()){
                    case AM_UID:
                        {
                            const auto amUID = mpk.conv<AMUID>();
                            m_npcList.emplace(sdINPC.npcName, amUID.uid);
                            break;
                        }
                    default:
                        {
                            throw fflpanic("failed to load NPC: {}", to_cstr(sdINPC.npcName));
                        }
                }
            }
            else{
                // servermap is also on master server
                // spawn NPC locally

                if(const auto npcPtr = m_addCO->addCO(sdINPC)){
                    m_npcList.emplace(sdINPC.npcName, npcPtr->UID());
                }
            }
        }
        else{
            throw fflvalue(fileName);
        }
    }
}
