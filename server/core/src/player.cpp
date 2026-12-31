#include <memory>
#include <cstring>
#include <cinttypes>
#include "dbpod.hpp"
#include "actorpool.hpp"
#include "player.hpp"
#include "luaf.hpp"
#include "uidf.hpp"
#include "uidsf.hpp"
#include "jobf.hpp"
#include "stdf.hpp"
#include "pathf.hpp"
#include "mathf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "deliverydb.hpp"
#include "chatdb.hpp"
#include "golddb.hpp"
#include "inventorydb.hpp"
#include "directtradedb.hpp"
#include "stalldb.hpp"
#include "sysconst.hpp"
#include "charobject.hpp"
#include "friendtype.hpp"
#include "protocoldef.hpp"
#include "buildconfig.hpp"
#include "serverargparser.hpp"
#include "server.hpp"

extern std::unique_ptr<Server> g_server;

Player::LuaThreadRunner::LuaThreadRunner(Player *playerPtr)
    : BattleObject::LuaThreadRunner(playerPtr)
{
    auto classTable = createClassTable("player", "battleobject");

    bindFunction(classTable, "getLevel", [this]() -> uint64_t
    {
        return getPlayer()->level();
    });

    bindFunction(classTable, "rollKey", [this]() -> uint64_t
    {
        return getPlayer()->m_threadKey++;
    });

    // legacy checkmagic: has this player already studied it
    bindFunction(classTable, "hasMagic", [this](std::string magicName) -> bool
    {
        const auto magicID = DBCOM_MAGICID(magicName.c_str());
        fflassert(magicID, magicName);

        return getPlayer()->m_sdLearnedMagicList.has(magicID);
    });

    bindFunction(classTable, "getGold", [this]() -> uint64_t
    {
        return getPlayer()->gold();
    });

    // charge a fee, false when the player can not cover it and nothing is taken
    //
    // gold does not sit in the inventory so removeItem can not reach it
    bindFunction(classTable, "removeGold", [this](int count) -> bool
    {
        fflassert(count > 0);
        if(getPlayer()->gold() < to_uz(count)){
            return false;
        }

        getPlayer()->setGold(getPlayer()->gold() - to_uz(count));
        return true;
    });

    bindFunction(classTable, "getGender", [this]() -> bool
    {
        return getPlayer()->gender();
    });

    bindFunction(classTable, "getGuildName", [this](sol::this_state s) -> sol::object
    {
        if(const auto &guild = getPlayer()->m_guild){
            return sol::make_object(sol::state_view(s), guild->guildName);
        }
        return sol::lua_nil;
    });

    // gold and one item are the cost, taken only after the guild is created, itemID 0 for no item
    // returns GUILDERR_NONE or the reason it failed
    bindFunction(classTable, "createGuild", [this](std::string guildName, int gold, int itemID) -> int
    {
        fflassert(gold >= 0, gold);
        fflassert(itemID >= 0, itemID);
        return getPlayer()->createGuild(guildName, to_uz(gold), to_u32(itemID));
    });

    bindFunction(classTable, "isGuildLeader", [this]() -> bool
    {
        const auto &guild = getPlayer()->m_guild;
        return guild && guild->rank == GUILDRANK_LEADER;
    });

    // gold is taken only when the war gets declared, returns GUILDERR_NONE or the reason it failed
    bindFunction(classTable, "declareGuildWar", [this](std::string enemyName, int gold) -> int
    {
        fflassert(gold >= 0, gold);
        return getPlayer()->declareGuildWar(enemyName, to_uz(gold));
    });

    // 战士 / 道士 / 法师, a list because a character can hold more than one
    bindFunction(classTable, "getJobList", [this]()
    {
        std::vector<std::string> result;
        for(const auto jobstr: jobf::jobName(getPlayer()->job())){
            result.push_back(to_cstr(jobstr));
        }
        return sol::as_table(std::move(result));
    });

    bindFunction(classTable, "getName", [this]() -> std::string
    {
        return getPlayer()->name();
    });

    bindFunction(classTable, "getRedName", [this]() -> bool
    {
        return getPlayer()->redName();
    });

    bindFunction(classTable, "getWLItem", [this](int wlType, sol::this_state s) -> sol::object
    {
        if(const auto &item = getPlayer()->m_sdItemStorage.wear.getWLItem(wlType)){
            return luaf::buildLuaObj(sol::state_view(s), item.asLuaVar());
        }
        else{
            return sol::lua_nil;
        }
    });

    bindFunction(classTable, "getTeamLeader", [this](sol::this_state s) -> sol::object
    {
        sol::state_view sv(s);
        if(getPlayer()->m_teamLeader){
            return sol::object(sv, sol::in_place_type<lua_Integer>, getPlayer()->m_teamLeader);
        }
        else{
            return sol::lua_nil;
        }
    });

    bindCoop("_RSVD_NAME_getTeamMemberList", [thisptr = this](this auto, LuaCoopResumer onDone) -> corof::awaitable<>
    {
        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        const auto sdTMLOpt = co_await thisptr->getPlayer()->pullTeamMemberList();
        if(*closed){
            co_return;
        }

        onDone.popOnClose();
        if(sdTMLOpt.has_value()){
            onDone(sol::as_table(sdTMLOpt.value().getUIDList()));
        }
        else{
            onDone();
        }
    });

    bindFunction(classTable, "postRawString", [this](std::string msg)
    {
        getPlayer()->postNetMessage(SM_TEXT, msg);
    });

    bindFunction(classTable, "postParString", [this](std::string xmlString)
    {
        getPlayer()->postNetMessage(SM_PARTEXT, xmlString);
    });

    bindFunction(classTable, "secureItem", [this](uint32_t itemID, uint32_t seqID)
    {
        getPlayer()->secureItem(itemID, seqID);
    });

    bindFunction(classTable, "reportSecuredItemList", [this]()
    {
        getPlayer()->reportSecuredItemList();
    });

    bindFunction(classTable, "repairItem", [this](uint32_t itemID, uint32_t seqID, bool special) -> bool
    {
        return getPlayer()->repairInventoryItem(itemID, seqID, special);
    });

    // returns {currDuration, maxDuration}, or nil if the item doesn't exist or has no durability
    bindFunction(classTable, "queryItemDuration", [this](uint32_t itemID, uint32_t seqID, sol::this_state s) -> sol::object
    {
        if(const auto &ir = DBCOM_ITEMRECORD(itemID); ir && !ir.isGold()){
            if(const auto item = getPlayer()->findInventoryItem(itemID, seqID); item && item->duration[1] > 0){
                return luaf::buildLuaObj(sol::state_view(s), luaf::buildLuaVar(std::array<int, 2>
                {
                    to_d(item->duration[0]),
                    to_d(item->duration[1]),
                }));
            }
        }
        return sol::lua_nil;
    });

    bindFunction(classTable, "addItem", [this](int itemID, int itemCount)
    {
        const auto &ir = DBCOM_ITEMRECORD(itemID);
        fflassert(ir);
        fflassert(itemCount > 0);

        for(auto item: SDItem::buildItemList(to_u32(itemID), to_uz(itemCount))){
            if(item.isGold()){
                if(!getPlayer()->addGold(item.count)){
                    throw fflpanic("gold exceeds SYS_MAXGOLD: gold = {}, add = {}", getPlayer()->gold(), item.count);
                }
            }
            else{
                getPlayer()->addInventoryItem(std::move(item), false);
            }
        }
    });

    bindFunction(classTable, "addExp", [this](int exp)
    {
        fflassert(exp > 0, exp);
        getPlayer()->gainExp(exp);
    });

    bindFunction(classTable, "getViewRange", [this]() -> int
    {
        return getPlayer()->viewRange();
    });

    // owned horse: 0 none, 1 褐色马, 2 白马, 3 黑马
    bindFunction(classTable, "getHorse", [this]() -> int
    {
        return getPlayer()->m_horse;
    });

    bindFunction(classTable, "setHorse", [this](int horse)
    {
        fflassert((horse == HORSE_NONE) || (horse >= HORSE_BEGIN && horse < HORSE_END), horse);
        getPlayer()->setHorse(horse);
    });

    bindFunction(classTable, "onHorse", [this]() -> bool
    {
        return getPlayer()->onHorse();
    });

    bindFunction(classTable, "addViewRange", [this](int added) -> int
    {
        getPlayer()->setViewRange(getPlayer()->viewRange() + added);
        return getPlayer()->viewRange();
    });

    // hand over an item the player can not take off once worn, see SDItem::EA_BIND
    //
    // returns the seqID, a quest needs it to tell the lent copy from one the player already
    // had, and to take the right one back
    bindFunction(classTable, "addBoundItem", [this](int itemID) -> uint32_t
    {
        const auto &ir = DBCOM_ITEMRECORD(itemID);
        fflassert(ir);

        auto itemList = SDItem::buildItemList(to_u32(itemID), 1);
        fflassert(itemList.size() == 1, itemList.size());

        auto item = itemList.front();
        fflassert(!item.isGold());

        item.extAttrList.insert(SDItem::build_EA_BIND(true));
        return getPlayer()->addInventoryItem(std::move(item), false).seqID;
    });

    // take a worn item away outright, the one path EA_BIND does not block
    bindFunction(classTable, "removeWearItem", [this](int wltype) -> bool
    {
        if(!getPlayer()->m_sdItemStorage.wear.getWLItem(wltype)){
            return false;
        }

        getPlayer()->setWLItem(wltype, {});
        getPlayer()->dbRemoveWearItem(wltype);

        // same teardown the manual disarm does, so anything hooked on the slot lets go
        getPlayer()->triggerWLOff(wltype);
        return true;
    });

    bindFunction(classTable, "deliverItem", [this](int itemID, int itemCount) -> std::string
    {
        fflassert(itemID > 0);
        fflassert(itemCount > 0);
        return getPlayer()->sendDelivery(SDItem::buildItemList(to_u32(itemID), to_uz(itemCount)));
    });

    bindFunction(classTable, "removeItem", [this](int itemID, int seqID, int count) -> bool
    {
        fflassert(itemID >  0, itemID);
        fflassert( seqID >= 0,  seqID);
        fflassert( count >  0,  count);

        const auto argItemID = to_u32(itemID);
        const auto argSeqID  = to_u32( seqID);
        const auto argCount  = to_uz ( count);

        const auto &ir = DBCOM_ITEMRECORD(argItemID);
        fflassert(ir);

        if(ir.isGold()){
            fflassert(argSeqID == 0, argSeqID);
            if(getPlayer()->m_sdItemStorage.gold >= argCount){
                getPlayer()->setGold(getPlayer()->m_sdItemStorage.gold - argCount);
                return true;
            }
            else{
                return false;
            }
        }
        else if(argSeqID > 0){
            fflassert(argCount == 1, argCount);
            return getPlayer()->removeInventoryItem(argItemID, argSeqID) > 0;
        }
        else{
            fflassert(argCount > 0);
            if(getPlayer()->hasInventoryItem(argItemID, argSeqID, argCount)){
                getPlayer()->removeInventoryItem(argItemID, 0, argCount);
                return true;
            }
            else{
                return false;
            }
        }
    });

    // take up to count copies away and say how many that was
    //
    // removeItem is all or nothing, which legacy scripts do not expect: they clear a material
    // out with an oversized take, e.g. take 蛆卵 20 to drop however many the player is holding
    bindFunction(classTable, "removeUpToItem", [this](int itemID, int count) -> size_t
    {
        fflassert(itemID > 0, itemID);
        fflassert( count > 0,  count);

        const auto &ir = DBCOM_ITEMRECORD(itemID);
        fflassert(ir);
        fflassert(!ir.isGold());

        return getPlayer()->removeInventoryItem(to_u32(itemID), 0, to_uz(count));
    });

    bindFunction(classTable, "hasItem", [this](int itemID, int seqID, size_t count) -> bool
    {
        fflassert(itemID >  0, itemID);
        fflassert( seqID >= 0,  seqID);
        fflassert( count >  0,  count);

        return getPlayer()->hasInventoryItem(to_u32(itemID), to_u32(seqID), count);
    });

    bindFunction(classTable, "hasItemQuality", [this](uint32_t itemID, int minQuality, size_t count) -> bool
    {
        return getPlayer()->m_sdItemStorage.inventory.getQualityItemList(itemID, minQuality, count).has_value();
    });

    bindFunction(classTable, "removeItemQuality", [this](uint32_t itemID, int minQuality, size_t count) -> bool
    {
        const auto items = getPlayer()->m_sdItemStorage.inventory.getQualityItemList(itemID, minQuality, count);
        if(!items.has_value()){
            return false;
        }

        // Preflight and removal run in one actor call: never consume lower-quality copies.
        for(const auto &item: items.value()){
            const auto removed = getPlayer()->removeInventoryItem(item.itemID, item.seqID, item.count);
            fflassert(removed == item.count, removed, item.count);
        }
        return true;
    });

    bindFunction(classTable, "dbGetVar", [this](std::string var, sol::this_state s)
    {
        return luaf::buildLuaObj(sol::state_view(s), getPlayer()->dbGetVar(var));
    });

    bindFunction(classTable, "dbSetVar", [this](std::string var, sol::object value)
    {
        getPlayer()->dbSetVar(var, luaf::buildLuaVar(value));
    });

    bindFunction(classTable, "dbHasVar", [this](std::string var, sol::this_state s)
    {
        auto &&[found, value] = getPlayer()->dbHasVar(var);

        sol::state_view sv(s);
        std::vector<sol::object> resList;

        if(found){
            resList.reserve(2);
            resList.push_back(sol::object(sv, sol::in_place_type<bool>, true));
            resList.push_back(luaf::buildLuaObj(sv, std::move(value)));
        }
        else{
            resList.reserve(1);
            resList.push_back(sol::object(sv, sol::in_place_type<bool>, false));
        }

        return sol::as_returns(resList);
    });

    bindFunction(classTable, "dbRemoveVar", [this](std::string var)
    {
        getPlayer()->dbRemoveVar(std::move(var));
    });

    bindFunction("_RSVD_NAME_reportQuestDespList", [this](sol::object obj)
    {
        fflassert(obj.is<sol::table>(), luaf::luaObjTypeString(obj));
        SDQuestDespList sdQDL {};

        for(const auto &[quest, table]: obj.as<sol::table>()){
            fflassert(quest.is<std::string>(), luaf::luaObjTypeString(quest));
            fflassert(table.is<sol::table >(), luaf::luaObjTypeString(table));

            for(const auto &[fsm, desp]: table.as<sol::table>()){
                fflassert(fsm .is<std::string>(), luaf::luaObjTypeString(fsm ));
                fflassert(desp.is<std::string>(), luaf::luaObjTypeString(desp));
                sdQDL[quest.as<std::string>()][fsm.as<std::string>()] = desp.as<std::string>();
            }
        }

        getPlayer()->postNetMessage(SM_QUESTDESPLIST, cerealf::serialize(sdQDL));
    });

    // a map id or a map uid, whichever the script has
    //
    // an id is a small integer with an empty type field and a uid carries UID_MAP in it, so
    // isMap tells them apart with no ambiguity. this matters because a map name only ever
    // resolves to the base copy: an instance map can only be reached by uid
    bindCoop("_RSVD_NAME_spaceMove", [thisptr = this](this auto, LuaCoopResumer onDone, uint64_t argMap, int argX, int argY) -> corof::awaitable<>
    {
        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        const auto argMapUID = uidf::isMap(argMap) ? argMap : uidsf::getBaseMapUID(to_u32(argMap));

        const auto &mr = DBCOM_MAPRECORD(uidf::getMapID(argMapUID));
        fflassert(mr, uidf::getUIDString(argMapUID));

        fflassert(argX >= 0, argX);
        fflassert(argY >= 0, argY);

        if(argMapUID == thisptr->getPlayer()->mapUID()){
            const auto moved = co_await thisptr->getPlayer()->requestSpaceMove(argX, argY, false);
            if(*closed){
                co_return;
            }

            onDone.popOnClose();
            if(moved){
                onDone(thisptr->getPlayer()->mapID(), thisptr->getPlayer()->X(), thisptr->getPlayer()->Y());
            }
            else{
                onDone();
            }
        }
        else{
            const auto switched = co_await thisptr->getPlayer()->requestMapSwitch(argMapUID, argX, argY, false);
            if(*closed){
                co_return;
            }

            onDone.popOnClose();
            if(switched){
                onDone(thisptr->getPlayer()->mapID(), thisptr->getPlayer()->X(), thisptr->getPlayer()->Y());
            }
            else{
                onDone();
            }
        }
    });

    bindCoop("_RSVD_NAME_randomMove", [thisptr = this](this auto, LuaCoopResumer onDone) -> corof::awaitable<>
    {
        const auto newGLocOpt = [thisptr]() -> std::optional<std::pair<int, int>>
        {
            for(int startDir = pathf::getRandDir(), i = 0; i < 8; ++i){
                if(const auto [newX, newY] = pathf::getFrontGLoc(thisptr->getPlayer()->X(), thisptr->getPlayer()->Y(), pathf::getNextDir(startDir, i)); thisptr->getPlayer()->mapBin()->groundValid(newX, newY)){
                    return std::make_pair(newX, newY);
                }
            }
            return std::nullopt;
        }();

        if(!newGLocOpt.has_value()){
            onDone();
            co_return;
        }

        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        const auto oldX = thisptr->getPlayer()->X();
        const auto oldY = thisptr->getPlayer()->Y();
        const auto [newX, newY] = newGLocOpt.value();

        const auto moved = co_await thisptr->getPlayer()->requestMove(newX, newY, SYS_DEFSPEED, false, false);
        if(*closed){
            co_return;
        }

        onDone.popOnClose();

        // player doesn't sendback its move to client in requestMove() because player's move usually driven by client
        // but here need to sendback the forced move since it's driven by server

        if(moved){
            thisptr->getPlayer()->reportAction(thisptr->getPlayer()->UID(), thisptr->getPlayer()->mapUID(), ActionMove
            {
                .speed = SYS_DEFSPEED,
                .x = oldX,
                .y = oldY,
                .aimX = thisptr->getPlayer()->X(),
                .aimY = thisptr->getPlayer()->Y(),
            });

            onDone(thisptr->getPlayer()->mapID(), thisptr->getPlayer()->X(), thisptr->getPlayer()->Y());
        }
        else{
            onDone();
        }
    });

    // bindings below drive a player without its client, i.e. 自动打怪 by a hosted player
    // they run after the lua thread yields, runtime failures are results, never throws

    // returns {x, y} of uid in view on the same map, or nil
    bindFunction(classTable, "getInViewCOLocation", [this](uint64_t uid, sol::this_state s) -> sol::object
    {
        if(const auto coLocPtr = getPlayer()->getInViewCOPtr(uid); coLocPtr && coLocPtr->mapUID == getPlayer()->mapUID()){
            return luaf::buildLuaObj(sol::state_view(s), luaf::buildLuaVar(std::array<int, 2>
            {
                coLocPtr->x,
                coLocPtr->y,
            }));
        }
        return sol::lua_nil;
    });

    // monsters in view without master and not guards, alive, nearest first
    bindCoop("_RSVD_NAME_getWildMonsterList", [thisptr = this](this auto, LuaCoopResumer onDone) -> corof::awaitable<>
    {
        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        // copy, m_inViewCOList changes during the queries
        std::vector<COLocation> coLocList;
        for(const auto &[uid, coLoc]: thisptr->getPlayer()->m_inViewCOList){
            if(uidf::isMonster(uid) && !uidf::isGuardMode(uid) && coLoc.mapUID == thisptr->getPlayer()->mapUID()){
                coLocList.push_back(coLoc);
            }
        }

        std::sort(coLocList.begin(), coLocList.end(), [x = thisptr->getPlayer()->X(), y = thisptr->getPlayer()->Y()](const COLocation &lhs, const COLocation &rhs)
        {
            return mathf::LDistance2(x, y, lhs.x, lhs.y) < mathf::LDistance2(x, y, rhs.x, rhs.y);
        });

        std::vector<uint64_t> uidList;
        for(const auto &coLoc: coLocList){
            // a monster without master is its own final master, 0 if it's gone
            const auto finalMasterUID = co_await thisptr->getPlayer()->queryFinalMaster(coLoc.uid);
            if(*closed){
                co_return;
            }

            if(finalMasterUID != coLoc.uid){
                continue;
            }

            const auto dead = co_await thisptr->getPlayer()->queryDead(coLoc.uid);
            if(*closed){
                co_return;
            }

            if(!dead){
                uidList.push_back(coLoc.uid);
            }
        }

        onDone.popOnClose();
        onDone(sol::as_table(uidList));
    });

    // one step toward (x, y), the grid can be occupied, i.e. by the target to approach
    bindCoop("_RSVD_NAME_moveToward", [thisptr = this](this auto, LuaCoopResumer onDone, int argX, int argY) -> corof::awaitable<>
    {
        const auto nextGLocOpt = [thisptr, argX, argY]() -> std::optional<std::pair<int, int>>
        {
            const auto player = thisptr->getPlayer();
            if(!player->canMove(true)){
                return std::nullopt;
            }

            if(!player->mapBin()->validC(argX, argY) || (player->X() == argX && player->Y() == argY)){
                return std::nullopt;
            }

            BattleObject::BOPathFinder finder(player, 1);
            if(!finder.search(player->X(), player->Y(), player->Direction(), argX, argY).hasPath()){
                return std::nullopt;
            }

            if(const auto pathList = finder.getPathNode(); pathList.size() >= 2){
                return std::make_pair(pathList.at(1).X, pathList.at(1).Y);
            }
            return std::nullopt;
        }();

        if(!nextGLocOpt.has_value()){
            onDone(false);
            co_return;
        }

        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        thisptr->getPlayer()->cancelDirectTrade();

        const auto oldX = thisptr->getPlayer()->X();
        const auto oldY = thisptr->getPlayer()->Y();
        const auto [newX, newY] = nextGLocOpt.value();

        const auto moved = co_await thisptr->getPlayer()->requestMove(newX, newY, SYS_DEFSPEED, false, false);
        if(*closed){
            co_return;
        }

        onDone.popOnClose();
        if(moved){
            thisptr->getPlayer()->dbUpdateMapGLoc();

            // requestMove() doesn't report to own client, see randomMove
            thisptr->getPlayer()->reportAction(thisptr->getPlayer()->UID(), thisptr->getPlayer()->mapUID(), ActionMove
            {
                .speed = SYS_DEFSPEED,
                .x = oldX,
                .y = oldY,
                .aimX = thisptr->getPlayer()->X(),
                .aimY = thisptr->getPlayer()->Y(),
            });
        }
        onDone(moved);
    });

    // one 物理攻击 on uid standing next to the player, false if it's gone, dead or not adjacent
    bindCoop("_RSVD_NAME_attackUID", [thisptr = this](this auto, LuaCoopResumer onDone, uint64_t targetUID) -> corof::awaitable<>
    {
        const auto player = thisptr->getPlayer();
        const auto coLocPtr = player->getInViewCOPtr(targetUID);

        if(!player->canAttack(true) || !coLocPtr || coLocPtr->mapUID != player->mapUID()){
            onDone(false);
            co_return;
        }

        if(const auto d2 = mathf::LDistance2(player->X(), player->Y(), coLocPtr->x, coLocPtr->y); d2 != 1 && d2 != 2){
            onDone(false);
            co_return;
        }

        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        // canDamageTarget() doesn't check death, a corpse stays in view till it fades out
        const auto dead = co_await thisptr->getPlayer()->queryDead(targetUID);
        if(*closed){
            co_return;
        }

        if(dead){
            onDone.popOnClose();
            onDone(false);
            co_return;
        }

        const ActionAttack attack
        {
            .speed = thisptr->getPlayer()->attackSpeed(),
            .x = thisptr->getPlayer()->X(),
            .y = thisptr->getPlayer()->Y(),
            .aimUID = targetUID,
            .extParam
            {
                .magicID = DBCOM_MAGICID(u8"物理攻击"),
            },
        };

        CMAction cmA;
        std::memset(&cmA, 0, sizeof(cmA));

        cmA.UID = thisptr->getPlayer()->UID();
        cmA.mapUID = thisptr->getPlayer()->mapUID();
        cmA.action = attack;

        // same path as a client attack, it does the range check, damage and weapon wear
        co_await thisptr->getPlayer()->onCMActionAttack(cmA);
        if(*closed){
            co_return;
        }

        onDone.popOnClose();
        thisptr->getPlayer()->reportAction(thisptr->getPlayer()->UID(), thisptr->getPlayer()->mapUID(), attack);
        onDone(true);
    });

    bindCoop("_RSVD_NAME_queryQuestTriggerList", [thisptr = this](this auto, LuaCoopResumer onDone, int triggerType) -> corof::awaitable<>
    {
        fflassert(triggerType >= SYS_ON_BEGIN, triggerType);
        fflassert(triggerType <  SYS_ON_END  , triggerType);

        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        AMQueryQuestTriggerList amQQTL;
        std::memset(&amQQTL, 0, sizeof(amQQTL));
        amQQTL.type = triggerType;

        const auto rmpk = co_await thisptr->getPlayer()->m_actorPod->send(uidf::getServiceCoreUID(), {AM_QUERYQUESTTRIGGERLIST, amQQTL});
        if(*closed){
            co_return;
        }

        onDone.popOnClose();
        switch(rmpk.type()){
            case AM_OK:
                {
                    onDone(rmpk.template deserialize<std::vector<uint64_t>>());
                    break;
                }
            default:
                {
                    onDone();
                    break;
                }
        }
    });

    constexpr static unsigned char luaScript []
    {
        #embed "player.lua" suffix(,)
        '\0'
    };
    pfrCheck(execRawString(to_rawcstr(luaScript)));
}

