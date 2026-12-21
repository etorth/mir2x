#include <ctime>
#include <chrono>
#include <thread>
#include <unistd.h> // getpid()
#include "log.hpp"
#include "uidf.hpp"
#include "totype.hpp"
#include "hexstr.hpp"
#include "sysconst.hpp"
#include "fflerror.hpp"
#include "luamodule.hpp"
#include "raiitimer.hpp"
#include "dbcomid.hpp"
#include "fileptr.hpp"
#include "cerealf.hpp"
#include "luaf.hpp"
#include "xmlf.hpp"

// records have implicit operator bool, sol2 automagic sees a == b and a < b as valid and binds them as __eq/__lt
// which compares the bools, disable automagic and bind __eq explicitly
template<> struct sol::is_automagical<ItemRecord   >: std::false_type {};
template<> struct sol::is_automagical<MonsterRecord>: std::false_type {};

LuaModule::LuaModule()
    : m_luaState()
    , m_replaceEnv(m_luaState, sol::create)
{
    m_luaState.open_libraries();
    execRawString(R"###(
        local _G = _G
        local error = error
        local coroutine = coroutine
        local setmetatable = setmetatable

        -- maps a coroutine to its sandboxed globals
        --
        -- keys are weak because a coroutine can be dropped without ever running the __close below
        -- i.e. one abandoned while suspended and never closed, or a server runner destroyed together with its actor
        -- ServerLuaCoroutineRunner runs lua_closethread() on runners that raise or get closed, but runs no lua at actor teardown
        -- its entry would otherwise stay forever, and because the key is the coroutine itself a strong reference would also keep the dead coroutine alive and unreclaimable
        --
        -- with weak keys the collector drops both once nothing else refers to the coroutine
        -- __close stays as the prompt path that frees the entry as soon as the coroutine finishes, raises, or gets closed

        local _RSVD_NAME_G_threadSandBox = setmetatable({}, {__mode = 'k'})

        function getTLSTable()
            local threadId, inMainThread = coroutine.running()
            if inMainThread then
                error('call getTLSTable() in main thread')
            else
                if _RSVD_NAME_G_threadSandBox[threadId] == nil then
                    _RSVD_NAME_G_threadSandBox[threadId] = {}
                end
                return _RSVD_NAME_G_threadSandBox[threadId]
            end
        end

        local _RSVD_NAME_clearTLSTable = {}
        setmetatable(_RSVD_NAME_clearTLSTable, {__close = function()
            local threadId, inMainThread = coroutine.running()
            if inMainThread then
                error('call clearTLSTable() in main thread')
            else
                _RSVD_NAME_G_threadSandBox[threadId] = nil
            end
        end})

        function autoClearTLSTable()
            return _RSVD_NAME_clearTLSTable
        end

        _RSVD_NAME_replaceEnvMetaTable = {
            __index = function(_, key)
                local threadId, inMainThread = coroutine.running()
                if not inMainThread then
                    if _RSVD_NAME_G_threadSandBox[threadId] ~= nil and _RSVD_NAME_G_threadSandBox[threadId][key] ~= nil then
                        return _RSVD_NAME_G_threadSandBox[threadId][key]
                    end
                end
                return _G[key]
            end,

            __newindex = function(_, key, value)
                local threadId, inMainThread = coroutine.running()
                if inMainThread then
                    _G[key] = value
                else
                    if _RSVD_NAME_G_threadSandBox[threadId] == nil then
                        _RSVD_NAME_G_threadSandBox[threadId] = {}
                    end
                    _RSVD_NAME_G_threadSandBox[threadId][key] = value
                end
            end
        }
    )###");

    m_replaceEnv[sol::metatable_key] = sol::table(m_luaState["_RSVD_NAME_replaceEnvMetaTable"]);

    // idea from: https://blog.rubenwardy.com/2020/07/26/sol3-script-sandbox/
    // set replaceEnv as default environment, otherwise I don't know how to setup replaceEnv to thread/coroutine

    lua_rawgeti(m_luaState.lua_state(), LUA_REGISTRYINDEX, m_replaceEnv.registry_index());
    lua_rawseti(m_luaState.lua_state(), LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);

    // the metatable only needs to be a global long enough for the line above to pick it up
    // drop it now, so scripts can not reach the sandbox internals, m_replaceEnv still holds it

    execString("_RSVD_NAME_replaceEnvMetaTable = nil");

    execString("LOGTYPE_INFO    = 0");
    execString("LOGTYPE_WARNING = 1");
    execString("LOGTYPE_FATAL   = 2");

    execString("UID_NONE  = %d", UID_NONE );
    execString("UID_BEGIN = %d", UID_BEGIN);
    execString("UID_COR   = %d", UID_COR  );
    execString("UID_MAP   = %d", UID_MAP  );
    execString("UID_NPC   = %d", UID_NPC  );
    execString("UID_MON   = %d", UID_MON  );
    execString("UID_PLY   = %d", UID_PLY  );
    execString("UID_RCV   = %d", UID_RCV  );
    execString("UID_QST   = %d", UID_QST  );
    execString("UID_SLO   = %d", UID_SLO  );
    execString("UID_END   = %d", UID_END  );

    execString("INVOP_TRADE  = %d", INVOP_TRADE );
    execString("INVOP_SECURE = %d", INVOP_SECURE);
    execString("INVOP_REPAIR = %d", INVOP_REPAIR);

    execString("GUILDERR_NONE      = %d", GUILDERR_NONE     );
    execString("GUILDERR_INGUILD   = %d", GUILDERR_INGUILD  );
    execString("GUILDERR_NOGUILD   = %d", GUILDERR_NOGUILD  );
    execString("GUILDERR_NOTLEADER = %d", GUILDERR_NOTLEADER);
    execString("GUILDERR_BADNAME   = %d", GUILDERR_BADNAME  );
    execString("GUILDERR_NAMETAKEN = %d", GUILDERR_NAMETAKEN);
    execString("GUILDERR_NOGOLD    = %d", GUILDERR_NOGOLD   );
    execString("GUILDERR_NOITEM    = %d", GUILDERR_NOITEM   );
    execString("GUILDERR_BADTARGET = %d", GUILDERR_BADTARGET);
    execString("GUILDERR_SELFWAR   = %d", GUILDERR_SELFWAR  );

    execString("DIR_UP        = %d", DIR_UP       );
    execString("DIR_UPRIGHT   = %d", DIR_UPRIGHT  );
    execString("DIR_RIGHT     = %d", DIR_RIGHT    );
    execString("DIR_DOWNRIGHT = %d", DIR_DOWNRIGHT);
    execString("DIR_DOWN      = %d", DIR_DOWN     );
    execString("DIR_DOWNLEFT  = %d", DIR_DOWNLEFT );
    execString("DIR_LEFT      = %d", DIR_LEFT     );
    execString("DIR_UPLEFT    = %d", DIR_UPLEFT   );

    execString("WLG_DRESS     = %d", WLG_DRESS   );
    execString("WLG_HELMET    = %d", WLG_HELMET  );
    execString("WLG_WEAPON    = %d", WLG_WEAPON  );
    execString("WLG_SHOES     = %d", WLG_SHOES   );
    execString("WLG_NECKLACE  = %d", WLG_NECKLACE);
    execString("WLG_ARMRING0  = %d", WLG_ARMRING0);
    execString("WLG_ARMRING1  = %d", WLG_ARMRING1);
    execString("WLG_RING0     = %d", WLG_RING0   );
    execString("WLG_RING1     = %d", WLG_RING1   );
    execString("WLG_TORCH     = %d", WLG_TORCH   );
    execString("WLG_CHARM     = %d", WLG_CHARM   );

    execString("AUCTIONCAT_ALL      = %d", AUCTIONCAT_ALL     );
    execString("AUCTIONCAT_DRESS    = %d", AUCTIONCAT_DRESS   );
    execString("AUCTIONCAT_WEAPON   = %d", AUCTIONCAT_WEAPON  );
    execString("AUCTIONCAT_NECKLACE = %d", AUCTIONCAT_NECKLACE);
    execString("AUCTIONCAT_HELMET   = %d", AUCTIONCAT_HELMET  );
    execString("AUCTIONCAT_RING     = %d", AUCTIONCAT_RING    );
    execString("AUCTIONCAT_ARMRING  = %d", AUCTIONCAT_ARMRING );
    execString("AUCTIONCAT_SHOES    = %d", AUCTIONCAT_SHOES   );
    execString("AUCTIONCAT_POTION   = %d", AUCTIONCAT_POTION  );
    execString("AUCTIONCAT_BOOK     = %d", AUCTIONCAT_BOOK    );
    execString("AUCTIONCAT_OTHER    = %d", AUCTIONCAT_OTHER   );

    execString("SYS_DEBUG = %s", to_boolcstr(SYS_DEBUG));

    execString("SYS_LABEL = %s", luaf::quotedLuaString(SYS_LABEL).c_str());
    execString("SYS_ENTER = %s", luaf::quotedLuaString(SYS_ENTER).c_str());
    execString("SYS_DONE  = %s", luaf::quotedLuaString(SYS_DONE ).c_str());
    execString("SYS_EXIT  = %s", luaf::quotedLuaString(SYS_EXIT ).c_str());
    execString("SYS_ABORT = %s", luaf::quotedLuaString(SYS_ABORT).c_str());

    execString("SYS_LUANIL = %s", luaf::quotedLuaString(SYS_LUANIL).c_str());

    execString("SYS_POSINF = %s", str_quoted(SYS_POSINF).c_str());
    execString("SYS_NEGINF = %s", str_quoted(SYS_NEGINF).c_str());

    execString(R"###(
        -- lua system quest variables
        -- access as table

        SYS_QUESTFIELD = {

             VARS = %s,
            FLAGS = %s,
            STATE = %s,

            TEAM = {
                LEADER     = %s,
                MEMBERLIST = %s,
                ROLELIST   = %s,
            },
        }
    )###",

    luaf::quotedLuaString(SYS_QUESTFIELD::VARS            ).c_str(),
    luaf::quotedLuaString(SYS_QUESTFIELD::FLAGS           ).c_str(),
    luaf::quotedLuaString(SYS_QUESTFIELD::STATE           ).c_str(),
    luaf::quotedLuaString(SYS_QUESTFIELD::TEAM::LEADER    ).c_str(),
    luaf::quotedLuaString(SYS_QUESTFIELD::TEAM::MEMBERLIST).c_str(),
    luaf::quotedLuaString(SYS_QUESTFIELD::TEAM::ROLELIST  ).c_str());


    execString("SYS_NPCERROR = \'%s\'", SYS_NPCERROR);

    execString("SYS_EXECDONE   = %s", str_quoted(SYS_EXECDONE  ).c_str());
    execString("SYS_EXECCLOSE  = %s", str_quoted(SYS_EXECCLOSE ).c_str());
    execString("SYS_EXECBADUID = %s", str_quoted(SYS_EXECBADUID).c_str());
    execString("SYS_EXECERROR  = %s", str_quoted(SYS_EXECERROR ).c_str());

    execString("SYS_FLAGVAL = %s", str_quoted(SYS_FLAGVAL).c_str());

    execString("SYS_EPDEF = \'%s\'", SYS_EPDEF);
    execString("SYS_EPUID = \'%s\'", SYS_EPUID);
    execString("SYS_EPQST = \'%s\'", SYS_EPQST);

    execString("SYS_ON_BEGIN     = %d", SYS_ON_BEGIN);
    execString("SYS_ON_GAINEXP   = %d", SYS_ON_GAINEXP);
    execString("SYS_ON_GAINITEM  = %d", SYS_ON_GAINITEM);
    execString("SYS_ON_GAINGOLD  = %d", SYS_ON_GAINGOLD);
    execString("SYS_ON_ONLINE    = %d", SYS_ON_ONLINE);
    execString("SYS_ON_OFFLINE   = %d", SYS_ON_OFFLINE);
    execString("SYS_ON_DIE       = %d", SYS_ON_DIE);
    execString("SYS_ON_REVIVE    = %d", SYS_ON_REVIVE);
    execString("SYS_ON_LEVELUP   = %d", SYS_ON_LEVELUP);
    execString("SYS_ON_KILL      = %d", SYS_ON_KILL);
    execString("SYS_ON_TEAMUP    = %d", SYS_ON_TEAMUP);
    execString("SYS_ON_TEAMDOWN  = %d", SYS_ON_TEAMDOWN);
    execString("SYS_ON_APPEAR    = %d", SYS_ON_APPEAR);
    execString("SYS_ON_DISAPPEAR = %d", SYS_ON_DISAPPEAR);
    execString("SYS_ON_END       = %d", SYS_ON_END);

    execString("SYS_COOP        = \'%s\'", SYS_COOP);
    execString("SYS_QSTFSM      = \'%s\'", SYS_QSTFSM);
    execString("SYS_HIDE        = \'%s\'", SYS_HIDE);
    execString("SYS_CHECKACTIVE = \'%s\'", SYS_CHECKACTIVE);
    execString("SYS_ALLOWREDNAME = \'%s\'", SYS_ALLOWREDNAME);

    execString("SYS_SPACEMOVE = %s", str_quoted(SYS_SPACEMOVE).c_str());
    execString("SYS_SAFEZONE = %s", str_quoted(SYS_SAFEZONE).c_str());

    execString("math.randomseed(%d)", to_d(hres_tstamp().to_nsec() % 1000000ULL));

    bindFunction("debugAttach", [this]()
    {
        addLogString(1, str_printf("Waiting for debugger to attach pid %llu", to_llu(getpid())).c_str());
    });

    bindFunction("addLogString", [this](sol::object logType, sol::object logInfo)
    {
        if(logType.is<int>() && logInfo.is<std::string>()){
            addLogString(logType.as<int>(), logInfo.as<std::string>().c_str());
            return;
        }

        if(logType.is<int>()){
            addLogString(1, str_printf("Invalid argument: addLogString(%d, \"?\")", logType.as<int>()).c_str());
            return;
        }

        if(logInfo.is<std::string>()){
            addLogString(1, str_printf("Invalid argument: addLogString(?, \"%s\")", logInfo.as<std::string>().c_str()).c_str());
            return;
        }

        addLogString(1, "Invalid argument: addLogString(?, \"?\")");
    });

    bindFunction("getTime", [timer = hres_timer()]() -> double
    {
        return timer.diff_msecf();
    });

    bindFunction("getNanoTstamp", []() -> uint64_t
    {
        return hres_tstamp().to_nsec();
    });

    bindFunction("getAbsTime", []() -> int
    {
        return to_d(std::time(nullptr));
    });

    // mirrors of uidf.hpp, all take an UID
    // put them in table uidf to avoid confusion with functions taking monster ID/name, like dbcom.getMonsterID()

    sol::table uidfTable = m_luaState.create_named_table("uidf");

    bindFunction(uidfTable, "getUIDType", [](uint64_t uid)
    {
        return uidf::getUIDType(uid);
    });

    bindFunction(uidfTable, "getUIDString", [](uint64_t uid) -> std::string
    {
        return uidf::getUIDString(uid);
    });

    bindFunction(uidfTable, "isGM", [](uint64_t uid)
    {
        return uidf::isGM(uid);
    });

    bindFunction(uidfTable, "isPlayer", [](uint64_t uid)
    {
        return uidf::isPlayer(uid);
    });

    bindFunction(uidfTable, "isQuest", [](uint64_t uid)
    {
        return uidf::isQuest(uid);
    });

    bindFunction(uidfTable, "isNPChar", [](uint64_t uid)
    {
        return uidf::isNPChar(uid);
    });

    bindFunction(uidfTable, "isReceiver", [](uint64_t uid)
    {
        return uidf::isReceiver(uid);
    });

    bindFunction(uidfTable, "isServiceCore", [](uint64_t uid)
    {
        return uidf::isServiceCore(uid);
    });

    bindFunction(uidfTable, "isPeerCore", [](uint64_t uid, sol::object index)
    {
        if(index == sol::lua_nil){
            return uidf::isPeerCore(uid);
        }
        else{
            return uidf::isPeerCore(uid, index.as<lua_Integer>());
        }
    });

    bindFunction(uidfTable, "isMonster", [](uint64_t uid, sol::object mon)
    {
        if(mon == sol::lua_nil){
            return uidf::isMonster(uid);
        }
        else if(mon.is<lua_Integer>()){
            return uidf::isMonster(uid, to_u32(mon.as<lua_Integer>()));
        }
        else{
            return uidf::isMonster(uid, to_u8rawstr(mon.as<std::string>()).c_str());
        }
    });

    bindFunction(uidfTable, "isMap", [](uint64_t uid)
    {
        return uidf::isMap(uid);
    });

    bindFunction(uidfTable, "isBaseMap", [](uint64_t uid)
    {
        return uidf::isBaseMap(uid);
    });

    bindFunction(uidfTable, "isInstanceMap", [](uint64_t uid)
    {
        return uidf::isInstanceMap(uid);
    });

    bindFunction(uidfTable, "isGuardMode", [](uint64_t uid)
    {
        return uidf::isGuardMode(uid);
    });

    bindFunction(uidfTable, "getMonsterID", [](uint64_t uid) -> int
    {
        return to_d(uidf::getMonsterID(uid));
    });

    bindFunction(uidfTable, "isNeutralMode", [](uint64_t uid)
    {
        return uidf::isNeutralMode(uid);
    });

    bindFunction("sleep", [](int nSleepMS)
    {
        if(nSleepMS > 0){
            std::this_thread::sleep_for(std::chrono::milliseconds(nSleepMS));
        }
    });

    bindFunction("exit", [](int exitCode)
    {
        std::exit(exitCode);
    });

    // mirrors of dbcom.hpp, all take a DB ID or name, never an UID
    // getItem()/getMonster() return the constexpr record itself as usertype, or nil if not exist

    sol::table dbcomTable = m_luaState.create_named_table("dbcom");

    // integer is DB ID, string is DB name
    // returns 0 for any invalid ID/name, throws for other argument type
    const auto fnArgToDBID = [](const sol::object &arg, uint32_t endID, auto fnNameToID) -> uint32_t
    {
        if(arg.is<lua_Integer>()){
            if(const auto id = arg.as<lua_Integer>(); id > 0 && id < to_luaInt(endID)){
                return to_u32(id);
            }
            return 0;
        }
        else if(arg.is<std::string>()){
            return fnNameToID(arg.as<std::string>().c_str());
        }
        else{
            throw fflpanic("invalid argument type: {}", luaf::luaObjTypeString(arg));
        }
    };

    // always push a pointer to the record in _inn_XXXRecordList, never a copy
    // id() is computed as offset in the list, which is per translation unit since the list is in anonymous namespace
    // usertype global names get cleared, scripts can only get records by dbcom.getItem()/dbcom.getMonster()

    m_luaState.new_usertype<ItemRecord>(
        "_RSVD_NAME_ItemRecord",
        sol::no_constructor,
        sol::meta_function::equal_to, [](const ItemRecord &x, const ItemRecord &y){ return &x == &y; },

        "id"         , [](const ItemRecord &ir){ return to_luaInt(&ir - &DBCOM_ITEMRECORD(nullptr)); },
        "name"       , [](const ItemRecord &ir){ return std::string(to_cstr(ir.name)); },
        "type"       , [](const ItemRecord &ir){ return std::string(to_cstr(ir.type)); },
        "weight"     , [](const ItemRecord &ir){ return ir.weight; },
        "price"      , [](const ItemRecord &ir){ return to_luaInt(ir.price); },

        "isGold"     , &ItemRecord::isGold,
        "canStack"   , &ItemRecord::canStack,
        "canBelt"    , &ItemRecord::canBelt,
        "canWear"    , &ItemRecord::canWear,
        "isDress"    , &ItemRecord::isDress,
        "isWeapon"   , &ItemRecord::isWeapon,
        "isRing"     , &ItemRecord::isRing,
        "isHelmet"   , &ItemRecord::isHelmet,
        "isBook"     , &ItemRecord::isBook,
        "isMagicBook", &ItemRecord::isMagicBook,
        "isPotion"   , &ItemRecord::isPotion,
        "isDope"     , &ItemRecord::isDope,
        "isPowder"   , &ItemRecord::isPowder);

    m_luaState.new_usertype<MonsterRecord>(
        "_RSVD_NAME_MonsterRecord",
        sol::no_constructor,
        sol::meta_function::equal_to, [](const MonsterRecord &x, const MonsterRecord &y){ return &x == &y; },

        "id"           , [](const MonsterRecord &mr){ return to_luaInt(&mr - &DBCOM_MONSTERRECORD(nullptr)); },
        "name"         , [](const MonsterRecord &mr){ return std::string(to_cstr(mr.name)); },

        "isGuardMode"  , &MonsterRecord::isGuardMode,
        "isNeutralMode", &MonsterRecord::isNeutralMode);

    m_luaState["_RSVD_NAME_ItemRecord"   ] = sol::lua_nil;
    m_luaState["_RSVD_NAME_MonsterRecord"] = sol::lua_nil;

    bindFunction(dbcomTable, "getItem", [fnArgToDBID](sol::object arg, sol::this_state s) -> sol::object
    {
        if(const auto itemID = fnArgToDBID(arg, DBCOM_ITEMENDID(), [](const char *name){ return DBCOM_ITEMID(name); })){
            if(const auto &ir = DBCOM_ITEMRECORD(itemID)){
                return sol::make_object(sol::state_view(s), &ir);
            }
        }
        return sol::lua_nil;
    });

    bindFunction(dbcomTable, "getMonster", [fnArgToDBID](sol::object arg, sol::this_state s) -> sol::object
    {
        if(const auto monsterID = fnArgToDBID(arg, DBCOM_MONSTERENDID(), [](const char *name){ return DBCOM_MONSTERID(name); })){
            if(const auto &mr = DBCOM_MONSTERRECORD(monsterID)){
                return sol::make_object(sol::state_view(s), &mr);
            }
        }
        return sol::lua_nil;
    });

    bindFunction(dbcomTable, "getItemName", [](sol::object arg, sol::this_state s) -> sol::object
    {
        if(arg.is<lua_Integer>()){
            if(const auto name = DBCOM_ITEMRECORD(arg.as<lua_Integer>()).name; str_haschar(name)){
                return sol::object(sol::state_view(s), sol::in_place_type<std::string>, std::string(to_cstr(name)));
            }
            return sol::lua_nil;
        }
        else if(arg == sol::lua_nil){
            return sol::lua_nil;
        }
        else{
            throw fflpanic("invalid argument type: {}", luaf::luaObjTypeString(arg));
        }
    });

    bindFunction(dbcomTable, "getItemID", [](std::string itemName, sol::this_state s) -> sol::object
    {
        if(const auto id = DBCOM_ITEMID(to_u8rawstr(itemName).c_str()); id > 0){
            return sol::object(sol::state_view(s), sol::in_place_type<lua_Integer>, to_luaInt(id));
        }
        return sol::lua_nil;
    });

    bindFunction(dbcomTable, "getMonsterName", [](int monsterID, sol::this_state s) -> sol::object
    {
        sol::state_view sv(s);
        if(const auto name = DBCOM_MONSTERRECORD(monsterID).name; str_haschar(name)){
            return sol::object(sol::state_view(s), sol::in_place_type<std::string>, std::string(to_cstr(name)));
        }
        return sol::lua_nil;
    });

    bindFunction(dbcomTable, "getMonsterID", [](std::string monsterName, sol::this_state s) -> sol::object
    {
        // takes monster name only
        // use uidf.getMonsterID(uid) to get monster ID from an UID
        if(const auto id = DBCOM_MONSTERID(to_u8rawstr(monsterName).c_str()); id > 0){
            return sol::object(sol::state_view(s), sol::in_place_type<lua_Integer>, to_luaInt(id));
        }
        return sol::lua_nil;
    });

    bindFunction(dbcomTable, "getMapName", [](int mapID) -> std::string
    {
        return to_cstr(DBCOM_MAPRECORD(mapID).name);
    });

    bindFunction(dbcomTable, "getMapID", [](std::string mapName, sol::this_state s) -> sol::object
    {
        if(const auto id = DBCOM_MAPID(to_u8rawstr(mapName).c_str()); id > 0){
            return sol::object(sol::state_view(s), sol::in_place_type<lua_Integer>, to_luaInt(id));
        }
        return sol::lua_nil;
    });

    bindFunction("hexString", [](std::string s)
    {
        char buf[8];
        std::string hexStr;

        for(const auto ch: s){
            hexStr.insert(hexStr.end(), hexstr::to_string((unsigned char)(ch), buf, false), (const char *)(buf) + 2);
        }
        return hexStr;
    });

    bindFunction("randString", [](sol::variadic_args args) -> std::string
    {
        // generate random string
        // for debug purpose of utf8 layout board

        int length = 0;
        std::string alphabet;

        const std::vector<sol::object> argList(args.begin(), args.end());
        switch(argList.size()){
            case 1:
                {
                    if(!argList[0].is<int>()){
                        throw fflpanic("Invalid argument: randString(length: int, [alphabet: string])");
                    }

                    length = argList[0].as<int>();
                    alphabet = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
                    break;
                }

            case 2:
                {
                    if(!(argList[0].is<int>() && argList[1].is<std::string>())){
                        throw fflpanic("Invalid argument: randString(length: int, [alphabet: string])");
                    }

                    length = argList[0].as<int>();
                    alphabet = argList[1].as<std::string>();
                    break;
                }
            default:
                {
                    throw fflpanic("Invalid argument: randString(length: int, [alphabet: string])");
                }
        }

        if(length < 0 || alphabet.empty()){
            const auto reportAlphabet = [&alphabet]() -> std::string
            {
                if(alphabet.empty()){
                    return "(empty)";
                }

                if(alphabet.length() < 5){
                    return alphabet;
                }
                return alphabet.substr(0, 3) + "...";
            }();
            throw fflpanic("Invalid argument: randString(length = {}, alphabe = \'{}\')", length, reportAlphabet);
        }

        std::string result;
        for(int i = 0; i < length; ++i){
            result.push_back(alphabet[std::rand() % alphabet.length()]);
        }
        return result;
    });

    bindFunction("validXML", [](const std::string &s)
    {
        return xmlf::validXML(s.c_str());
    });

    bindFunction("validPar", [](const std::string &s)
    {
        return xmlf::validPar(s.c_str());
    });

    bindFunction("strAny", [](sol::object obj) -> std::string
    {
        return str_any(luaf::buildLuaVar(obj));
    });

    bindFunction("strUpper", [](std::string s) -> std::string
    {
        return str_toupper(s);
    });

    bindFunction("strLower", [](std::string s) -> std::string
    {
        return str_tolower(s);
    });

    bindFunction("base64Encode", [](sol::object obj) -> std::string
    {
        return cerealf::base64_serialize(luaf::buildLuaVar(obj));
    });

    bindFunction("base64Decode", [](std::string data, sol::this_state s) -> sol::object
    {
        return luaf::buildLuaObj(sol::state_view(s), cerealf::base64_deserialize<luaf::luaVar>(data));
    });

    bindFunction("quotedLuaString", [](std::string s) -> std::string
    {
        // make follow two print identical results:
        //
        // local s = 'string_literal_xxxx'
        // print(s)
        // print(string.format([[%s]], quotedLuaString(s)))

        return luaf::quotedLuaString(s);
    });

    constexpr static unsigned char luaScript []
    {
        #embed "luamodule.lua" suffix(,)
        '\0'
    };
    m_luaState.script(to_rawcstr(luaScript));
}

