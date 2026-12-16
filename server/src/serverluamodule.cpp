#include <tuple>
#include <string>
#include <algorithm>
#include "uidf.hpp"
#include "strf.hpp"
#include "mathf.hpp"
#include "scriptfs.hpp"
#include "dbpod.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "mapbindb.hpp"
#include "actorpool.hpp"
#include "server.hpp"
#include "serverargparser.hpp"
#include "serverluamodule.hpp"
#include "serverobject.hpp"
#include "serverconfig.hpp"

extern DBPod *g_dbPod;
extern MapBinDB *g_mapBinDB;
extern ActorPool *g_actorPool;
extern Server *g_server;
extern ServerArgParser *g_serverArgParser;
extern ServerConfigHolder *g_serverConfigHolder;

ServerLuaModule::ServerLuaModule()
    : LuaModule()
{
    pfrCheck(execString(
            R"###( g_serverArgParser = rotable({    )###"
            R"###(     disableMapScript    = %s,    )###"
            R"###(     disablePetSpawn     = %s,    )###"
            R"###(     disableGuardSpawn   = %s,    )###"
            R"###(     disableMonsterSpawn = %s,    )###"
            R"###(     disableNPCSpawn     = %s,    )###"
            R"###( })                               )###",

            to_boolcstr(g_serverArgParser->sharedConfig().disableMapScript   ),
            to_boolcstr(g_serverArgParser->sharedConfig().disablePetSpawn    ),
            to_boolcstr(g_serverArgParser->sharedConfig().disableGuardSpawn  ),
            to_boolcstr(g_serverArgParser->sharedConfig().disableMonsterSpawn),
            to_boolcstr(g_serverArgParser->sharedConfig().disableNPCSpawn    )));

    // require() reads a module through scriptfs, on Android the scripts are assets inside the APK and Lua's own searcher only finds files
    // a.b.c is <script path>/a/b/c.lua, loaded with the chunk name "@<path>" so errors show the path
    bindFunction("_RSVD_NAME_readScriptModule", [scriptPath = []() -> std::string
    {
        if(const auto cfgScriptPath = g_serverArgParser->slave ? std::string{} : g_serverConfigHolder->get().scriptPath; cfgScriptPath.empty()){
            return "script";
        }
        else{
            return cfgScriptPath;
        }
    }()](std::string moduleName) -> std::tuple<sol::optional<std::string>, std::string>
    {
        std::ranges::replace(moduleName, '.', '/');
        auto path = str_printf("%s/%s.lua", scriptPath.c_str(), moduleName.c_str());

        if(scriptfs::hasFile(path.c_str())){
            return {scriptfs::readFile(path.c_str()), std::move(path)};
        }
        return {sol::nullopt, std::move(path)};
    });

    pfrCheck(execRawString(R"###(
        table.insert(package.searchers, 2, function(name)
            local code, path = _RSVD_NAME_readScriptModule(name)
            if code == nil then
                return string.format("\n\tno script file '%s'", path)
            end

            local chunk, err = load(code, '@' .. path)
            if chunk == nil then
                error(string.format("error loading module '%s' from '%s':\n\t%s", name, path, err))
            end
            return chunk, path
        end)
    )###"));

    // wall clock when the server came up, std::time() seconds since the epoch
    //
    // this is the origin of the in-game day, and it is only useful for logging or for turning
    // a game time back into a real one — the clock itself runs off uptime() so that adjusting
    // the system clock can not move day and night around
    bindFunction("launchTime", []() -> int64_t
    {
        return to_i64(g_server->launchTime());
    });

    // seconds the server has been up, monotonic
    bindFunction("uptime", []() -> int64_t
    {
        return to_i64(g_server->uptime());
    });

    bindFunction("uidAlive", [](uint64_t uid)
    {
        return g_actorPool->checkUIDValid(uid);
    });

    bindFunction("getServiceCoreUID", []() -> uint64_t
    {
        return uidf::getServiceCoreUID();
    });

    bindFunction("randMapGLoc", [](std::string mapName)
    {
        const auto fnGetRandGLoc = [](const auto dataCPtr) -> std::array<int, 2>
        {
            while(true){
                const int x = mathf::rand() % dataCPtr->w();
                const int y = mathf::rand() % dataCPtr->h();

                if(dataCPtr->validC(x, y) && dataCPtr->cell(x, y).land.canThrough()){
                    return {x, y};
                }
            }
            throw fflreach();
        };

        if(const auto mapID = DBCOM_MAPID(mapName.c_str())){
            if(const auto dataCPtr = g_mapBinDB->retrieve(mapID)){
                return sol::as_returns(fnGetRandGLoc(dataCPtr));
            }
            else{
                throw fflpanic("map {} has no valid mir2x data", to_cstr(mapName));
            }
        }
        else{
            throw fflpanic("invalid map name: {}", to_cstr(mapName));
        }
    });

    bindFunction("validMapGLoc", [](sol::object mapVar, int x, int y) -> bool
    {
        return ServerObject::validMapGLoc(mapIDFromLuaObj(mapVar), x, y);
    });

    bindFunction("hasDatabase", [](std::string dbName) -> bool
    {
        fflassert(!dbName.empty());
        return g_dbPod->createQuery(u8R"###(select name from sqlite_master where type='table' and name='%s')###", to_cstr(dbName)).executeStep();
    });

    bindFunction("dbExecString", [](std::string cmd)
    {
        fflassert(!cmd.empty());
        g_dbPod->exec("%s", to_cstr(cmd));
    });

    bindFunction("dbQueryString", [](std::string query, sol::this_state s)
    {
        fflassert(!query.empty());
        auto queryStatement = g_dbPod->createQuery(to_cstr(query));

        sol::state_view sv(s);
        sol::table queryResult(sv.lua_state(), sol::create);

        lua_Integer rowIndex = 1;
        while(queryStatement.executeStep()){
            sol::table rowResult(sv.lua_state(), sol::create);
            size_t columnCount = 0;
            for(int i = 0; i < queryStatement.getColumnCount(); ++i){
                switch(const auto column = queryStatement.getColumn(i); column.getType()){
                    case SQLITE_INTEGER:
                        {
                            rowResult[column.getName()] = column.getInt();
                            ++columnCount;
                            break;
                        }
                    case SQLITE_FLOAT:
                        {
                            rowResult[column.getName()] = column.getDouble();
                            ++columnCount;
                            break;
                        }
                    case SQLITE_TEXT:
                        {
                            rowResult[column.getName()] = column.getText();
                            ++columnCount;
                            break;
                        }
                    default:
                        {
                            throw fflpanic("column type not supported: {}", column.getType());
                        }
                }
            }

            if(columnCount != to_uz(queryStatement.getColumnCount())){
                throw fflpanic("failed to parse query result row: missing column");
            }
            queryResult[rowIndex++] = rowResult;
        }
        return queryResult;
    });

    constexpr static unsigned char luaScript []
    {
        #embed "serverluamodule.lua" suffix(,)
        '\0'
    };
    pfrCheck(execRawString(to_rawcstr(luaScript)));
}

void ServerLuaModule::addLogString(int logType, const char *logInfo)
{
    // any time if you call addLog() or addLogString() in lua module
    // this will get printed in the server GUI console

    switch(logType){
        case 0 : g_server->addLog(LOGTYPE_INFO   , "%s", to_cstr(logInfo)); return;
        case 1 : g_server->addLog(LOGTYPE_WARNING, "%s", to_cstr(logInfo)); return;
        default: g_server->addLog(LOGTYPE_FATAL  , "%s", to_cstr(logInfo)); return;
    }
}