Player::Player(const SDInitPlayer &initParam)
    : BattleObject(uidf::getPlayerUID(initParam.dbid), initParam.mapUID, initParam.x, initParam.y, DIR_DOWN)
    , m_exp(std::min<size_t>(initParam.exp, SYS_SUMEXP(SYS_MAXLEVEL)))
    , m_gender(initParam.gender)
    , m_job(initParam.job)
    , m_name(initParam.name)
    , m_pkPoint(initParam.pkPoint)
    , m_viewRange(std::clamp<int>(initParam.viewRange, 1, SYS_MAX_VIEWR))
    , m_hair(initParam.hair)
    , m_hairColor(initParam.hairColor)
    , m_horse((initParam.horse >= HORSE_BEGIN && initParam.horse < HORSE_END) ? initParam.horse : to_d(HORSE_NONE))
{
    m_sdHealth.uid = UID();
    m_sdHealth.hp = initParam.hp;
    m_sdHealth.mp = initParam.mp;
    m_sdHealth.maxHP = maxHP();
    m_sdHealth.maxMP = maxMP();
    m_sdHealth.hpRecover = 1;
    m_sdHealth.hpRecover = 1;

    m_sdItemStorage.gold = initParam.gold;

    dbLoadWear();
    dbLoadBelt();
    m_sdItemStorage.inventory = dbLoadInventory(dbid());
    loadStall();
    dbLoadFriendList();
    dbLoadLearnedMagic();
    dbLoadPlayerConfig();
    m_guild = dbLoadGuildMembership(dbid());
}

corof::awaitable<> Player::onActivate()
{
    co_await BattleObject::onActivate();
    m_luaRunner = std::make_unique<Player::LuaThreadRunner>(this);
    m_luaRunner->spawn(m_threadKey++, "_RSVD_NAME_setupQuests()");
}

corof::awaitable<> Player::onActorMsg(const ActorMsgPack &mpk)
{
    switch(mpk.type()){
        case AM_BADACTORPOD:
            {
                return on_AM_BADACTORPOD(mpk);
            }
        case AM_OBSERVE:
            {
                return on_AM_OBSERVE(mpk);
            }
        case AM_QUERYHEALTH:
            {
                return on_AM_QUERYHEALTH(mpk);
            }
        case AM_CHECKMASTER:
            {
                return on_AM_CHECKMASTER(mpk);
            }
        case AM_MAPSWITCHTRIGGER:
            {
                return on_AM_MAPSWITCHTRIGGER(mpk);
            }
        case AM_QUERYLOCATION:
            {
                return on_AM_QUERYLOCATION(mpk);
            }
        case AM_QUERYFRIENDTYPE:
            {
                return on_AM_QUERYFRIENDTYPE(mpk);
            }
        case AM_QUERYREDNAME:
            {
                return on_AM_QUERYREDNAME(mpk);
            }
        case AM_EXP:
            {
                return on_AM_EXP(mpk);
            }
        case AM_GRANTITEMLIST:
            {
                return on_AM_GRANTITEMLIST(mpk);
            }
        case AM_ADDBUFF:
            {
                return on_AM_ADDBUFF(mpk);
            }
        case AM_REMOVEBUFF:
            {
                return on_AM_REMOVEBUFF(mpk);
            }
        case AM_MISS:
            {
                return on_AM_MISS(mpk);
            }
        case AM_HEAL:
            {
                return on_AM_HEAL(mpk);
            }
        case AM_ACTION:
            {
                return on_AM_ACTION(mpk);
            }
        case AM_ATTACK:
            {
                return on_AM_ATTACK(mpk);
            }
        case AM_DEADFADEOUT:
            {
                return on_AM_DEADFADEOUT(mpk);
            }
        case AM_BINDCHANNEL:
            {
                return on_AM_BINDCHANNEL(mpk);
            }
        case AM_REBINDCHANNEL:
            {
                return on_AM_REBINDCHANNEL(mpk);
            }
        case AM_SENDPACKAGE:
            {
                return on_AM_SENDPACKAGE(mpk);
            }
        case AM_RECVPACKAGE:
            {
                return on_AM_RECVPACKAGE(mpk);
            }
        case AM_QUERYUIDBUFF:
            {
                return on_AM_QUERYUIDBUFF(mpk);
            }
        case AM_QUERYCORECORD:
            {
                return on_AM_QUERYCORECORD(mpk);
            }
        case AM_BADCHANNEL:
            {
                return on_AM_BADCHANNEL(mpk);
            }
        case AM_OFFLINE:
            {
                return on_AM_OFFLINE(mpk);
            }
        case AM_CODISAPPEAR:
            {
                return on_AM_CODISAPPEAR(mpk);
            }
        case AM_QUERYCONAME:
            {
                return on_AM_QUERYCONAME(mpk);
            }
        case AM_QUERYPLAYERWLDESP:
            {
                return on_AM_QUERYPLAYERWLDESP(mpk);
            }
        case AM_REMOVEGROUNDITEM:
            {
                return on_AM_REMOVEGROUNDITEM(mpk);
            }
        case AM_CORECORD:
            {
                return on_AM_CORECORD(mpk);
            }
        case AM_NOTIFYDEAD:
            {
                return on_AM_NOTIFYDEAD(mpk);
            }
        case AM_REMOTECALL:
            {
                return on_AM_REMOTECALL(mpk);
            }
        case AM_REQUESTJOINTEAM:
            {
                return on_AM_REQUESTJOINTEAM(mpk);
            }
        case AM_REQUESTLEAVETEAM:
            {
                return on_AM_REQUESTLEAVETEAM(mpk);
            }
        case AM_JOINTEAM:
            {
                return on_AM_JOINTEAM(mpk);
            }
        case AM_QUERYTEAMINFO:
            {
                return on_AM_QUERYTEAMINFO(mpk);
            }
        case AM_TRANSFERTEAMLEADER:
            {
                return on_AM_TRANSFERTEAMLEADER(mpk);
            }
        case AM_QUERYTEAMPLAYER:
            {
                return on_AM_QUERYTEAMPLAYER(mpk);
            }
        case AM_QUERYTEAMMEMBERLIST:
            {
                return on_AM_QUERYTEAMMEMBERLIST(mpk);
            }
        case AM_TEAMUPDATE:
            {
                return on_AM_TEAMUPDATE(mpk);
            }
        case AM_PLAYERSAY:
            {
                return on_AM_PLAYERSAY(mpk);
            }
        case AM_PLAYERBROADCAST:
            {
                return on_AM_PLAYERBROADCAST(mpk);
            }
        case AM_ACCEPTDIRECTTRADE:
            {
                return on_AM_ACCEPTDIRECTTRADE(mpk);
            }
        case AM_REJECTDIRECTTRADE:
            {
                return on_AM_REJECTDIRECTTRADE(mpk);
            }
        case AM_UPDATEDIRECTTRADE:
            {
                return on_AM_UPDATEDIRECTTRADE(mpk);
            }
        case AM_COMPLETEDIRECTTRADE:
            {
                return on_AM_COMPLETEDIRECTTRADE(mpk);
            }
        case AM_DIRECTTRADEERROR:
            {
                return on_AM_DIRECTTRADEERROR(mpk);
            }
        case AM_CANCELDIRECTTRADE:
            {
                return on_AM_CANCELDIRECTTRADE(mpk);
            }
        case AM_STALLSOLD:
            {
                return on_AM_STALLSOLD(mpk);
            }
        case AM_GUILDUPDATE:
            {
                return on_AM_GUILDUPDATE(mpk);
            }
        case AM_GUILDCHAT:
            {
                return on_AM_GUILDCHAT(mpk);
            }
        default:
            {
                throw fflvalue(mpk.str(UID()));
            }
    }
}