sol::table LuaModule::createClassTable(const char *name, const char *base)
{
    fflassert(str_haschar(name));
    fflassert(!m_luaState[name].valid(), name);

    sol::table classTable = m_luaState.create_named_table(name);
    if(str_haschar(base)){
        const sol::object baseTable = m_luaState[base];
        fflassert(baseTable.is<sol::table>(), name, base);
        classTable[sol::metatable_key] = m_luaState.create_table_with(sol::meta_function::index, baseTable);
    }
    return classTable;
}

sol::protected_function_result LuaModule::execFile(const char *path)
{
    // load via fileptr_t (which uses _wfopen on Windows) instead of letting Lua call fopen():
    // luaL_loadfilex can't open UTF-8 paths on Windows under MinGW/UCRT when the active code page isn't UTF-8.
    auto fptr = make_fileptr(path, "rb");
    return execFile(path, read_fileptr<std::string>(fptr));
}

sol::protected_function_result LuaModule::execFile(const char *path, const std::string &code)
{
    // The "@" prefix on the chunk name tells Lua "this came from a file" so stack traces show the path as if luaL_loadfile worked.
    return m_luaState.safe_script(code, [](lua_State *, sol::protected_function_result result)
    {
        // default handler
        // do nothing and let the call site handle the errors
        return result;
    },

    "@" + std::string(path));
}

