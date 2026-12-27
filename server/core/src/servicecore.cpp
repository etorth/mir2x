#include <string>
#include <cstring>
#include "uidf.hpp"
#include "uidsf.hpp"
#include "quest.hpp"
#include "player.hpp"
#include "totype.hpp"
#include "scriptfs.hpp"
#include "actorpod.hpp"
#include "mapbindb.hpp"
#include "serdesmsg.hpp"
#include "server.hpp"
#include "servicecore.hpp"
#include "serverargparser.hpp"
#include "serverconfig.hpp"

extern std::unique_ptr<Server> g_server;

ServiceCore::ServiceCore()
    : PeerCore()
{}

corof::awaitable<> ServiceCore::onActorMsg(const ActorMsgPack &mpk)
{
    switch(mpk.type()){
        case AM_BADACTORPOD:
            {
                return {};
            }
        case AM_BADCHANNEL:
            {
                return on_AM_BADCHANNEL(mpk);
            }
        case AM_REGISTERQUEST:
            {
                return on_AM_REGISTERQUEST(mpk);
            }
        case AM_RECVPACKAGE:
            {
                return on_AM_RECVPACKAGE(mpk);
            }
        case AM_QUERYMAPLIST:
            {
                return on_AM_QUERYMAPLIST(mpk);
            }
        case AM_QUERYCOCOUNT:
            {
                return on_AM_QUERYCOCOUNT(mpk);
            }
        case AM_LOADMAP:
            {
                return on_AM_LOADMAP(mpk);
            }
        case AM_CLOSEMAP:
            {
                return on_AM_CLOSEMAP(mpk);
            }
        case AM_MODIFYQUESTTRIGGERTYPE:
            {
                return on_AM_MODIFYQUESTTRIGGERTYPE(mpk);
            }
        case AM_QUERYQUESTTRIGGERLIST:
            {
                return on_AM_QUERYQUESTTRIGGERLIST(mpk);
            }
        case AM_QUERYQUESTUID:
            {
                return on_AM_QUERYQUESTUID(mpk);
            }
        case AM_QUERYQUESTUIDLIST:
            {
                return on_AM_QUERYQUESTUIDLIST(mpk);
            }
        case AM_PLAYERBROADCAST:
            {
                return on_AM_PLAYERBROADCAST(mpk);
            }
        case AM_PLAYERLOGOUT:
            {
                return on_AM_PLAYERLOGOUT(mpk);
            }
        case AM_PLAYERHOSTED:
            {
                return on_AM_PLAYERHOSTED(mpk);
            }
        case AM_GRANTITEMLIST:
            {
                return on_AM_GRANTITEMLIST(mpk);
            }
        case AM_STOPSERVER:
            {
                return on_AM_STOPSERVER(mpk);
            }
        default:
            {
                throw fflvalue(mpk.str());
            }
    }
}

corof::awaitable<> ServiceCore::operateNet(uint32_t channID, uint8_t cmType, const uint8_t *buf, size_t bufSize, uint64_t respID)
{
    switch(cmType){
        case CM_LOGIN:
            {
                return net_CM_LOGIN(channID, cmType, buf, bufSize, respID);
            }
        case CM_ONLINE:
            {
                return net_CM_ONLINE(channID, cmType, buf, bufSize, respID);
            }
        case CM_QUERYCHAR:
            {
                return net_CM_QUERYCHAR(channID, cmType, buf, bufSize, respID);
            }
        case CM_CREATECHAR:
            {
                return net_CM_CREATECHAR(channID, cmType, buf, bufSize, respID);
            }
        case CM_DELETECHAR:
            {
                return net_CM_DELETECHAR(channID, cmType, buf, bufSize, respID);
            }
        case CM_CREATEACCOUNT:
            {
                return net_CM_CREATEACCOUNT(channID, cmType, buf, bufSize, respID);
            }
        case CM_CHANGEPASSWORD:
            {
                return net_CM_CHANGEPASSWORD(channID, cmType, buf, bufSize, respID);
            }
        default:
            {
                // after soft logout the channel is unbound from player
                // in-flight gameplay packets sent before client received SM_LOGOUTOK are forwarded here

                if(findSession(channID).has_value()){
                    return {};
                }
                throw fflvalue(ClientMsg(cmType).name());
            }
    }
}