corof::awaitable<> Player::operateNet(uint8_t nType, const uint8_t *pData, size_t nDataLen, uint64_t respID)
{
    switch(nType){
#define _support_cm(cm) case cm: return net_##cm(nType, pData, nDataLen, respID)
        _support_cm(CM_ACTION                    );
        _support_cm(CM_BUY                       );
        _support_cm(CM_ADDFRIEND                 );
        _support_cm(CM_ACCEPTADDFRIEND           );
        _support_cm(CM_REJECTADDFRIEND           );
        _support_cm(CM_BLOCKPLAYER               );
        _support_cm(CM_CHATMESSAGE               );
        _support_cm(CM_PLAYERSAY                 );
        _support_cm(CM_PLAYERBROADCAST           );
        _support_cm(CM_CONSUMEITEM               );
        _support_cm(CM_DROPITEM                  );
        _support_cm(CM_MAKEITEM                  );
        _support_cm(CM_NPCEVENT                  );
        _support_cm(CM_PICKUP                    );
        _support_cm(CM_PING                      );
        _support_cm(CM_QUERYCORECORD             );
        _support_cm(CM_QUERYBASEMAPUID           );
        _support_cm(CM_QUERYGOLD                 );
        _support_cm(CM_QUERYCONAME               );
        _support_cm(CM_QUERYPLAYERWLDESP         );
        _support_cm(CM_QUERYCHATPEERLIST         );
        _support_cm(CM_QUERYCHATMESSAGE          );
        _support_cm(CM_QUERYSELLITEMLIST         );
        _support_cm(CM_QUERYUIDBUFF              );
        _support_cm(CM_REQUESTADDHEALTH          );
        _support_cm(CM_REQUESTADDEXP             );
        _support_cm(CM_REQUESTEQUIPBELT          );
        _support_cm(CM_REQUESTEQUIPWEAR          );
        _support_cm(CM_REQUESTGRABBELT           );
        _support_cm(CM_REQUESTCONSUMEBELT        );
        _support_cm(CM_REQUESTGRABWEAR           );
        _support_cm(CM_REQUESTJOINTEAM           );
        _support_cm(CM_REQUESTDIE                );
        _support_cm(CM_REQUESTREVIVE             );
        _support_cm(CM_REQUESTLOGOUT             );
        _support_cm(CM_REQUESTHOSTOFFLINE        );
        _support_cm(CM_REQUESTKILLPETS           );
        _support_cm(CM_REQUESTLEAVETEAM          );
        _support_cm(CM_CREATETEAM                );
        _support_cm(CM_SETTEAMREQUIREMENT        );
        _support_cm(CM_QUERYTEAMINFO             );
        _support_cm(CM_TRANSFERTEAMLEADER        );
        _support_cm(CM_SETFOLLOWTEAMLEADER       );
        _support_cm(CM_REQUESTRETRIEVESECUREDITEM);
        _support_cm(CM_REQUESTLATESTCHATMESSAGE  );
        _support_cm(CM_QUERYRANKING              );
        _support_cm(CM_CLAIMDELIVERY             );
        _support_cm(CM_QUERYAUCTIONITEMLIST      );
        _support_cm(CM_REGISTERAUCTIONITEM       );
        _support_cm(CM_BUYAUCTIONITEM            );
        _support_cm(CM_UNREGISTERAUCTIONITEM     );
        _support_cm(CM_REQUESTSPACEMOVE          );
        _support_cm(CM_SETMAGICKEY               );
        _support_cm(CM_SETRUNTIMECONFIG          );
        _support_cm(CM_CREATECHATGROUP           );
        _support_cm(CM_REQUESTDIRECTTRADE        );
        _support_cm(CM_RESPONDDIRECTTRADE        );
        _support_cm(CM_UPDATEDIRECTTRADE         );
        _support_cm(CM_COMMITDIRECTTRADE         );
        _support_cm(CM_CANCELDIRECTTRADE         );
        _support_cm(CM_ADDSTALLITEM              );
        _support_cm(CM_REMOVESTALLITEM           );
        _support_cm(CM_STARTSTALL                );
        _support_cm(CM_CLOSESTALL                );
        _support_cm(CM_QUERYSTALL                );
        _support_cm(CM_BUYSTALLITEM              );
        _support_cm(CM_QUERYPLAYERGUILD          );
        _support_cm(CM_INVITEGUILDMEMBER         );
        _support_cm(CM_RESPONDGUILDINVITE        );
        _support_cm(CM_LEAVEGUILD                );
        _support_cm(CM_KICKGUILDMEMBER           );
        _support_cm(CM_TRANSFERGUILDLEADER       );
        _support_cm(CM_DISBANDGUILD              );
        _support_cm(CM_QUERYGUILDINFO            );
        _support_cm(CM_SETGUILDNOTICE            );
        _support_cm(CM_SETGUILDMEMBERTITLE       );
        _support_cm(CM_GUILDCHAT                 );
        _support_cm(CM_CLIENTPLATFORM            );
        _support_cm(CM_MOUNT                     );
        _support_cm(CM_STOPSERVER                );
        _support_cm(CM_QUERYSERVERSTATUS         );
        _support_cm(CM_SETLANDISCOVERABLE        );
        default:
            {
                throw fflvalue(ClientMsg(nType).name());
            }
#undef _support_cm
    }
}

void Player::reportCO(uint64_t toUID)
{
    if(!toUID){
        return;
    }

    AMCORecord amCOR;
    std::memset(&amCOR, 0, sizeof(amCOR));

    amCOR.UID = UID();
    amCOR.mapUID = mapUID();
    amCOR.Player.gender = gender();
    amCOR.Player.job = job();
    amCOR.Player.teamLeader = (m_teamLeader == UID());
    amCOR.Player.stall = stallSelling();
    amCOR.Player.horse = ridingHorse();
    amCOR.Player.Level = level();

    if(m_sdHealth.dead()){
        amCOR.action = ActionDie
        {
            .x = X(),
            .y = Y(),
        };
    }
    else{
        amCOR.action = makeActionStand();
    }
    m_actorPod->post(toUID, {AM_CORECORD, amCOR});
}

void Player::reportStand()
{
    // the stand makes the client drop its queued actions and walk to where the server has the player
    // log what the server was handling and who called, to tell why, the CM_ACTION handled is the queue front, empty if it's not from one

    if(g_server->argParser->sharedConfig().tracePlayerPullback){
        const auto now = hres_tstamp().to_msec();
        const auto cmAction = [this]() -> std::string
        {
            if(m_cmActionQueue.empty()){
                return "no CM_ACTION handled";
            }

            const auto &cmA = m_cmActionQueue.front();
            return str_printf("handling %s (%d, %d) -> (%d, %d), direction %d, interrupt %d, %zu queued", actionName(cmA.action), cmA.action.x, cmA.action.y, cmA.action.aimX, cmA.action.aimY, cmA.action.direction, to_d(cmA.flags & ACTF_INTERRUPT), m_cmActionQueue.size());
        }();

        const auto lastHop = [now, this]() -> std::string
        {
            if(!m_lastHop.has_value()){
                return "no last hop";
            }

            const auto &hop = m_lastHop.value();
            return str_printf("last hop (%d, %d) -> (%d, %d)%s started %lld ms ago", hop.x, hop.y, hop.endX, hop.endY, (hop.mapUID == mapUID()) ? "" : " on another map", to_lld(now) - to_lld(hop.startTime));
        }();

        g_server->addLog(LOGTYPE_WARNING, "Player %llu pulled back to (%d, %d), direction %d: %s, %s, next hop in %lld ms", to_llu(UID()), X(), Y(), Direction(), cmAction.c_str(), lastHop.c_str(), to_lld(m_nextMoveTime) - to_lld(now));
        ffldumpstack([this](int i, const char *frame)
        {
            g_server->addLog(LOGTYPE_WARNING, "Player %llu pulled back [%d] %s", to_llu(UID()), i, frame);
        });
    }

    // the stand carries the new count, actions the client sends before it gets the stand still carry the old one
    m_pullbackCount++;
    reportAction(UID(), mapUID(), makeActionStand());
}

void Player::traceRefusedMove(int dstX, int dstY, bool interrupt, const char *refuser) const
{
    // the creatures this player's list has on the move's grids, what its own check sees
    // the map keeps its own grids, it logs them when it refuses, see ServerMap::on_AM_TRYMOVE()

    if(!g_server->argParser->sharedConfig().tracePlayerPullback){
        return;
    }

    const auto dx = dstX - X();
    const auto dy = dstY - Y();
    const auto size = std::max<int>(std::abs(dx), std::abs(dy));

    // an interrupt checks only the destination, it can be any grid near
    std::vector<std::tuple<int, int>> gridLocList;
    if(interrupt){
        gridLocList.emplace_back(dstX, dstY);
    }
    else if(size >= 1 && size <= 3 && (dx == 0 || dy == 0 || std::abs(dx) == std::abs(dy))){
        for(int i = 1; i <= size; ++i){
            gridLocList.emplace_back(X() + dx / size * i, Y() + dy / size * i);
        }
    }

    std::string gridList;
    const auto now = hres_tstamp().to_msec();

    for(const auto &[x, y]: gridLocList){
        for(const auto &[uid, coLoc]: m_inViewCOList){
            if(coLoc.mapUID == mapUID() && coLoc.x == x && coLoc.y == y){
                gridList += str_printf(", (%d, %d) has %s", x, y, uidf::getUIDString(uid).c_str());
                if(uidf::isMonster(uid)){
                    gridList += str_printf(" %s", to_cstr(DBCOM_MONSTERRECORD(uidf::getMonsterID(uid)).name));
                    if(m_slaveList.contains(uid)){
                        gridList += ", own pet";
                    }
                }

                if(coLoc.enterTime){
                    gridList += str_printf(", entered %lld ms ago", to_lld(now) - to_lld(coLoc.enterTime));
                }
                else{
                    gridList += ", there since it came into view";
                }
            }
        }
    }

    g_server->addLog(LOGTYPE_WARNING, "Player %llu move (%d, %d) -> (%d, %d) refused by %s%s", to_llu(UID()), X(), Y(), dstX, dstY, refuser, gridList.empty() ? ", nothing on its grids in the player's list" : gridList.c_str());
}

void Player::reportAction(uint64_t uid, uint64_t actionMapUID, const ActionNode &action, uint64_t masterUID, uint8_t flags)
{
    fflassert(uid);

    SMAction smA;
    std::memset(&smA, 0, sizeof(smA));

    // player can forward CO's action that not on same map
    // this is used for CO map switch, client use it to remove left neighbors

    smA.flags = flags;
    smA.pbc = m_pullbackCount;
    smA.UID = uid;
    smA.masterUID = masterUID;
    smA.mapUID = actionMapUID;
    smA.action = action;

    if(uid == UID() && action.type != ACTION_STAND){
        m_nextMoveTime = std::min<uint64_t>(m_nextMoveTime, hres_tstamp().to_msec() + [&action] -> uint64_t
        {
            // for any actions that server forces the client to play, like hitted, stun or push-back etc
            // add the time delay here, otherwise cheating client can skip the animation
            switch(action.type){
                case ACTION_HITTED:
                    {
                        return SYS_MOTIONTIME(SYS_HITTEDFRAMES, SYS_DEFSPEED);
                    }
                default:
                    {
                        return 0;
                    }
            }
        }());
    }

    postNetMessage(SM_ACTION, smA);
}

void Player::reportCODisappear(uint64_t uid)
{
    fflassert(uid);
    fflassert(uid != UID());

    const SMCODisappear smCD
    {
        .UID = uid,
        .mapUID = mapUID(),
    };
    postNetMessage(SM_CODISAPPEAR, smCD);
}

void Player::reportDeadUID(uint64_t nDeadUID)
{
    SMNotifyDead smND;
    std::memset(&smND, 0, sizeof(smND));

    smND.UID = nDeadUID;
    postNetMessage(SM_NOTIFYDEAD, smND);
}

void Player::reportHealth()
{
    dispatchNetPackage(true, SM_HEALTH, cerealf::serialize(m_sdHealth));
}

void Player::reportNextStrike()
{
    postNetMessage(SM_NEXTSTRIKE);
}

void Player::onDie()
{
    if(stallSelling() || !m_sdStall.empty()){
        closeStall();
    }

    // dismount before ACTION_DIE, client plays the on-foot die
    setOnHorse(false);

    m_luaRunner->spawn(m_threadKey++, "_RSVD_NAME_trigger(SYS_ON_DIE)");
    const ActionDie die
    {
        .x = X(),
        .y = Y(),
    };

    dispatchAction(die);
    reportAction(UID(), mapUID(), die);
}

void Player::onRevive()
{
    m_luaRunner->spawn(m_threadKey++, "_RSVD_NAME_trigger(SYS_ON_REVIVE)");
    const auto stand = makeActionStand();

    dispatchAction(stand);
    reportAction(UID(), mapUID(), stand);
}

corof::awaitable<bool> Player::requestRevive(uint64_t argMapUID, int argX, int argY)
{
    if(argMapUID == mapUID()){
        co_return co_await requestSpaceMove(argX, argY, false, true);
    }
    else{
        co_return co_await requestMapSwitch(argMapUID, argX, argY, false, true);
    }
}

bool Player::dcValid(int, bool)
{
    return true;
}

DamageNode Player::getAttackDamage(int nDC, int) const
{
    const auto node = getCombatNode(m_sdItemStorage.wear, {}, job(), level());
    const double elemRatio = 1.0 + 0.1 * [nDC, &node]() -> int
    {
        const auto &mr = DBCOM_MAGICRECORD(nDC);
        fflassert(mr);

        switch(magicElemID(mr.elem)){
            case MET_FIRE   : return node.dcElem.fire;
            case MET_ICE    : return node.dcElem.ice;
            case MET_LIGHT  : return node.dcElem.light;
            case MET_WIND   : return node.dcElem.wind;
            case MET_HOLY   : return node.dcElem.holy;
            case MET_DARK   : return node.dcElem.dark;
            case MET_PHANTOM: return node.dcElem.phantom;
            default         : return 0;
        }
    }();

    switch(nDC){
            case DBCOM_MAGICID(u8"烈火剑法"):
            case DBCOM_MAGICID(u8"翔空剑法"):
            case DBCOM_MAGICID(u8"莲月剑法"):
            case DBCOM_MAGICID(u8"半月弯刀"):
            case DBCOM_MAGICID(u8"十方斩"  ):
            case DBCOM_MAGICID(u8"攻杀剑术"):
            case DBCOM_MAGICID(u8"刺杀剑术"):
            case DBCOM_MAGICID(u8"物理攻击"):
            {
                return PlainPhyDamage
                {
                    .damage = node.randPickDC(),
                    .dcHit = node.dcHit,
                };
            }
        case DBCOM_MAGICID(u8"灵魂火符"):
        case DBCOM_MAGICID(u8"冰月神掌"):
        case DBCOM_MAGICID(u8"冰月震天"):
            {
                return MagicDamage
                {
                    .magicID = nDC,
                    .damage = to_d(std::lround(node.randPickSC() * elemRatio)),
                    .mcHit = node.mcHit,
                };
            }
        case DBCOM_MAGICID(u8"雷电术"):
        case DBCOM_MAGICID(u8"火球术"):
        case DBCOM_MAGICID(u8"大火球"):
        case DBCOM_MAGICID(u8"疾光电影"):
        case DBCOM_MAGICID(u8"地狱火"):
        case DBCOM_MAGICID(u8"冰沙掌"):
            {
                return MagicDamage
                {
                    .magicID = nDC,
                    .damage = to_d(std::lround(node.randPickMC() * elemRatio)),
                    .mcHit = node.mcHit,
                };
            }
        default:
            {
                return {};
            }
    }
}

bool Player::struckDamage(uint64_t fromUID, const DamageNode &node)
{
    if(!node){
        return false;
    }

    const auto damage = [&node, this]() -> int
    {
        const auto combatNode = getCombatNode(m_sdItemStorage.wear, {}, job(), level());
        if(DBCOM_MAGICID(u8"物理攻击") == to_u32(node.magicID)){
            return std::max<int>(0, node.damage - combatNode.randPickAC());
        }

        const double elemRatio = std::max<double>(0.0, 1.0 + 0.1 * [&node, &combatNode]() -> int
        {
            const auto &mr = DBCOM_MAGICRECORD(node.magicID);
            fflassert(mr);

            switch(magicElemID(mr.elem)){
                case MET_FIRE   : return combatNode.acElem.fire;
                case MET_ICE    : return combatNode.acElem.ice;
                case MET_LIGHT  : return combatNode.acElem.light;
                case MET_WIND   : return combatNode.acElem.wind;
                case MET_HOLY   : return combatNode.acElem.holy;
                case MET_DARK   : return combatNode.acElem.dark;
                case MET_PHANTOM: return combatNode.acElem.phantom;
                default         : return 0;
            }
        }());
        return std::max<int>(0, node.damage - std::lround(combatNode.randPickMAC() * elemRatio));
    }();

    // remember who hit me, this is what makes checkFriend() report FT_ENEMY and lets me
    // hit back regardless of my attack mode, see canDamageTarget()
    //
    // record it even when my armor soaked the whole hit: the attempt is what counts, or a
    // heavily armored player could be farmed forever without ever being allowed to hit back

    if(fromUID && uidf::isPlayer(fromUID)){
        addOffenderDamage(fromUID, damage);
    }

    if(damage > 0){
        updateHealth(-damage);
        if(m_sdHealth.dead()){
            if(fromUID && uidf::isPlayer(fromUID)){
                notifyDead(fromUID);
            }
            return true;
        }
    }

    // armor wears from the blow it takes, not from the damage that gets through,
    // fully soaking a hit is exactly when it should wear

    damageDefendWearItem();
    return true;
}

bool Player::ActionValid(const ActionNode &)
{
    return true;
}