sol::protected_function_result LuaModule::execRawString(const char *s)
{
    // execString() fails when format contains lua string.format() string, like
    //
    //    execString(
    //        "function my_error(err)                             ""\n"
    //        "    error(string.format('dected error: %s', err))  ""\n"
    //        "end                                                ""\n");
    //
    // we would like to take the lua code as raw string
    // but it contains %s, execString() parses it incorrectly as format string

    // execRawString() is only used to include lua file:
    //
    //    constexpr static unsigned char luaScript []
    //    {
    //        #embed "xxx.lua" suffix(,)
    //        '\0'
    //    };
    //
    //    execRawString(to_rawcstr(luaScript));
    //
    // in xxx.lua there can be string.format() calls and execRawString() won't parse it

    return m_luaState.safe_script(s, [](lua_State *, sol::protected_function_result result)
    {
        // default handler
        // do nothing and let the call site handle the errors
        return result;
    });
}

bool LuaModule::pfrCheck(const sol::protected_function_result &pfr, const std::function<void(const std::string &)> &errDrainFunc)
{
    if(pfr.valid()){
        return true;
    }

    const sol::error err = pfr;
    std::stringstream errStream(err.what());

    std::string errStr;
    while(std::getline(errStream, errStr, '\n')){
        if(errDrainFunc){
            errDrainFunc(errStr);
        }
        else{
            addLogString(Log::LOGTYPEV_WARNING, errStr.c_str());
        }
    }
    return false;
}

uint32_t LuaModule::mapIDFromLuaObj(const sol::object &obj)
{
    if(obj.is<std::string>()) return DBCOM_MAPID(obj.as<std::string>().c_str());
    if(obj.is<lua_Integer>()) return to_u32(obj.as<lua_Integer>());
    throw fflvalue(luaf::luaObjTypeString(obj), obj);
}