corof::awaitable<> ServiceCore::onActivate()
{
    co_await ServerObject::onActivate();
    m_addCO = std::make_unique<EnableAddCO>(m_actorPod);

    std::set<uint64_t> loadedMapList;
    for(uint32_t mapID = 1; mapID < DBCOM_MAPENDID(); ++mapID){
        if(g_server->argParser->masterConfig().preloadMapCheck(mapID)){
            const uint64_t mapUID = uidsf::getBaseMapUID(mapID);
            AMLoadMap amLM;
            std::memset(&amLM, 0, sizeof(amLM));

            amLM.mapUID = mapUID;
            amLM.waitActivated = false;

            if(const auto [loaded, _] = co_await requestLoadMap(amLM); loaded){
                loadedMapList.insert(mapUID);
                g_server->addLog(LOGTYPE_INFO, "Preload %s successfully", to_cstr(DBCOM_MAPRECORD(mapID).name));
            }
            else{
                throw fflpanic("failed to load map {}", to_cstr(DBCOM_MAPRECORD(mapID).name));
            }
        }
    }

    for(const auto mapUID: loadedMapList){
        switch(const auto mpk = co_await m_actorPod->send(mapUID, AM_WAITACTIVATED); mpk.type()){
            case AM_WAITACTIVATEDOK:
                {
                    break;
                }
            default:
                {
                    throw fflpanic("activation failed: {}", to_cstr(uidf::getUIDString(mapUID)));
                }
        }
    }

    if(!g_server->argParser->masterConfig().disableQuestScript){
        const auto cfgScriptPath = g_server->configHolder->get().scriptPath;
        const auto scriptPath = cfgScriptPath.empty() ? std::string("script/quest") : (cfgScriptPath + "/quest");
        const auto questFileNameRegex = []() -> std::string
        {
            if(g_server->argParser->masterConfig().loadSingleQuest.empty()){
                return R"#(.*\.lua)#";
            }
            else{
                return g_server->argParser->masterConfig().loadSingleQuest + R"#(\.lua)#";
            }
        }();

        for(uint32_t questID = 1; const auto &fileName: scriptfs::getFileList(scriptPath.c_str(), questFileNameRegex.c_str())){
            if(auto questPtr = new Quest(SDInitQuest
            {
                .questID = questID++,
                .scriptName = scriptPath + "/" + fileName,
            })){
                questPtr->activate();
            }
        }
    }
}

corof::awaitable<std::pair<bool, bool>> ServiceCore::requestLoadMap(const AMLoadMap &amLM)
{
    std::pair<bool, bool> result
    {
        false,  //  loaded
        false,  // newLoad
    };

#define result_WAIT_MAP_ACTIVATED() \
    if(result.first && amLM.waitActivated){ \
        if(const auto mpk = co_await m_actorPod->send(amLM.mapUID, AM_WAITACTIVATED); mpk.type() != AM_WAITACTIVATEDOK){ \
            result.first = false; \
        } \
    } \

    if(m_mapList.contains(amLM.mapUID)){
        result.first  = true;
        result.second = false;

        result_WAIT_MAP_ACTIVATED();
        co_return result;
    }

    if(uidsf::isLocalUID(amLM.mapUID)){
        result = loadMap(amLM.mapUID);
        result_WAIT_MAP_ACTIVATED();
        co_return result;
    }

    if(auto p = m_loadMapPendingOps.find(amLM.mapUID); p != m_loadMapPendingOps.end()){
        result = co_await RegisterLoadMapOpAwaiter
        {
            .core = this,
            .mapUID = amLM.mapUID,
        };

        result_WAIT_MAP_ACTIVATED();
        co_return result;
    }

#undef result_WAIT_MAP_ACTIVATED

    m_loadMapPendingOps.try_emplace(amLM.mapUID);
    const auto loadMapSg = stdf::guard([this, mapUID = amLM.mapUID]()
    {
        for(auto &h: m_loadMapPendingOps.extract(mapUID).mapped()){
            h.resume();
        }
    });

    const auto mpk = co_await m_actorPod->send(uidf::getPeerCoreUID(uidf::peerIndex(amLM.mapUID)), {AM_LOADMAP, amLM});
    const bool loaded = (mpk.type() == AM_LOADMAPOK);

    if(loaded){
        m_mapList.insert(amLM.mapUID);
    }

    result.first  = loaded;
    result.second = loaded ? true : false;

    co_return result;
}

corof::awaitable<std::pair<bool, bool>> ServiceCore::requestCloseMap(const AMCloseMap &amCM)
{
    fflassert(uidf::isMap(amCM.mapUID)); // not require base maps
    if(!m_mapList.contains(amCM.mapUID)){
        co_return {true, false};
    }

    if(m_closeMapPendingOps.contains(amCM.mapUID)){
        co_return co_await RegisterCloseMapOpAwaiter
        {
            .core = this,
            .mapUID = amCM.mapUID,
        };
    }

    m_closeMapPendingOps.try_emplace(amCM.mapUID);
    const auto closeMapSg = stdf::guard([this, mapUID = amCM.mapUID]()
    {
        for(auto &h: m_closeMapPendingOps.extract(mapUID).mapped()){
            h.resume();
        }
    });

    // now map must exist
    // no matter in servicecore or in peercore

    if(uidsf::isLocalUID(amCM.mapUID)){
        switch(const auto rmpk = co_await m_actorPod->send(amCM.mapUID, {AM_CLOSEMAP, amCM}); rmpk.type()){
            case AM_CLOSEMAPOK:
                {
                    m_mapList.erase(amCM.mapUID);
                    co_return {true, true};
                }
            default:
                {
                    co_return {false, true};
                }
        }
    }

    switch(const auto rmpk = co_await m_actorPod->send(uidf::getPeerCoreUID(uidf::peerIndex(amCM.mapUID)), {AM_CLOSEMAP, amCM}); rmpk.type()){
        case AM_CLOSEMAPOK:
            {
                m_mapList.erase(amCM.mapUID);
                co_return {true, true}; // peercore must have this mapUID
            }
        default:
            {
                co_return {false, true};
            }
    }
}

std::optional<ServiceCore::LoginSession> ServiceCore::findSession(uint32_t channID) const
{
    fflassert(channID);
    if(auto p = m_sessionList.find(channID); p != m_sessionList.end()){
        fflassert(!p->second.account.empty());
        return p->second;
    }
    return {};
}