bool Player::directTradeBusy() const
{
    return m_directTradePeerOffer.uid != 0;
}

bool Player::directTradeCoordinator() const
{
    return m_directTradeStarted && UID() < m_directTradePeerOffer.uid;
}

bool Player::directTradeReady() const
{
    return m_directTradeStarted
        && m_directTradeOffer.locked
        && m_directTradePeerOffer.locked;
}

bool Player::directTradeConfirmed() const
{
    return directTradeReady()
        && m_directTradeOffer.confirmed
        && m_directTradePeerOffer.confirmed;
}

void Player::startDirectTrade()
{
    const auto targetUID = m_directTradePeerOffer.uid;
    fflassert(uidf::isPlayer(targetUID));
    fflassert(targetUID != UID());

    m_directTradeStarted = true;
    m_directTradeOffer.clear();
    m_directTradeOffer.uid = UID();
    m_directTradePeerOffer.clear();
    m_directTradePeerOffer.uid = targetUID;
}

void Player::clearDirectTrade()
{
    m_directTradeStarted = false;
    m_directTradeOffer.clear();
    m_directTradePeerOffer.clear();
}

void Player::postDirectTradeError(int error)
{
    SMDirectTradeError smDTE;
    std::memset(&smDTE, 0, sizeof(smDTE));

    smDTE.error = to_u8(error);
    postNetMessage(SM_DIRECTTRADEERROR, smDTE);
}

void Player::commitDirectTrade()
{
    if(!directTradeCoordinator() || !directTradeConfirmed()){
        return;
    }

    if(auto tradeRes = dbCommitDirectTrade(m_directTradeOffer, m_directTradePeerOffer); tradeRes.has_value()){
        fflassert(tradeRes.value().at(0).uid == m_directTradeOffer.uid);
        fflassert(tradeRes.value().at(1).uid == m_directTradePeerOffer.uid);

        m_actorPod->post(m_directTradePeerOffer.uid, {AM_COMPLETEDIRECTTRADE, cerealf::serialize(tradeRes.value().at(1))});
        applyDirectTradeResult(std::move(tradeRes.value().at(0)));
    }
    else{
        AMDirectTradeError amDTE;
        std::memset(&amDTE, 0, sizeof(amDTE));

        amDTE.error = to_u8(tradeRes.error());
        m_actorPod->post(m_directTradePeerOffer.uid, {AM_DIRECTTRADEERROR, amDTE});

        postDirectTradeError(tradeRes.error());
        cancelDirectTrade();
    }
}

void Player::applyDirectTradeResult(SDDirectTradeResult result)
{
    fflassert(result.uid == UID(), result.uid, UID());

    const auto peerUID = m_directTradePeerOffer.uid;
    const auto gainedItemList = m_directTradePeerOffer.itemList;

    m_sdItemStorage.gold = result.gold;
    m_sdItemStorage.inventory = std::move(result.inventory);

    reportGold();
    postNetMessage(SM_INVENTORY, cerealf::serialize(m_sdItemStorage.inventory));

    for(const auto &item: gainedItemList){
        m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_GAINITEM, %llu)", to_llu(item.itemID)));
    }

    clearDirectTrade();

    SMCompleteDirectTrade smCDT;
    std::memset(&smCDT, 0, sizeof(smCDT));

    smCDT.uid = peerUID;
    postNetMessage(SM_COMPLETEDIRECTTRADE, smCDT);
}

void Player::cancelDirectTrade()
{
    // During an established trade only the lower-UID coordinator decides the result
    // The other player sends a cancellation request and keeps server state until the coordinator replies with cancel or completion

    if(m_directTradePeerOffer.uid && m_directTradeStarted){
        if(directTradeCoordinator()){
            SMCloseDirectTrade smCDT;
            std::memset(&smCDT, 0, sizeof(smCDT));

            smCDT.uid = m_directTradePeerOffer.uid;
            postNetMessage(SM_CLOSEDIRECTTRADE, smCDT);

            m_actorPod->post(m_directTradePeerOffer.uid, AM_CANCELDIRECTTRADE);
            clearDirectTrade();
        }
        else{
            m_actorPod->post(m_directTradePeerOffer.uid, AM_CANCELDIRECTTRADE);
        }
    }
}

void Player::dispatchOffline()
{
    cancelDirectTrade();

    if(hasActorPod()){
        AMOffline amO;
        std::memset(&amO, 0, sizeof(amO));

        amO.UID = UID();
        amO.mapUID = mapUID();
        amO.viewRange = viewRange();

        amO.X = X();
        amO.Y = Y();

        m_actorPod->post(mapUID(), {AM_OFFLINE, amO});
        return;
    }

    g_server->addLog(LOGTYPE_WARNING, "Can't dispatch offline event");
}

void Player::reportOffline(uint64_t nUID, uint64_t nMapUID)
{
    fflassert(nUID);
    fflassert(nMapUID);

    // player can initiatively start the offline procedure
    // in this case the m_channID still contains a good channel id, we need to call close

    if(m_channID){
        SMOffline smO;
        std::memset(&smO, 0, sizeof(smO));

        smO.UID = nUID;
        smO.mapUID = nMapUID;
        postNetMessage(SM_OFFLINE, smO);
    }
}

corof::awaitable<> Player::onStopPhase(const ActorMsgPack &)
{
    co_await waitActivated();

    // AM_BINDCHANNEL expects CONNSTATE_BINDING
    // don't log out before it comes, the next AM_STOPPHASE tries again

    if(m_connState == CONNSTATE_BINDING){
        co_return;
    }
    logout();
}

void Player::logout(bool disconnect)
{
    // logout from CONNSTATE_HOSTED has no channel, it behaves as disconnected
    if(m_connState == CONNSTATE_LOGOUT){
        return;
    }

    const auto channID = m_channID;

    // stall lives with the player actor, items go back to inventory
    if(stallSelling() || !m_sdStall.empty()){
        closeStall();
    }

    dispatchOffline();

    if(disconnect){
        reportOffline(UID(), mapUID()); // report self offline
    }
    requestKillPets();
    leaveTeam();

    m_connState = CONNSTATE_LOGOUT;
    m_channID = 0;

    if(channID){
        if(disconnect){
            m_actorPod->closeNet(); // blocking call, channel slot has been destroyed
        }
        else{
            m_actorPod->unbindNet(); // blocking call, channel forwards net messages to service core
        }
    }

    dbUpdateMapGLoc();
    if(m_sdHealth.dead()){
        setHealth(10);
    }

    const auto fnDeactivate = [disconnect, channID, this]()
    {
        if(!disconnect && channID){
            AMPlayerLogout amPL;
            std::memset(&amPL, 0, sizeof(amPL));

            amPL.uid = UID();
            amPL.channID = channID;
            m_actorPod->post(uidf::getServiceCoreUID(), {AM_PLAYERLOGOUT, amPL});
        }
        deactivate();
    };

    m_luaRunner->spawn(m_threadKey++, "_RSVD_NAME_trigger(SYS_ON_OFFLINE)", {}, [fnDeactivate](const sol::protected_function_result &)
    {
        fnDeactivate();
    },

    [fnDeactivate]()
    {
        fnDeactivate();
    });
}

void Player::hostOffline()
{
    if(m_connState != CONNSTATE_ONLINE){
        return;
    }

    // hosted player counts as offline socially, but stays on map as a normal player
    // nothing forces it to logout, a new client logs in to rebind it

    const auto channID = m_channID;

    cancelDirectTrade();
    requestKillPets();
    leaveTeam();

    m_connState = CONNSTATE_HOSTED;
    m_channID = 0;
    m_actorPod->unbindNet(); // blocking call, channel forwards net messages to service core

    AMPlayerHosted amPH;
    std::memset(&amPH, 0, sizeof(amPH));

    amPH.uid = UID();
    amPH.channID = channID;
    m_actorPod->post(uidf::getServiceCoreUID(), {AM_PLAYERHOSTED, amPH});
}

void Player::postNetMessage(uint8_t headCode, const void *buf, size_t bufLen, uint64_t respID)
{
    if(m_channID){
        m_actorPod->postNet(headCode, (const uint8_t *)(buf), bufLen, respID);
    }
}

corof::awaitable<> Player::onCMAction(CMAction cmA)
{
    const auto fnValid = [&cmA, this]() -> bool
    {
        // sent before the client got the last pullback, from where it was before, it's on its way back now
        // dropped silently, refusing it sends one more pullback, which can arrive after the client moved on
        if(cmA.pbc != m_pullbackCount){
            if(g_server->argParser->sharedConfig().tracePlayerPullback){
                g_server->addLog(LOGTYPE_INFO, "Player %llu drops %s (%d, %d) -> (%d, %d), interrupt %d, sent before pullback %llu", to_llu(UID()), actionName(cmA.action), cmA.action.x, cmA.action.y, cmA.action.aimX, cmA.action.aimY, to_d(cmA.flags & ACTF_INTERRUPT), to_llu(m_pullbackCount));
            }
            return false;
        }

        if(stallSelling()){
            reportStand();
            return false;
        }

        // riding allows stand and move only
        if(onHorse() && cmA.action.type != ACTION_STAND && cmA.action.type != ACTION_MOVE){
            reportStand();
            return false;
        }
        return cmA.UID == UID() && cmA.mapUID == mapUID();
    };

    if(!fnValid()){
        co_return;
    }

    // an interrupt is followed by a turn walk of one grid, or a stand, spell or spin kick where it stopped
    // anything else is a client bug or a cheat, refused before the player is moved

    if(cmA.flags & ACTF_INTERRUPT){
        switch(cmA.action.type){
            case ACTION_MOVE:
                {
                    if(mathf::CDistance<int>(cmA.action.x, cmA.action.y, cmA.action.aimX, cmA.action.aimY) != 1){
                        reportStand();
                        co_return;
                    }
                    break;
                }
            case ACTION_STAND:
            case ACTION_SPELL:
            case ACTION_SPINKICK:
                {
                    break;
                }
            default:
                {
                    reportStand();
                    co_return;
                }
        }
    }

    // an interrupt stopped the last hop short at (x, y), where the client draws the hero, the server has it at the hop end
    // a stand, spell or spin kick stays at (x, y): the server takes (x, y) now without broadcasting, its handler broadcasts it with the interrupt flag
    // a turn walk goes from the hop end straight to the walk's end in onCMActionMove(), (x, y) may be taken by then
    // either way the hop is charged only till (x, y), before the hop time check, so a turn walk isn't held back by the part not played

    const auto lastHop = m_lastHop;
    const auto lastHopSg = stdf::guard([&cmA, &lastHop, this]() noexcept
    {
        // a turn walk refused or dropped is charged the whole hop again, and the hop can't be interrupted again
        if((cmA.flags & ACTF_INTERRUPT) && cmA.action.type == ACTION_MOVE && lastHop.has_value() && m_lastHop == lastHop){
            m_nextMoveTime = std::max<uint64_t>(m_nextMoveTime, lastHop.value().startTime + lastHop.value().time);
            m_lastHop.reset();
        }
    });

    if(cmA.flags & ACTF_INTERRUPT){
        const auto reachTime = lastHopReachTime(cmA.action.x, cmA.action.y);
        if(!reachTime.has_value()){
            reportStand();
            co_return;
        }

        if(cmA.action.type != ACTION_MOVE){
            if(!co_await forceFixGridMismatch(cmA.action.x, cmA.action.y, MOVEALLOW_GRACE)){
                reportStand();
                co_return;
            }
            m_lastHop.reset();
        }

        // charged till the client reaches the center of (x, y) at the hop's speed
        // charging less, like till halfway where the client starts to see it as the nearest grid, lets a client gain half a grid on every interrupt
        m_nextMoveTime = std::min<uint64_t>(m_nextMoveTime, reachTime.value());
    }

    if(!g_server->argParser->sharedConfig().disableNextMoveTime){
        if(cmA.action.type == ACTION_MOVE){
            const auto hopTime = SYS_MOTIONTIME(SYS_HOPFRAMES, moveSpeed());
            const auto slack = hopTime * m_hopSlackPercent / 100;
            const auto cap   = hopTime * m_hopCapPercent   / 100;

            if(const auto now = hres_tstamp().to_msec(); now + slack < m_nextMoveTime){
                if(const auto early = m_nextMoveTime - slack - now; early > cap){
                    g_server->addLog(LOGTYPE_WARNING, "Player %llu starts a hop %llu ms too early", to_llu(UID()), to_llu(early));
                    reportStand();
                    co_return;
                }
                else if(!co_await asyncWait(early) || !fnValid()){
                    co_return;
                }
            }
        }
    }

    // don't do dispatchAction(cmA.action) here
    // we may need to filter some actions to anti-cheat, dispatch in onCMActionXXXX(cmA) if legeal

    switch(to_d(cmA.action.type)){
        case ACTION_STAND   : co_await onCMActionStand   (cmA); break;
        case ACTION_MOVE    : co_await onCMActionMove    (cmA); break;
        case ACTION_MINE    : co_await onCMActionMine    (cmA); break;
        case ACTION_ATTACK  : co_await onCMActionAttack  (cmA); break;
        case ACTION_SPELL   : co_await onCMActionSpell   (cmA); break;
        case ACTION_PICKUP  : co_await onCMActionPickUp  (cmA); break;
        case ACTION_SPINKICK: co_await onCMActionSpinKick(cmA); break;
        default             :                                   break;
    }
}

std::optional<uint64_t> Player::lastHopReachTime(int x, int y) const
{
    // (x, y) is the grid nearest to where the client draws the hero, it rounds x and y one by one
    // so it's a grid of the hop's path, or a corner touching two neighbor grids of a diagonal path

    if(!m_lastHop.has_value()){
        return std::nullopt;
    }

    const auto &hop = m_lastHop.value();
    if(hop.mapUID != mapUID() || hop.endX != X() || hop.endY != Y()){
        return std::nullopt;
    }

    const auto dx = (hop.endX > hop.x) - (hop.endX < hop.x);
    const auto dy = (hop.endY > hop.y) - (hop.endY < hop.y);
    const auto hopSize = mathf::CDistance<int>(hop.x, hop.y, hop.endX, hop.endY);

    for(int i = 0; i < hopSize; ++i){
        const auto stepX = hop.x + dx * i;
        const auto stepY = hop.y + dy * i;

        if(x == stepX && y == stepY){
            return hop.startTime + hop.time * i / hopSize;
        }

        if(dx && dy && ((x == stepX + dx && y == stepY) || (x == stepX && y == stepY + dy))){
            return hop.startTime + hop.time * (i + 1) / hopSize;
        }
    }
    return std::nullopt;
}

corof::awaitable<> Player::onCMActionStand(CMAction stCMA)
{
    int nX = stCMA.action.x;
    int nY = stCMA.action.y;
    int nDirection = stCMA.action.direction;

    if(mapBin()->validC(nX, nY)){
        // client reports a stand: it turned, or it tries to re-sync
        // try client's current location, answer only if the server has the player elsewhere
        // no answer when in sync: one arriving after the client moved on drops its queued actions and pulls it back

        switch(estimateHop(nX, nY)){
            case 0:
                {
                    if(pathf::dirValid(nDirection)){
                        m_direction = nDirection;
                    }

                    // others see the turn, the client already shows it
                    // interrupt: stopped its last hop here, onCMAction() took this grid already
                    dispatchAction(makeActionStand(), stCMA.flags & ACTF_INTERRUPT);
                    break;
                }
            case 1:
                {
                    // the client is one hop off, the server takes its grid without broadcasting, then the stand is handled from there
                    if(hopPathFree(nX, nY) && co_await forceFixGridMismatch(nX, nY, MOVEALLOW_GRACE)){
                        co_await onCMActionStand(stCMA);
                    }
                    else{
                        reportStand();
                    }
                    break;
                }
            default:
                {
                    if(pathf::dirValid(nDirection)){
                        m_direction = nDirection;
                    }

                    reportStand();
                    break;
                }
        }
    }
}

corof::awaitable<> Player::onCMActionMove(CMAction stCMA)
{
    cancelDirectTrade();

    // server won't do any path finding
    // client should sent action with only one-hop movement

    int nX0 = stCMA.action.x;
    int nY0 = stCMA.action.y;
    int nX1 = stCMA.action.aimX;
    int nY1 = stCMA.action.aimY;

    // the hop starts on the hop clock, when the last one ends at the latest, not when the move arrived
    const auto fnSetLastHop = [nX0, nY0, nX1, nY1, this]()
    {
        const auto hopTime = SYS_MOTIONTIME(SYS_HOPFRAMES, moveSpeed());
        const auto hopStartTime = std::max<uint64_t>(hres_tstamp().to_msec(), m_nextMoveTime);

        m_nextMoveTime = hopStartTime + hopTime;
        m_lastHop = LastHop
        {
            .mapUID = mapUID(),

            .x = nX0,
            .y = nY0,

            .endX = nX1,
            .endY = nY1,

            .startTime = hopStartTime,
            .time = hopTime,
        };
    };

    // interrupted its last hop at (nX0, nY0), a walk turning from where the client draws the hero, see onCMAction()
    // the server is still at the hop end, moves from there straight to the walk's end
    // refused, onCMAction() charges the whole hop again

    if(stCMA.flags & ACTF_INTERRUPT){
        if(!m_lastHop.has_value() || m_lastHop.value().mapUID != mapUID() || m_lastHop.value().endX != X() || m_lastHop.value().endY != Y()){
            reportStand();
        }
        else if(std::make_tuple(nX1, nY1) == std::make_tuple(X(), Y())){
            // e.g. a diagonal hop interrupted at a corner, the walk ends at the hop end, others see the hop end there
            m_direction = pathf::getOffDir(nX0, nY0, nX1, nY1);
            fnSetLastHop();
        }
        else if(co_await requestMove(nX1, nY1, moveSpeed(), false, false, std::make_tuple(nX0, nY0))){
            fnSetLastHop();
            dbUpdateMapGLoc();
        }
        else{
            reportStand();
        }
        co_return;
    }

    switch(estimateHop(nX0, nY0)){
        case 0:
            {
                if(co_await requestMove(nX1, nY1, moveSpeed(), false, false)){
                    fnSetLastHop();
                    dbUpdateMapGLoc();
                }
                else{
                    reportStand();
                }
                break;
            }
        case 1:
            {
                // the client is one hop off, the server takes its grid without broadcasting, then the move is handled from there
                if(hopPathFree(nX0, nY0) && co_await forceFixGridMismatch(nX0, nY0, MOVEALLOW_GRACE)){
                    co_await onCMActionMove(stCMA);
                }
                else{
                    reportStand();
                }
                break;
            }
        default:
            {
                reportStand();
                break;
            }
    }
}

corof::awaitable<> Player::onCMActionMine(CMAction stCMA)
{
    // server won't do any path finding
    // client should sent action with only one-hop movement

    const ActionMine mine = stCMA.action;
    switch(mathf::LDistance2(mine.x, mine.y, X(), Y())){
        case 0:
            {
                break;
            }
        case 1:
        case 2:
            {
                if(DBCOM_ITEMRECORD(m_sdItemStorage.wear.getWLItem(WLG_WEAPON)).equip.weapon.mine){
                    dispatchAction(mine);
                    // Original mining odds are not supplied by the source data.
                    const std::array oreNames{u8"铁矿", u8"铜矿", u8"银矿", u8"金矿", u8"黑铁矿"};
                    const auto oreID = DBCOM_ITEMID(oreNames.at(mathf::rand<size_t>(0, oreNames.size())));
                    addInventoryItem(SDItem::buildItemList(oreID, 1).front(), false);
                }
                break;
            }
        default:
            {
                break;
            }
    }

    return {};
}

corof::awaitable<> Player::onCMActionAttack(CMAction stCMA)
{
    const auto coLocOpt = co_await getCOLocation(stCMA.action.aimUID);
    if(!coLocOpt.has_value()){
        co_return;
    }

    const auto &coLoc = coLocOpt.value();

    int nX0 = stCMA.action.x;
    int nY0 = stCMA.action.y;

    int nDCType = stCMA.action.extParam.attack.magicID;
    uint64_t nAimUID = stCMA.action.aimUID;

    if(coLoc.mapUID != mapUID()){
        co_return;
    }

    switch(nDCType){
        case DBCOM_MAGICID(u8"烈火剑法"):
        case DBCOM_MAGICID(u8"翔空剑法"):
        case DBCOM_MAGICID(u8"莲月剑法"):
        case DBCOM_MAGICID(u8"半月弯刀"):
        case DBCOM_MAGICID(u8"十方斩"  ):
        case DBCOM_MAGICID(u8"攻杀剑术"):
        case DBCOM_MAGICID(u8"刺杀剑术"):
        case DBCOM_MAGICID(u8"物理攻击"):
            {
                switch(estimateHop(nX0, nY0)){
                    case 0:
                        {
                            if(const auto aimDir = pathf::getOffDir(X(), Y(), coLoc.x, coLoc.y); pathf::dirValid(aimDir)){
                                m_direction = aimDir;
                                dispatchAction(makeActionStand());

                                // don't need to send direction change back to client
                                // it has already turned
                            }

                            switch(mathf::LDistance2(nX0, nY0, coLoc.x, coLoc.y)){
                                case 1:
                                case 2:
                                    {
                                        const auto [buffID, modifierID] = m_buffList.rollAttackModifier();

                                        // client reports 攻杀技术 but server need to validate if it's scheduled
                                        // if not scheduled then dispatch 物理攻击 instead, this is for client anti-cheat
                                        dispatchAction(ActionAttack
                                        {
                                            .speed = stCMA.action.speed,
                                            .x = stCMA.action.x,
                                            .y = stCMA.action.y,
                                            .aimUID = stCMA.action.aimUID,
                                            .extParam
                                            {
                                                .magicID = [nDCType, this]() -> uint32_t
                                                {
                                                    if(to_u32(nDCType) == DBCOM_MAGICID(u8"攻杀剑术") && !m_nextStrike){
                                                        return DBCOM_MAGICID(u8"物理攻击");
                                                    }
                                                    else{
                                                        return nDCType;
                                                    }
                                                }(),
                                                .modifierID = to_u32(modifierID),
                                            },
                                        });

                                        std::vector<uint64_t> aimUIDList;
                                        switch(nDCType){
                                            case DBCOM_MAGICID(u8"莲月剑法"):
                                                {
                                                    aimUIDList.push_back(nAimUID);
                                                    aimUIDList.push_back(nAimUID); // attack twice
                                                    break;
                                                }
                                            case DBCOM_MAGICID(u8"半月弯刀"):
                                                {
                                                    stdf::inplace_vector<std::tuple<int, int>, 3> aimGridList;
                                                    for(int d: {-1, 0, 1}){
                                                        aimGridList.push_back(pathf::getFrontGLoc(X(), Y(), pathf::getNextDir(Direction(), d)));
                                                    }

                                                    for(const auto &[uid, coLoc]: m_inViewCOList){
                                                        if(std::find(aimGridList.begin(), aimGridList.end(), std::make_tuple(coLoc.x, coLoc.y)) != aimGridList.end()){
                                                            aimUIDList.push_back(uid);
                                                        }
                                                    }
                                                    break;
                                                }
                                            case DBCOM_MAGICID(u8"十方斩"):
                                                {
                                                    for(const auto &[uid, coLoc]: m_inViewCOList){
                                                        if(mathf::CDistance<int>(X(), Y(), coLoc.x, coLoc.y) <= 1){
                                                            aimUIDList.push_back(uid);
                                                        }
                                                    }
                                                    break;
                                                }
                                            case DBCOM_MAGICID(u8"刺杀剑术"):
                                                {
                                                    std::array<std::tuple<int, int>, 2> aimGridList
                                                    {
                                                        pathf::getFrontGLoc(X(), Y(), Direction(), 1),
                                                        pathf::getFrontGLoc(X(), Y(), Direction(), 2),
                                                    };

                                                    for(const auto &[uid, coLoc]: m_inViewCOList){
                                                        if(std::find(aimGridList.begin(), aimGridList.end(), std::make_tuple(coLoc.x, coLoc.y)) != aimGridList.end()){
                                                            aimUIDList.push_back(uid);
                                                        }
                                                    }
                                                    break;
                                                }
                                            case DBCOM_MAGICID(u8"翔空剑法"):
                                            case DBCOM_MAGICID(u8"攻杀剑术"):
                                            case DBCOM_MAGICID(u8"烈火剑法"):
                                            case DBCOM_MAGICID(u8"物理攻击"):
                                            default:
                                                {
                                                    aimUIDList.push_back(nAimUID);
                                                    break;
                                                }
                                        }

                                        for(const auto uid: aimUIDList){
                                            if(!co_await canDamageTarget(uid)){
                                                continue;
                                            }

                                            if(buffID){
                                                sendBuff(uid, 0, buffID);
                                            }
                                            markAggression(co_await queryPlayerController(uid));
                                            dispatchAttackDamage(uid, nDCType, 0);
                                        }

                                        damageWearItem(WLG_WEAPON, SYS_WEAPONDURALOSSODDS);

                                        if(m_nextStrike){
                                            m_nextStrike = false;
                                        }
                                        else{
                                            m_nextStrike = mathf::randbool();
                                        }

                                        if(m_nextStrike){
                                            reportNextStrike();
                                        }
                                        co_return;
                                    }
                                default:
                                    {
                                        co_return;
                                    }
                            }
                            co_return;
                        }
                    case 1:
                        {
                            // the client is one hop off, the server takes its grid without broadcasting, then the attack is handled from there
                            if(hopPathFree(nX0, nY0) && co_await forceFixGridMismatch(nX0, nY0, MOVEALLOW_GRACE)){
                                co_await onCMActionAttack(stCMA);
                            }
                            else{
                                reportStand();
                            }
                            co_return;
                        }
                    default:
                        {
                            co_return;
                        }
                }
                co_return;
            }
        default:
            {
                co_return;
            }
    }
}

corof::awaitable<> Player::onCMActionSpinKick(CMAction cmA)
{
    fflassert(cmA.action.type == ACTION_SPINKICK);
    dispatchAction(cmA.action, cmA.flags & ACTF_INTERRUPT);
    return {};
}

corof::awaitable<> Player::onCMActionPickUp(CMAction cmA)
{
    fflassert(cmA.action.type == ACTION_PICKUP);
    dispatchAction(cmA.action);
    return {};
}

corof::awaitable<> Player::onCMActionSpell(CMAction cmA)
{
    fflassert(cmA.action.type == ACTION_SPELL);
    const auto magicID = cmA.action.extParam.spell.magicID;

    // the client turned to cast, the turn comes with the spell, so summons and front grids go by the new direction
    if(pathf::dirValid(cmA.action.direction)){
        m_direction = cmA.action.direction;
    }

    dispatchAction(cmA.action, cmA.flags & ACTF_INTERRUPT);
    const auto node = getCombatNode(m_sdItemStorage.wear, m_sdLearnedMagicList, job(), level());

    switch(magicID){
        case DBCOM_MAGICID(u8"治愈术"):
        case DBCOM_MAGICID(u8"施毒术"):
        case DBCOM_MAGICID(u8"幽灵盾"):
        case DBCOM_MAGICID(u8"神圣战甲术"):
            {
                const auto buffID = DBCOM_BUFFID(DBCOM_MAGICRECORD(magicID).name);
                const auto &br = DBCOM_BUFFRECORD(buffID);

                fflassert(buffID);
                fflassert(br);

                if(cmA.action.aimUID && cmA.action.aimUID != UID()){
                    switch(uidf::getUIDType(cmA.action.aimUID)){
                        case UID_MON:
                        case UID_PLY:
                            {
                                if((br.favor & FAVOR_FRIEND) && (br.favor & FAVOR_ENEMY)){
                                    sendBuff(cmA.action.aimUID, 0, buffID);
                                }
                                else{
                                    switch(const auto friendType = co_await checkFriend(cmA.action.aimUID); friendType){
                                        case FT_FRIEND:
                                            {
                                                if(br.favor & FAVOR_FRIEND){
                                                    sendBuff(cmA.action.aimUID, 0, buffID);
                                                }
                                                co_return;
                                            }
                                        case FT_ENEMY:
                                            {
                                                if((br.favor & FAVOR_ENEMY) && co_await canDamageTarget(cmA.action.aimUID)){
                                                    sendBuff(cmA.action.aimUID, 0, buffID);
                                                }
                                                co_return;
                                            }
                                        case FT_NEUTRAL:
                                            {
                                                sendBuff(cmA.action.aimUID, 0, buffID);
                                                co_return;
                                            }
                                        default:
                                            {
                                                co_return;
                                            }
                                    }
                                }
                                break;
                            }
                        default:
                            {
                                break;
                            }
                    }
                }
                else if(br.favor & FAVOR_SELF){
                    addBuff(UID(), 0, buffID);
                }
                break;
            }
        case DBCOM_MAGICID(u8"火球术"):
        case DBCOM_MAGICID(u8"大火球"):
        case DBCOM_MAGICID(u8"灵魂火符"):
        case DBCOM_MAGICID(u8"冰月神掌"):
        case DBCOM_MAGICID(u8"冰月震天"):
            {
                // 灵魂火符 doesn't need to send back the CASTMAGIC message
                // the ACTION_SPELL creates the magic

                if(cmA.action.aimUID){
                    const auto coLocOpt = co_await getCOLocation(cmA.action.aimUID);

                    if(!coLocOpt.has_value()){
                        co_return;
                    }

                    // damage when the magic hits the target on client, the client doesn't report the hit
                    // estimate the time that client launches the magic as when its 启动 effect has 2 frames left

                    const auto castTime = [magicID]() -> uint64_t
                    {
                        if(const auto gfxEntry = DBCOM_MAGICGFXENTRY(magicID, u8"启动").first){
                            const auto motionFrames = (gfxEntry->motion == MOTION_SPELL0) ? 8 : 10;
                            const auto effectFrames = std::max<int>(gfxEntry->frameCount, motionFrames); // HeroSpellMagicEffect::frameCount()
                            return SYS_MOTIONTIME(effectFrames - 2, gfxEntry->speed);
                        }
                        return 0;
                    }();

                    const auto &coLoc = coLocOpt.value();
                    const auto flyDistance = mathf::LDistance<double>(cmA.action.x * SYS_MAPGRIDXP, cmA.action.y * SYS_MAPGRIDYP, coLoc.x * SYS_MAPGRIDXP, coLoc.y * SYS_MAPGRIDYP);
                    const auto flyTime     = to_ldround(flyDistance * 1000.0 / DBCOM_MAGICRECORD(magicID).flySpeed);

                    addDelay(castTime + flyTime, [cmA, thisptr = this](this auto, bool) -> corof::awaitable<>
                    {
                        if(!co_await thisptr->canDamageTarget(cmA.action.aimUID)){
                            co_return;
                        }

                        thisptr->markAggression(co_await thisptr->queryPlayerController(cmA.action.aimUID));
                        thisptr->dispatchAttackDamage(cmA.action.aimUID, cmA.action.extParam.spell.magicID, 0);
                        co_return;
                    });
                }
                break;
            }
        case DBCOM_MAGICID(u8"雷电术"):
            {
                SMCastMagic smFM;
                std::memset(&smFM, 0, sizeof(smFM));

                smFM.UID     = UID();
                smFM.mapUID  = mapUID();
                smFM.Magic   = magicID;
                smFM.Speed   = MagicSpeed();
                smFM.X       = cmA.action.x;
                smFM.Y       = cmA.action.y;
                smFM.AimUID  = cmA.action.aimUID;

                addDelay(1400, [smFM, this](bool)
                {
                    dispatchNetPackage(true, SM_CASTMAGIC, smFM);
                    addDelay(300, [smFM, thisptr = this](this auto, bool) -> corof::awaitable<>
                    {
                        if(!co_await thisptr->canDamageTarget(smFM.AimUID)){
                            co_return;
                        }
                        thisptr->markAggression(co_await thisptr->queryPlayerController(smFM.AimUID));
                        thisptr->dispatchAttackDamage(smFM.AimUID, DBCOM_MAGICID(u8"雷电术"), 0);
                        co_return;
                    });
                });
                break;
            }
        case DBCOM_MAGICID(u8"魔法盾"):
        case DBCOM_MAGICID(u8"阴阳法环"):
            {
                SMCastMagic smFM;
                std::memset(&smFM, 0, sizeof(smFM));

                smFM.UID   = UID();
                smFM.Magic = magicID;
                smFM.Speed = MagicSpeed();

                addDelay(800, [smFM, this](bool)
                {
                    dispatchNetPackage(true, SM_CASTMAGIC, smFM);
                    addDelay(10000, [this](bool)
                    {
                        SMBuff smB;
                        std::memset(&smB, 0, sizeof(smB));

                        smB.uid   = UID();
                        smB.type  = BFT_SHIELD;
                        smB.state = BFS_OFF;
                        dispatchNetPackage(true, SM_BUFF, smB);
                    });
                });
                break;
            }
        case DBCOM_MAGICID(u8"召唤骷髅"):
        case DBCOM_MAGICID(u8"超强召唤骷髅"):
            {
                const auto [nFrontX, nFrontY] = pathf::getFrontGLoc(X(), Y(), Direction(), 1);

                SMCastMagic smFM;
                std::memset(&smFM, 0, sizeof(smFM));

                smFM.UID    = UID();
                smFM.mapUID = mapUID();
                smFM.Magic  = magicID;
                smFM.Speed  = MagicSpeed();
                smFM.AimX   = nFrontX;
                smFM.AimY   = nFrontY;

                addDelay(600, [magicID, smFM, thisptr = this](this auto, bool) -> corof::awaitable<>
                {
                    if(to_u32(magicID) == DBCOM_MAGICID(u8"召唤骷髅")){
                        co_await thisptr->summonSlave(DBCOM_MONSTERID(u8"变异骷髅"), smFM.AimX, smFM.AimY);
                    }
                    else{
                        co_await thisptr->summonSlave(DBCOM_MONSTERID(u8"超强骷髅"), smFM.AimX, smFM.AimY);
                    }

                    // addMonster will send ACTION_SPAWN to client
                    // client then use it to play the magic for 召唤骷髅, we don't send magic message here
                });
                break;
            }
        case DBCOM_MAGICID(u8"召唤神兽"):
            {
                const auto [nFrontX, nFrontY] = pathf::getFrontGLoc(X(), Y(), Direction(), 2);

                SMCastMagic smFM;
                std::memset(&smFM, 0, sizeof(smFM));

                smFM.UID   = UID();
                smFM.mapUID = mapUID();
                smFM.Magic = magicID;
                smFM.Speed = MagicSpeed();
                smFM.AimX  = nFrontX;
                smFM.AimY  = nFrontY;

                addDelay(1000, [smFM, thisptr = this](this auto, bool) -> corof::awaitable<>
                {
                    co_await thisptr->summonSlave(DBCOM_MONSTERID(u8"神兽"), smFM.AimX, smFM.AimY);
                });
                break;
            }
        case DBCOM_MAGICID(u8"火墙"):
            {
                addDelay(550, [this, cmA, node](bool)
                {
                    // the map delivers fire wall damage
                    // only the caster knows it casts out of a safe zone

                    if(inSafeZone()){
                        return;
                    }

                    AMCastFireWall amCFW;
                    std::memset(&amCFW, 0, sizeof(amCFW));

                    amCFW.minDC = node.mc[0];
                    amCFW.maxDC = node.mc[1];
                    amCFW.mcHit = node.mcHit;

                    amCFW.duration = 20 * 1000;
                    amCFW.dps      = 2;

                    // not 3x3
                    // fire wall takes grids as a cross
                    //
                    // +---+---+---+
                    // |   | v |   |
                    // +---+---+---+
                    // | v | v | v |
                    // +---+---+---+
                    // |   | v |   |
                    // +---+---+---+

                    for(const int dir: {DIR_NONE, DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT}){
                        if(dir == DIR_NONE){
                            amCFW.x = cmA.action.aimX;
                            amCFW.y = cmA.action.aimY;
                        }
                        else{
                            std::tie(amCFW.x, amCFW.y) = pathf::getFrontGLoc(cmA.action.aimX, cmA.action.aimY, dir, 1);
                        }

                        if(mapBin()->groundValid(amCFW.x, amCFW.y)){
                            m_actorPod->post(mapUID(), {AM_CASTFIREWALL, amCFW});
                        }
                    }
                });
                break;
            }
        case DBCOM_MAGICID(u8"地狱火"):
        case DBCOM_MAGICID(u8"冰沙掌"):
        case DBCOM_MAGICID(u8"疾光电影"):
            {
                if(const auto dirIndex = pathf::getDir8(cmA.action.aimX - cmA.action.x, cmA.action.aimY - cmA.action.y); (dirIndex >= 0) && pathf::dirValid(dirIndex + DIR_BEGIN)){
                    m_direction = dirIndex + DIR_BEGIN;
                }

                std::set<std::tuple<int, int>> pathGridList;
                switch(Direction()){
                    case DIR_UP:
                    case DIR_DOWN:
                    case DIR_LEFT:
                    case DIR_RIGHT:
                        {
                            for(const auto distance: {1, 2, 3, 4, 5, 6, 7, 8}){
                                const auto [pathGX, pathGY] = pathf::getFrontGLoc(X(), Y(), Direction(), distance);
                                pathGridList.insert({pathGX, pathGY});

                                if(distance > 3){
                                    const auto [sgnDX, sgnDY] = pathf::getFrontGLoc(0, 0, Direction(), 1);
                                    pathGridList.insert({pathGX + sgnDY, pathGY + sgnDX}); // switch sgnDX and sgnDY and plus/minus
                                    pathGridList.insert({pathGX - sgnDY, pathGY - sgnDX});
                                }
                            }
                            break;
                        }
                    case DIR_UPLEFT:
                    case DIR_UPRIGHT:
                    case DIR_DOWNLEFT:
                    case DIR_DOWNRIGHT:
                        {
                            for(const auto distance: {1, 2, 3, 4, 5, 6, 7, 8}){
                                const auto [pathGX, pathGY] = pathf::getFrontGLoc(X(), Y(), Direction(), distance);
                                pathGridList.insert({pathGX, pathGY});

                                const auto [sgnDX, sgnDY] = pathf::getFrontGLoc(0, 0, Direction(), 1);
                                pathGridList.insert({pathGX + sgnDX, pathGY        });
                                pathGridList.insert({pathGX        , pathGY + sgnDY});
                            }
                            break;
                        }
                    default:
                        {
                            throw fflreach();
                        }
                }

                AMStrikeFixedLocDamage amSFLD;
                std::memset(&amSFLD, 0, sizeof(amSFLD));

                for(const auto &[pathGX, pathGY]: pathGridList){
                    if(mapBin()->groundValid(pathGX, pathGY)){
                        amSFLD.x = pathGX;
                        amSFLD.y = pathGY;
                        amSFLD.damage = getAttackDamage(magicID, 0);
                        addDelay(550 + mathf::CDistance(X(), Y(), amSFLD.x, amSFLD.y) * 100, [amSFLD, castMapID = mapID(), this](bool)
                        {
                            if(castMapID == mapID() && !inSafeZone()){
                                m_actorPod->post(mapUID(), {AM_STRIKEFIXEDLOCDAMAGE, amSFLD});
                                if(g_server->argParser->sharedConfig().showStrikeGrid){
                                    SMStrikeGrid smSG;
                                    std::memset(&smSG, 0, sizeof(smSG));

                                    smSG.x = amSFLD.x;
                                    smSG.y = amSFLD.y;
                                    dispatchNetPackage(true, SM_STRIKEGRID, smSG);
                                }
                            }
                        });
                    }
                }
                break;
            }
        default:
            {
                break;
            }
    }
}

void Player::gainExp(size_t addedExp)
{
    const auto maxExp = SYS_SUMEXP(SYS_MAXLEVEL);
    if(addedExp == 0 || m_exp >= maxExp){
        return;
    }

    addedExp = std::min<size_t>(addedExp, maxExp - m_exp);

    const auto oldLevel = level();
    const auto oldMaxHP = maxHP();
    const auto oldMaxMP = maxMP();

    m_exp += addedExp;
    m_luaRunner->spawn(m_threadKey++, std::format("_RSVD_NAME_trigger(SYS_ON_GAINEXP, {})", addedExp));

    const auto addedMaxHP = std::max<int>(maxHP() - oldMaxHP, 0);
    const auto addedMaxMP = std::max<int>(maxMP() - oldMaxMP, 0);

    dbUpdateExp();
    postExp();

    if(level() > oldLevel){
        m_luaRunner->spawn(m_threadKey++, std::format("_RSVD_NAME_trigger(SYS_ON_LEVELUP, {}, {})", oldLevel, level()));
    }

    if(addedMaxHP > 0 || addedMaxMP > 0){
        updateHealth(0, 0, addedMaxHP, addedMaxMP);
    }
}

bool Player::CanPickUp(uint32_t, uint32_t)
{
    return true;
}

void Player::reportGold()
{
    SMGold smG;
    std::memset(&smG, 0, sizeof(smG));
    smG.gold = gold();
    postNetMessage(SM_GOLD, smG);
}

void Player::reportUpdateItem(const SDItem &item)
{
    postNetMessage(SM_UPDATEITEM, cerealf::serialize(SDUpdateItem
    {
        .item = item,
    }));
}

void Player::reportRemoveItem(uint32_t itemID, uint32_t seqID, size_t count)
{
    SMRemoveItem smRI;
    std::memset(&smRI, 0, sizeof(smRI));

    smRI.itemID = itemID;
    smRI. seqID =  seqID;
    smRI. count =  count;
    postNetMessage(SM_REMOVEITEM, smRI);
}

void Player::reportSecuredItemList()
{
    postNetMessage(SM_SHOWSECUREDITEMLIST, cerealf::serialize(SDShowSecuredItemList
    {
        .itemList = dbLoadSecuredItemList(),
    }));
}

corof::awaitable<> Player::reportTeamMemberList()
{
    const auto sdTMLOpt = co_await pullTeamMemberList();
    if(sdTMLOpt.has_value()){
        postNetMessage(SM_TEAMMEMBERLIST, cerealf::serialize(sdTMLOpt.value()));
    }
}

corof::awaitable<int> Player::checkFriend(uint64_t targetUID)
{
    // this function means:
    // this player says: how I fell about targetUID

    fflassert(targetUID);
    fflassert(targetUID != UID());

    switch(uidf::getUIDType(targetUID)){
        case UID_NPC:
            {
                co_return FT_NEUTRAL;
            }
        case UID_PLY:
            {
                co_return isOffender(targetUID) ? FT_ENEMY : FT_NEUTRAL;
            }
        case UID_MON:
            {
                if(const auto finalMasterUID = co_await queryFinalMaster(targetUID)){
                    switch(uidf::getUIDType(finalMasterUID)){
                        case UID_PLY:
                            {
                                co_return isOffender(finalMasterUID) ? FT_ENEMY : FT_NEUTRAL;
                            }
                        case UID_MON:
                            {
                                co_return FT_ENEMY;
                            }
                        default:
                            {
                                throw fflvalue(uidf::getUIDString(finalMasterUID));
                            }
                    }
                }
                else{
                    co_return FT_ERROR;
                }
            }
        default:
            {
                throw fflvalue(uidf::getUIDString(targetUID));
            }
    }
}

void Player::requestDie()
{
    goDie();
}

void Player::requestKillPets()
{
    for(auto uid: m_slaveList){
        m_actorPod->post(uid, {AM_MASTERKILL});
    }
    m_slaveList.clear();
}

corof::awaitable<> Player::summonSlave(uint32_t monsterID, int x, int y)
{
    // a pet doesn't tell its master when it dies
    // check before counting

    for(const auto uid: std::vector<uint64_t>(m_slaveList.begin(), m_slaveList.end())){
        if(co_await queryDead(uid)){
            m_slaveList.erase(uid);
        }
    }

    // no co_await between the check and m_summonPending++
    // other casts see the pending ones

    if((g_server->argParser->sharedConfig().summonCount > 0) && (m_slaveList.size() + m_summonPending >= to_uz(g_server->argParser->sharedConfig().summonCount))){
        postNetMessage(SM_TEXT, u8"召唤数量已达上限");
        co_return;
    }

    uint64_t slaveUID = 0;
    {
        const stdf::CountKeeper keep(m_summonPending);
        slaveUID = co_await addMonster(monsterID, x, y, false);
    }

    if(slaveUID){
        m_slaveList.insert(slaveUID);
    }
}

void Player::postOnlineOK()
{
    SMOnlineOK smOOK;
    std::memset(&smOOK, 0, sizeof(smOOK));

    smOOK.uid = UID();
    smOOK.name.assign(m_name);
    smOOK.gender = gender();
    smOOK.job = job();
    smOOK.mapUID = mapUID();
    smOOK.action = makeActionStand();

    postNetMessage(SM_ONLINEOK, smOOK);
    postNetMessage(SM_STARTGAMESCENE, cerealf::serialize(SDStartGameScene
    {
        .uid = UID(),
        .mapUID = mapUID(),

        .x = X(),
        .y = Y(),
        .direction = Direction(),

        .desp
        {
            .wear = m_sdItemStorage.wear,
            .hair = m_hair,
            .hairColor = m_hairColor,
        },

        .name = m_name,
        .nameColor = nameColor(),
        .viewRange = viewRange(),
    }));

    postExp();
    postNetMessage(SM_HEALTH,           cerealf::serialize(m_sdHealth));
    postNetMessage(SM_INVENTORY,        cerealf::serialize(m_sdItemStorage.inventory));
    postNetMessage(SM_STALL,            cerealf::serialize(m_sdStall));
    postNetMessage(SM_BELT,             cerealf::serialize(m_sdItemStorage.belt));
    postNetMessage(SM_LEARNEDMAGICLIST, cerealf::serialize(m_sdLearnedMagicList));
    postNetMessage(SM_PLAYERCONFIG,     cerealf::serialize(m_sdPlayerConfig));
    postNetMessage(SM_FRIENDLIST,       cerealf::serialize(m_sdFriendList));

    std::vector<uint64_t> friendIDList
    {
        SDChatPeerID(CPR_SPECIAL, SYS_CHATDBID_SYSTEM).asU64(),
        SDChatPeerID(CPR_PLAYER , dbid()             ).asU64(),
    };

    std::for_each(m_sdFriendList.begin(), m_sdFriendList.end(), [&friendIDList](const auto &peer)
    {
        friendIDList.push_back(peer.cpid().asU64());
    });

    if(!friendIDList.empty()){
        postNetMessage(SM_CHATMESSAGELIST, cerealf::serialize(dbRetrieveLatestChatMessage(dbid(), friendIDList, 1, true, true)));
    }

    refreshGuildWarList(true);
}

void Player::postRebindOK()
{
    // new client starts from an empty scene
    // need to send states which are posted only when they get changed

    postNetMessage(SM_BUFFIDLIST, cerealf::serialize(SDBuffIDList
    {
        .uid = UID(),
        .idList = m_buffList.getIDList(),
    }));

    m_luaRunner->spawn(m_threadKey++, "_RSVD_NAME_postQuestDespList()");

    if(m_sdHealth.dead()){
        reportAction(UID(), mapUID(), ActionDie
        {
            .x = X(),
            .y = Y(),
        });
    }

    // in-view COs don't report again since they already have this player in view
    foreachInViewCO([this](const COLocation &coLoc)
    {
        AMQueryCORecord amQCOR;
        std::memset(&amQCOR, 0, sizeof(amQCOR));

        amQCOR.UID = UID();
        m_actorPod->post(coLoc.uid, {AM_QUERYCORECORD, amQCOR});
    });

    AMQueryGroundList amQGL;
    std::memset(&amQGL, 0, sizeof(amQGL));

    amQGL.X = X();
    amQGL.Y = Y();
    amQGL.viewRange = viewRange();
    m_actorPod->post(mapUID(), {AM_QUERYGROUNDLIST, amQGL});
}

void Player::setupWearBuff()
{
    for(int wltype = WLG_BEGIN; wltype < WLG_END; ++wltype){
        if(const auto &item = m_sdItemStorage.wear.getWLItem(wltype)){
            if(const auto buffIDOpt = item.getExtAttr<SDItem::EA_BUFFID_t>(); buffIDOpt.has_value() && buffIDOpt.value()){
                if(const auto pbuff = addBuff(UID(), 0, buffIDOpt.value())){
                    addWLOffTrigger(wltype, [buffSeq = pbuff->buffSeq(), this]()
                    {
                        removeBuff(buffSeq, true);
                    });
                }
            }
        }
    }
}

bool Player::hasInventoryItem(uint32_t itemID, uint32_t seqID, size_t count) const
{
    return m_sdItemStorage.inventory.has(itemID, seqID) >= count;
}

const SDItem &Player::addInventoryItem(SDItem item, bool keepSeqID)
{
    // gold goes to m_sdItemStorage.gold
    // never takes an inventory grid
    fflassert(!item.isGold(), item.itemID);

    const auto itemID = item.itemID;
    const auto &addedItem = m_sdItemStorage.inventory.add(std::move(item), keepSeqID);
    dbUpdateInventoryItem(dbid(), addedItem);

    m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_GAINITEM, %llu)", to_llu(itemID)));
    reportUpdateItem(addedItem);
    return addedItem;
}

size_t Player::removeInventoryItem(const SDItem &item)
{
    return removeInventoryItem(item.itemID, item.seqID);
}

size_t Player::removeInventoryItem(uint32_t itemID, uint32_t seqID)
{
    fflassert(DBCOM_ITEMRECORD(itemID));
    fflassert(seqID > 0);
    return removeInventoryItem(itemID, seqID, SIZE_MAX);
}

size_t Player::removeInventoryItem(uint32_t itemID, uint32_t seqID, size_t count)
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);

    fflassert(ir);
    fflassert(count > 0);
    fflassert(!ir.isGold());

    size_t doneCount = 0;
    while(doneCount < count){
        const auto [removedCount, removedSeqID, itemPtr] = m_sdItemStorage.inventory.remove(itemID, seqID, count - doneCount, false);
        if(!removedCount){
            break;
        }

        if(itemPtr){
            dbUpdateInventoryItem(dbid(), *itemPtr);
        }
        else{
            dbRemoveInventoryItem(dbid(), itemID, removedSeqID);
        }

        doneCount += removedCount;
        reportRemoveItem(itemID, removedSeqID, removedCount);
    }
    return doneCount;
}

const SDItem *Player::findInventoryItem(uint32_t itemID, uint32_t seqID) const
{
    fflassert(DBCOM_ITEMRECORD(itemID));
    return m_sdItemStorage.inventory.find(itemID, seqID);
}

SDItem *Player::findInventoryItem(uint32_t itemID, uint32_t seqID)
{
    fflassert(DBCOM_ITEMRECORD(itemID));
    return m_sdItemStorage.inventory.find(itemID, seqID);
}

void Player::secureItem(uint32_t itemID, uint32_t seqID)
{
    fflassert(findInventoryItem(itemID, seqID));
    dbSecureItem(itemID, seqID);
    removeInventoryItem(itemID, seqID);
}

void Player::removeSecuredItem(uint32_t itemID, uint32_t seqID)
{
    addInventoryItem(dbRetrieveSecuredItem(itemID, seqID), false);

    SMRemoveSecuredItem smRSI;
    std::memset(&smRSI, 0, sizeof(smRSI));

    smRSI.itemID = itemID;
    smRSI. seqID =  seqID;
    postNetMessage(SM_REMOVESECUREDITEM, smRSI);
}

void Player::setGold(size_t gold)
{
    m_sdItemStorage.gold = gold;
    dbUpdateGold(dbid(), m_sdItemStorage.gold);
    reportGold();
}

bool Player::addGold(size_t extraGold)
{
    if(to_u64(extraGold) > SYS_MAXGOLD - to_u64(gold())){
        return false;
    }

    setGold(gold() + extraGold);
    return true;
}

bool Player::updateHealth(int addHP, int addMP, int addMaxHP, int addMaxMP)
{
    if(BattleObject::updateHealth(addHP, addMP, addMaxHP, addMaxMP)){
        dbUpdateHealth();
        postNetMessage(SM_HEALTH, cerealf::serialize(m_sdHealth));
        return true;
    }
    return false;
}

bool Player::setHealth(std::optional<int> hp, std::optional<int> mp, std::optional<int> maxHP, std::optional<int> maxMP)
{
    if(BattleObject::setHealth(hp, mp, maxHP, maxMP)){
        dbUpdateHealth();
        postNetMessage(SM_HEALTH, cerealf::serialize(m_sdHealth));
        return true;
    }
    return false;
}

void Player::setWLItem(int wltype, SDItem item)
{
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        throw fflpanic("bad wltype: {}", wltype);
    }

    m_sdItemStorage.wear.setWLItem(wltype, item);
    const auto sdEquipWearBuf = cerealf::serialize(SDEquipWear
    {
        .uid = UID(),
        .wltype = wltype,
        .item = item,
    });

    foreachInViewCO([sdEquipWearBuf, this](const COLocation &coLoc)
    {
        if(uidf::getUIDType(coLoc.uid) == UID_PLY){
            forwardNetPackage(coLoc.uid, SM_EQUIPWEAR, sdEquipWearBuf);
        }
    });
}

bool Player::damageWearItem(int wltype, int odds)
{
    fflassert(wltype >= WLG_BEGIN, wltype);
    fflassert(wltype <  WLG_END  , wltype);
    fflassert(odds > 0, odds);

    const auto item = m_sdItemStorage.wear.getWLItem(wltype);
    if(item.duration[1] == 0){
        return false;
    }

    if(mathf::rand<int>(0, odds) != 0){
        return false;
    }

    if(item.duration[0] > 0){
        auto damagedItem = item;
        damagedItem.duration[0]--;

        m_sdItemStorage.wear.setWLItem(wltype, damagedItem);
        dbUpdateWearItem(wltype, damagedItem);

        SMWearItemDuration smWID;
        std::memset(&smWID, 0, sizeof(smWID));

        smWID.wltype = to_u32(wltype);
        smWID.duration[0] = to_u32(damagedItem.duration[0]);
        smWID.duration[1] = to_u32(damagedItem.duration[1]);

        postNetMessage(SM_WEARITEMDURATION, smWID);
        return false;
    }

    // durability has been exhausted, this loss destroys the item permanently
    // don't put it back into the inventory, it's gone

    setWLItem(wltype, {});
    dbRemoveWearItem(wltype);

    postNetMessage(SM_EQUIPWEAR, cerealf::serialize(SDEquipWear
    {
        .uid = UID(),
        .wltype = wltype,
    }));

    postNetMessage(SM_TEXT, str_printf(u8"%s因持久耗尽而彻底损坏", to_cstr(DBCOM_ITEMRECORD(item.itemID).name)));

    triggerWLOff(wltype);
    return true;
}

void Player::damageDefendWearItem()
{
    std::vector<int> wltypeList;
    for(int wltype = WLG_BEGIN; wltype < WLG_END; ++wltype){
        if(wltype != WLG_WEAPON && m_sdItemStorage.wear.getWLItem(wltype).duration[1] > 0){
            wltypeList.push_back(wltype);
        }
    }

    if(!wltypeList.empty()){
        damageWearItem(wltypeList.at(mathf::rand<size_t>(0, wltypeList.size())), SYS_ARMORDURALOSSODDS);
    }
}

// may this attack be carried into damage calculation against targetUID
//
// player can always swing at anyone and the attack gfx always plays, this only decides
// whether the swing resolves into damage at all
//
// true does not promise damage > 0, the target may still soak all of it with armor
corof::awaitable<bool> Player::canDamageTarget(uint64_t targetUID)
{
    if(!targetUID){
        co_return false;
    }

    if(targetUID == UID()){
        co_return false;
    }

    // a monster answers to the player controlling it, so a pet inherits its master's
    // protection, while anything with no player behind it is always free to hit, even in a safe zone

    const auto playerUID = co_await queryPlayerController(targetUID);
    if(!playerUID){
        co_return true;
    }

    if(playerUID == UID()){
        co_return false; // my own pet
    }

    // a safe zone only stops PK, but it is absolute: it outranks retaliation and every attack mode
    //
    // no player or pet standing on a safe grid can be damaged, and nobody can deal such damage out of one,
    // otherwise a town would only be safe against players who never got provoked

    if(inSafeZone()){
        co_return false;
    }

    if(const auto coLocPtr = getInViewCOPtr(targetUID); coLocPtr && isSafeGrid(coLocPtr->x, coLocPtr->y)){
        co_return false;
    }

    // whoever hit me first can always be hit back, no matter the attack mode

    if(isOffender(playerUID)){
        co_return true;
    }

    switch(attackMode()){
        case ATKMODE_ALL:
            {
                co_return true;
            }
        case ATKMODE_GROUP:
            {
                co_return std::find(m_teamMemberList.begin(), m_teamMemberList.end(), playerUID) == m_teamMemberList.end();
            }
        case ATKMODE_GUILD:
            {
                // spares the team as 编队 does, and guild members on top of it
                // the target's guild is read from database, asking its actor costs a round trip per hit
                if(std::find(m_teamMemberList.begin(), m_teamMemberList.end(), playerUID) != m_teamMemberList.end()){
                    co_return false;
                }
                co_return !(m_guild && dbLoadGuildID(uidf::getPlayerDBID(playerUID)) == m_guild->guildID);
            }
        default:
            {
                co_return false;
            }
    }
}

void Player::markAggression(uint64_t targetUID)
{
    // takes the result of queryPlayerController() as is, zero means nothing player controlled
    // got hit and there is nobody to answer for, hitting my own pet is nobody's fault either

    if(!targetUID || targetUID == UID()){
        return;
    }

    fflassert(uidf::isPlayer(targetUID), uidf::getUIDString(targetUID));

    // keep refreshing while I keep swinging, a long fight must not let the mark expire
    // and turn my own murder into self defense

    if(auto p = m_aggressionList.find(targetUID); p != m_aggressionList.end()){
        p->second = hres_tstamp().to_sec();
    }
    else if(!isOffender(targetUID)){
        // it never hit me, so this strike is mine to answer for
        m_aggressionList[targetUID] = hres_tstamp().to_sec();
    }
}

bool Player::hasAggression(uint64_t targetUID) const
{
    if(const auto p = m_aggressionList.find(targetUID); p != m_aggressionList.end()){
        return hres_tstamp().to_sec() < p->second + SYS_PKAGGRESSIONTIME;
    }
    return false;
}

void Player::setViewRange(int newViewRange)
{
    const auto oldViewRange = std::exchange(m_viewRange, std::clamp<int>(newViewRange, 1, SYS_MAX_VIEWR));
    if(oldViewRange == m_viewRange){
        return;
    }

    dbUpdateViewRange();

    // send to client before trimInViewCO() and AM_VIEWRANGE
    // client checks every reported CO against this view range
    postNetMessage(SM_VIEWRANGE, SMViewRange
    {
        .viewRange = static_cast<uint8_t>(m_viewRange),
    });

    if(m_viewRange < oldViewRange){
        trimInViewCO();
    }

    // map updates its observer list, newly observed COs report to me by AM_OBSERVE
    AMViewRange amVR;
    std::memset(&amVR, 0, sizeof(amVR));

    amVR.X = X();
    amVR.Y = Y();
    amVR.oldViewRange = oldViewRange;
    amVR.newViewRange =  m_viewRange;

    m_actorPod->post(mapUID(), {AM_VIEWRANGE, amVR});
}

void Player::addPKPoint(int added)
{
    fflassert(added != 0, added);

    const auto wasRedName = redName();
    m_pkPoint = std::max<int>(0, m_pkPoint + added);

    dbUpdatePKPoint();
    if(wasRedName != redName()){
        // name color is derived from the pk point, tell everyone who can see me
        reportName();
        postNetMessage(SM_TEXT, str_printf(u8"%s", redName() ? u8"你已经变成红名，城里的商人不会再和你交易" : u8"你的红名已经洗清"));
    }
}

void Player::postTeamError(int error)
{
    SMTeamError smTE;
    std::memset(&smTE, 0, sizeof(smTE));

    smTE.error = error;
    postNetMessage(SM_TEAMERROR, smTE);
}

void Player::postTeamUpdate()
{
    for(const auto member: m_teamMemberList){
        if(member != UID()){
            m_actorPod->post(member, AM_TEAMUPDATE);
        }
    }
}

void Player::leaveTeam()
{
    if(m_teamLeader == UID()){
        std::vector<uint64_t> memberList;
        for(const auto uid: m_teamMemberList){
            if(uid != UID()){
                memberList.push_back(uid);
            }
        }

        if(!memberList.empty()){
            const auto newLeader = memberList.front();
            m_actorPod->post(newLeader, {AM_TRANSFERTEAMLEADER, cerealf::serialize(SDTransferTeamLeader
            {
                .memberList = std::move(memberList),
                .req = m_teamRequirement,
            })});
        }
    }
    else if(m_teamLeader){
        m_actorPod->post(m_teamLeader, AM_REQUESTLEAVETEAM);
    }

    setTeamLeader(0);
    m_teamMemberList.clear();
    m_teamRequirement = {};
}

int Player::teamStat() const
{
    const auto combatNode = getCombatNode(m_sdItemStorage.wear, {}, job(), level());
    /**/ if(job() & JOB_WARRIOR) return combatNode.dc[1];
    else if(job() & JOB_WIZARD ) return combatNode.mc[1];
    else if(job() & JOB_TAOIST ) return combatNode.sc[1];
    else                         return 0;
}

bool Player::meetTeamRequirement(const SDTeamReq &sdTR) const
{
    return sdTR.accept(job(), to_d(level()), teamStat(), [this](uint32_t magicID)
    {
        return m_sdLearnedMagicList.has(magicID);
    });
}

corof::awaitable<int> Player::addTeamMember(uint64_t uid)
{
    fflassert(m_teamLeader == UID());
    if(std::ranges::contains(m_teamMemberList, uid)){
        co_return TEAMERR_NONE;
    }

    if(m_teamMemberList.size() >= to_uz(m_teamRequirement.memberLimit())){
        co_return TEAMERR_FULL;
    }

    // applicant checks requirement by its own data and reserves itself to this team if accepts
    switch(const auto rmpk = co_await m_actorPod->send(uid, {AM_JOINTEAM, cerealf::serialize(m_teamRequirement)}); rmpk.type()){
        case AM_OK:
            {
                break;
            }
        default:
            {
                co_return TEAMERR_BADCANDIDATE;
            }
    }

    // team may have changed during the co_await
    if(m_teamLeader != UID() || m_teamMemberList.size() >= to_uz(m_teamRequirement.memberLimit())){
        m_actorPod->post(uid, AM_TEAMUPDATE); // let applicant drop the reservation
        co_return (m_teamLeader == UID()) ? TEAMERR_FULL : TEAMERR_NOTLEADER;
    }

    if(!std::ranges::contains(m_teamMemberList, uid)){
        m_teamMemberList.push_back(uid);
        postTeamUpdate();
        co_await reportTeamMemberList();
    }
    co_return TEAMERR_NONE;
}

void Player::setTeamLeader(uint64_t teamLeader)
{
    const bool wasLeader = (m_teamLeader == UID());
    m_teamLeader = teamLeader;

    if(const bool isLeader = (m_teamLeader == UID()); isLeader != wasLeader){
        m_teamCandidateSet.clear();

        SMPlayerTeamLeader smPTL;
        std::memset(&smPTL, 0, sizeof(smPTL));

        smPTL.uid = UID();
        smPTL.teamLeader = isLeader;
        dispatchNetPackage(true, SM_PLAYERTEAMLEADER, smPTL);
    }
}

void Player::reportName()
{
    dispatchNetPackage(true, SM_CONAME, cerealf::serialize(SDCOName
    {
        .uid = UID(),
        .name = name(),
        .nameColor = nameColor(),
    }));
}

bool Player::repairInventoryItem(uint32_t itemID, uint32_t seqID, bool special)
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);
    if(!ir || ir.isGold()){
        return false;
    }

    const auto item = findInventoryItem(itemID, seqID);
    if(!item || item->duration[0] >= item->duration[1]){
        return false;
    }

    if(!special){
        // normal repair permanently wears the item out by 1/SYS_DURALOSSRATE of the restored
        // durability, the remainder is taken by chance so that repairing a slightly damaged
        // item still risks the max durability, this is why 特殊修理 exists

        const auto restored = item->duration[1] - item->duration[0];
        const auto lostMax = restored / SYS_DURALOSSRATE + (to_uz(1 + mathf::rand<int>(0, SYS_DURALOSSRATE)) <= restored % SYS_DURALOSSRATE ? 1 : 0);

        item->duration[1] = std::max<size_t>(1, item->duration[1] - lostMax);
    }

    item->duration[0] = item->duration[1];

    dbUpdateInventoryItem(dbid(), *item);
    reportUpdateItem(*item);
    return true;
}

void Player::postExp()
{
    SMExp smE;
    std::memset(&smE, 0, sizeof(smE));
    smE.exp = exp();
    postNetMessage(SM_EXP, smE);
}

bool Player::canWear(uint32_t itemID, int wltype) const
{
    fflassert(itemID, itemID);
    fflassert(wltype >= WLG_BEGIN, wltype);
    fflassert(wltype <  WLG_END  , wltype);

    const auto &ir = DBCOM_ITEMRECORD(itemID);
    if(!ir){
        return false;
    }

    if(!ir.canWear(wltype)){
        return false;
    }

    if(wltype == WLG_DRESS && (!ir.clothGender().has_value() || ir.clothGender().value() != gender())){
        return false;
    }

    return true;
}

std::vector<std::string> Player::parseRemoteCall(const char *query)
{
    fflassert(str_haschar(query));

    const char *beginPtr = query;
    const char *endPtr   = query + std::strlen(query);

    std::vector<std::string> result;
    while(true){
        beginPtr = std::find_if_not(beginPtr, endPtr, [](char chByte)
        {
            return chByte == ' ';
        });

        if(beginPtr == endPtr){
            break;
        }

        const char *donePtr = std::find(beginPtr, endPtr, ' ');
        result.emplace_back(beginPtr, donePtr);
        beginPtr = donePtr;
    }
    return result;
}

void Player::afterChangeGLoc()
{
    // player can't move while stall is open
    // if a script moves it anyway, the stall can't stay at its saved location
    if(stallSelling()){
        closeStall();
    }

    for(const auto uid: m_slaveList){
        dispatchAction(uid, makeActionStand());
    }

    if(m_teamLeader){
        for(const auto uid: m_teamMemberList){
            if(uid != UID()){
                dispatchAction(uid, makeActionStand());
            }
        }
    }
}

int Player::maxHP() const
{
    const int maxHPTaoist  = 100 + level() *  50;
    const int maxHPWarrior = 300 + level() * 100;
    const int maxHPWizard  =  50 + level() *  20;

    int result = 0;
    if(job() & JOB_WARRIOR) result = std::max<int>(result, maxHPWarrior);
    if(job() & JOB_TAOIST ) result = std::max<int>(result, maxHPTaoist );
    if(job() & JOB_WIZARD ) result = std::max<int>(result, maxHPWizard );
    return result;
}

int Player::maxMP() const
{
    const int maxMPTaoist  = 200 + level() *  50;
    const int maxMPWarrior = 100 + level() *  10;
    const int maxMPWizard  = 500 + level() * 200;

    int result = 0;
    if(job() & JOB_WARRIOR) result = std::max<int>(result, maxMPWarrior);
    if(job() & JOB_TAOIST ) result = std::max<int>(result, maxMPTaoist );
    if(job() & JOB_WIZARD ) result = std::max<int>(result, maxMPWizard );
    return result;
}

bool Player::consumeBook(uint32_t itemID)
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);
    fflassert(ir);
    fflassert(ir.isBook());

    // a plain 技能书 is raw material, a 武功教头 has to copy it out first
    if(!ir.isMagicBook()){
        postNetMessage(SM_TEXT, str_printf(u8"%s只是一本旧书，要找武功教头誊抄成秘籍才能修炼", to_cstr(ir.name)));
        return false;
    }

    const auto magicID = DBCOM_MAGICID(ir.book.magic);
    const auto &mr = DBCOM_MAGICRECORD(magicID);

    fflassert(magicID);
    fflassert(mr);

    if(m_sdLearnedMagicList.has(magicID)){
        postNetMessage(SM_TEXT, str_printf(u8"无法学习%s，因为你已掌握此技能", to_cstr(mr.name)));
        return false;
    }

    if(!g_server->argParser->sharedConfig().disableLearnMagicCheckJob){
        bool hasJob = false;
        for(const auto jobstr: jobf::jobName(job())){
            if(to_u8sv(jobstr) == mr.req.job){
                hasJob = true;
            }
        }

        if(!hasJob){
            postNetMessage(SM_TEXT, str_printf(u8"无法学习%s，因为此项技能需要职业为%s", to_cstr(mr.name), to_cstr(mr.req.job)));
            return false;
        }
    }

    if(to_d(level()) < mr.req.level[0] && !g_server->argParser->sharedConfig().disableLearnMagicCheckLevel){
        postNetMessage(SM_TEXT, str_printf(u8"无法学习%s，因为你尚未到达%d级", to_cstr(mr.name), mr.req.level[0]));
        return false;
    }

    if(str_haschar(mr.req.prior) && !g_server->argParser->sharedConfig().disableLearnMagicCheckPrior){
        const auto priorMagicID = DBCOM_MAGICID(mr.req.prior);
        const auto &priorMR = DBCOM_MAGICRECORD(priorMagicID);

        fflassert(priorMagicID);
        fflassert(priorMR);

        if(!m_sdLearnedMagicList.has(priorMagicID)){
            postNetMessage(SM_TEXT, str_printf(u8"无法学习%s，因为你尚未学习前置魔法%s", to_cstr(mr.name), to_cstr(priorMR.name)));
            return false;
        }
    }

    m_sdLearnedMagicList.magicList.push_back(SDLearnedMagic
    {
        .magicID = magicID,
    });

    dbLearnMagic(magicID);
    postNetMessage(SM_TEXT, str_printf(u8"恭喜掌握%s", to_cstr(mr.name)));
    postNetMessage(SM_LEARNEDMAGICLIST, cerealf::serialize(m_sdLearnedMagicList));
    return true;
}

bool Player::consumePotion(uint32_t itemID)
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);
    fflassert(ir);
    fflassert(ir.isPotion());

    if(addBuff(UID(), 0, DBCOM_BUFFID(ir.name))){
        return true;
    }
    return false;
}

corof::awaitable<std::optional<SDTeamMemberList>> Player::pullTeamMemberList()
{
    if(!m_teamLeader){
        co_return SDTeamMemberList{};
    }

    if(m_teamLeader != UID()){
        switch(const auto rmpk = co_await m_actorPod->send(m_teamLeader, AM_QUERYTEAMMEMBERLIST); rmpk.type()){
            case AM_TEAMMEMBERLIST:
                {
                    const auto sdTML = rmpk.deserialize<SDTeamMemberList>();
                    fflassert(sdTML.hasMember(UID())); // keep this function read only
                    co_return sdTML;
                }
            default:
                {
                    co_return std::nullopt;
                }
        }
    }

    SDTeamMemberList sdTML;

    sdTML.teamLeader = m_teamLeader;
    sdTML.req = m_teamRequirement;

    std::vector<uint64_t> offlineList;
    const auto memberList = m_teamMemberList; // can change during co_await

    for(const auto uid: memberList){
        if(uid == UID()){
            sdTML.memberList.push_back(SDTeamPlayer
            {
                .uid = UID(),
                .level = level(),
                .job = job(),
                .name = name(),
            });
        }
        else{
            switch(const auto mpk = co_await m_actorPod->send(uid, AM_QUERYTEAMPLAYER); mpk.type()){
                case AM_TEAMPLAYER:
                    {
                        sdTML.memberList.push_back(mpk.deserialize<SDTeamPlayer>());
                        break;
                    }
                default:
                    {
                        offlineList.push_back(uid);
                        break;
                    }
            }
        }
    }

    if(!offlineList.empty() && m_teamLeader == UID()){
        std::erase_if(m_teamMemberList, [&offlineList](uint64_t uid){ return std::ranges::contains(offlineList, uid); });
    }
    co_return sdTML;
}

corof::awaitable<bool> Player::followTeamLeader()
{
    if(!m_teamLeader || stallSelling()){
        co_return false;
    }

    const auto coLocOpt = co_await getCOLocation(m_teamLeader);
    if(!coLocOpt.has_value()){
        co_return false;
    }

    const auto fnRequestMove = [thisptr = this](this auto, int dstX, int dstY) -> corof::awaitable<bool>
    {
        // NDK r30's clang segfaults constant-evaluating a variable initializer that reads a capture of a this-auto lambda
        // e.g. the BOPathFinder below, or a const int, go through a local, a pointer's initializer is never evaluated
        const auto player = thisptr;

        BattleObject::BOPathFinder finder(player, 1);
        if(!finder.search(player->X(), player->Y(), player->Direction(), dstX, dstY).hasPath()){
            co_return false;
        }

        const auto oldX = player->X();
        const auto oldY = player->Y();

        const auto nextGLoc = finder.getPathNode().at(1);
        const auto doneMove = co_await player->requestMove(nextGLoc.X, nextGLoc.Y, player->moveSpeed(), false, false);

        if(doneMove){
            player->reportAction(player->UID(), player->mapUID(), ActionMove
            {
                .speed = SYS_DEFSPEED,
                .x = oldX,
                .y = oldY,
                .aimX = player->X(),
                .aimY = player->Y(),
            });
        }

        co_return doneMove;
    };

    if(const auto &coLoc = coLocOpt.value(); coLoc.mapUID != mapUID()){
        const auto [backX, backY] = pathf::getBackGLoc(coLoc.x, coLoc.y, coLoc.direction, 1);
        co_return co_await requestMapSwitch(coLoc.mapUID, backX, backY, false);
    }
    else if(const auto cdist = mathf::CDistance<double>(coLoc.x, coLoc.y, X(), Y()); cdist <= 1){
        const auto [backX, backY] = pathf::getBackGLoc(coLoc.x, coLoc.y, coLoc.direction, 1);
        switch(mathf::LDistance2<int>(backX, backY, X(), Y())){
            case 0:
                {
                    if(Direction() != coLoc.direction){
                        m_direction = coLoc.direction;
                        dispatchAction(makeActionStand());
                    }
                    co_return true;
                }
            default:
                {
                    co_return co_await fnRequestMove(backX, backY);
                }
        }
    }
    else if(cdist < 10){
        co_return co_await fnRequestMove(coLoc.x, coLoc.y);
    }
    else{
        const auto [backX, backY] = pathf::getBackGLoc(coLoc.x, coLoc.y, coLoc.direction, 3);
        co_return co_await requestSpaceMove(backX, backY, false);
    }
}

std::string Player::sendDelivery(std::vector<SDItem> itemList)
{
    auto delivery = dbCreateDelivery(dbid(), std::move(itemList));
    postNetMessage(SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        std::move(delivery.message),
    }));
    return delivery.record;
}

std::optional<int> Player::claimDelivery(const std::string &record)
{
    // the dbClaim and dbUpdateInventoryItem should be in same database transaction
    // here keep it as it is for simplicity

    // rolls back the claim if the gold doesn't fit, delivery stays unclaimed
    auto transaction = g_server->dbPod->createTransaction();
    if(const auto claimedItemList = dbClaimDelivery(record); claimedItemList.has_value()){
        size_t claimedGold = 0;
        for(const auto &item: claimedItemList.value()){
            if(item.isGold()){
                if(to_u64(item.count) > SYS_MAXGOLD - to_u64(gold()) - to_u64(claimedGold)){
                    return CDERR_GOLDFULL;
                }
                claimedGold += item.count;
            }
        }

        transaction.commit();
        for(const auto &item: claimedItemList.value()){
            if(item.isGold()){
                const bool added = addGold(item.count);
                fflassert(added, gold(), item.count); // checked above
            }
            else{
                addInventoryItem(item, false);
            }
        }
        return std::nullopt;
    }
    else{
        return claimedItemList.error();
    }
}

void Player::loadStall()
{
    // stall only lives with its player actor, logout closes it
    // a stall found at login is left by a crash, close it and return items to inventory

    if(dbLoadStall(dbid()).has_value()){
        dbCloseStall(dbid(), m_sdItemStorage.inventory);
    }

    m_sdStall.clear();
    m_sdStall.dbid = dbid();
}

void Player::reloadStall()
{
    const bool wasSelling = stallSelling();

    m_sdStall = dbLoadStall(dbid()).value_or(SDStall{});
    m_sdStall.dbid = dbid();

    if(stallSelling() && m_sdStall.empty()){
        dbCloseStall(dbid(), m_sdItemStorage.inventory);
        m_sdStall.clear();
        m_sdStall.dbid = dbid();
    }

    postStall();
    if(wasSelling != stallSelling()){
        dispatchStallState();
    }
}

void Player::closeStall()
{
    auto inventory = m_sdItemStorage.inventory;
    const auto updatedItemList = dbCloseStall(dbid(), inventory);

    m_sdItemStorage.inventory = std::move(inventory);
    for(const auto &item: updatedItemList){
        reportUpdateItem(item);
    }
    reloadStall();
}

void Player::postStall()
{
    postNetMessage(SM_STALL, cerealf::serialize(m_sdStall));
}

void Player::postStallError(int error, uint64_t respID)
{
    postNetMessage(SM_STALLERROR, SMStallError
    {
        .error = to_u8(error),
    }, respID);
}

void Player::dispatchStallState()
{
    SMPlayerStall smPS;
    std::memset(&smPS, 0, sizeof(smPS));

    smPS.uid = UID();
    smPS.selling = stallSelling();
    dispatchNetPackage(true, SM_PLAYERSTALL, smPS);
}

void Player::setHorse(int horse)
{
    if(!(horse >= HORSE_BEGIN && horse < HORSE_END)){
        horse = HORSE_NONE;
    }

    if(horse == m_horse){
        return;
    }

    m_horse = horse;
    dbUpdateHorse();

    if(m_horse == HORSE_NONE){
        setOnHorse(false);
    }
    else if(onHorse()){
        dispatchHorseState();
    }
}

void Player::setOnHorse(bool riding)
{
    riding = riding && (m_horse != HORSE_NONE);
    if(riding != m_onHorse){
        m_onHorse = riding;
        dispatchHorseState();
    }
}

void Player::dispatchHorseState()
{
    SMPlayerHorse smPH;
    std::memset(&smPH, 0, sizeof(smPH));

    smPH.uid = UID();
    smPH.horse = ridingHorse();
    dispatchNetPackage(true, SM_PLAYERHORSE, smPH);
}

void Player::postMountError(int error)
{
    SMMountError smME;
    std::memset(&smME, 0, sizeof(smME));

    smME.error = to_u8(error);
    postNetMessage(SM_MOUNTERROR, smME);
}

int Player::createGuild(const std::string &guildName, size_t cost, uint32_t itemID)
{
    if(m_guild){
        return GUILDERR_INGUILD;
    }

    if(gold() < cost){
        return GUILDERR_NOGOLD;
    }

    if(itemID && !hasInventoryItem(itemID, 0, 1)){
        return GUILDERR_NOITEM;
    }

    if(const auto result = dbCreateGuild(dbid(), guildName); !result.has_value()){
        return result.error();
    }

    if(cost){
        setGold(gold() - cost);
    }

    if(itemID){
        removeInventoryItem(itemID, 0, 1);
    }

    updateGuild({});
    return GUILDERR_NONE;
}

void Player::reloadGuild()
{
    if(auto guild = dbLoadGuildMembership(dbid()); guild != m_guild){
        m_guild = std::move(guild);
        dispatchNetPackage(true, SM_PLAYERGUILD, cerealf::serialize(buildPlayerGuild(dbid(), m_guild)));
    }
}

void Player::postGuildInfo()
{
    auto info = m_guild ? dbLoadGuildInfo(m_guild->guildID) : SDGuildInfo{};
    for(auto &member: info.memberList){
        member.online = g_server->actorPool->checkUIDExist(uidf::getPlayerUID(member.dbid));
    }
    postNetMessage(SM_GUILDINFO, cerealf::serialize(info));
}

// after a guild change, reloads me and the listed players, include those who just left the guild
void Player::updateGuild(const std::vector<uint32_t> &dbidList)
{
    reloadGuild();
    postGuildInfo();
    refreshGuildWarList(false);

    for(const auto memberDBID: dbidList){
        if(memberDBID != dbid()){
            m_actorPod->post(uidf::getPlayerUID(memberDBID), AM_GUILDUPDATE);
        }
    }
}

// saved as a chat message from 系统助手, so an offline player gets it at next login
void Player::postSystemMessage(uint32_t toDBID, const std::string &xmlChatMsg)
{
    const SDChatPeerID toCPID(CPR_PLAYER, toDBID);
    const auto msgBuf = cerealf::serialize(xmlChatMsg);
    const auto [msgId, tstamp] = dbSaveChatMessage(SDChatPeerID(CPR_SPECIAL, SYS_CHATDBID_SYSTEM), toCPID, msgBuf, std::nullopt);

    forwardNetPackage(uidf::getPlayerUID(toDBID), SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        SDChatMessage
        {
            .seq = SDChatMessageDBSeq
            {
                .id = msgId,
                .timestamp = tstamp,
            },

            .refer = std::nullopt,

            .from {CPR_SPECIAL, SYS_CHATDBID_SYSTEM},
            .to   {CPR_PLAYER, toDBID},

            .message = msgBuf,
        },
    }));
}

void Player::postGuildError(int error)
{
    SMGuildError smGE;
    std::memset(&smGE, 0, sizeof(smGE));

    smGE.error = to_u8(error);
    postNetMessage(SM_GUILDERROR, smGE);
}

// gold is taken only when the war gets declared, the leader is checked in database
int Player::declareGuildWar(const std::string &enemyName, size_t cost)
{
    if(gold() < cost){
        return GUILDERR_NOGOLD;
    }

    const auto enemyID = dbDeclareGuildWar(dbid(), enemyName);
    if(!enemyID.has_value()){
        return enemyID.error();
    }

    if(cost){
        setGold(gold() - cost);
    }

    auto dbidList = dbLoadGuildMemberList(dbLoadGuildID(dbid()));
    std::ranges::copy(dbLoadGuildMemberList(enemyID.value()), std::back_inserter(dbidList));

    updateGuild(dbidList);
    return GUILDERR_NONE;
}

// postAll tells every war again, for a client which just logged in
void Player::refreshGuildWarList(bool postAll)
{
    const auto now = hres_tstamp::epoch();
    auto warList = m_guild ? dbLoadGuildWarList(m_guild->guildID, now) : std::vector<SDGuildWar>{};

    for(const auto &war: warList){
        // a war declared again has a new end time, it counts as a new war
        const bool newWar = std::ranges::find(m_guildWarList, war) == m_guildWarList.end();
        if(newWar){
            scheduleGuildWarEnd(war);
        }

        if(newWar || postAll){
            postNetMessage(SM_TEXT, str_printf(u8"你的行会正在和%s行会进行行会战争，还剩%llu分钟", war.guildName.c_str(), to_llu((war.endTime - now + 59) / 60)));
        }
    }

    m_guildWarList = std::move(warList);
    postNetMessage(SM_GUILDWARLIST, cerealf::serialize(SDGuildWarList
    {
        .guildID = m_guild ? m_guild->guildID : 0,
        .warList = m_guildWarList,
    }));
}

void Player::scheduleGuildWarEnd(const SDGuildWar &war)
{
    const auto now = hres_tstamp::epoch();
    addDelay((war.endTime > now ? war.endTime - now : 0) * 1000 + 500, [war, this](bool timeout)
    {
        if(!timeout){
            return;
        }

        // gone with a guild change, or declared again which has its own timer
        if(std::ranges::find(m_guildWarList, war) == m_guildWarList.end()){
            return;
        }

        if(hres_tstamp::epoch() < war.endTime){
            scheduleGuildWarEnd(war);
            return;
        }

        postNetMessage(SM_TEXT, str_printf(u8"你的行会和%s行会的行会战争结束了", war.guildName.c_str()));
        refreshGuildWarList(false);
    });
}

bool Player::atGuildWar(uint64_t playerUID) const
{
    return m_guild && dbAtGuildWar(m_guild->guildID, dbLoadGuildID(uidf::getPlayerDBID(playerUID)));
}

SDPlayerGuild Player::buildPlayerGuild(uint32_t argDBID, const std::optional<DBGuildMembership> &guild)
{
    return SDPlayerGuild
    {
        .dbid = argDBID,
        .guildID = guild ? guild->guildID : 0,
        .guildName = guild ? guild->guildName : std::string{},
        .title = guild ? guild->title : std::string{},
    };
}
