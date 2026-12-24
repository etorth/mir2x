#include <string>
#include <ranges>
#include <type_traits>

#include "uidf.hpp"
#include "uidsf.hpp"
#include "dbcomid.hpp"
#include "player.hpp"
#include "actorpod.hpp"
#include "server.hpp"
#include "servicecore.hpp"
#include "mapbindb.hpp"
#include "deliverydb.hpp"
#include "actorpool.hpp"

extern std::unique_ptr<Server> g_server;

// ServiceCore accepts net packages from *many* sessions and based on it to create
// the player object for a one to one map
//
// So servicecore <-> session is 1 to N, means we have to put put pointer of session
// in the net package otherwise we can't find the session even we have session's
// address, session is a sync-driver, even we have it's address we can't find it
//
corof::awaitable<> ServiceCore::on_AM_RECVPACKAGE(const ActorMsgPack &mpk)
{
    /* const */ auto amRP = mpk.conv<AMRecvPackage>();
    co_await operateNet(amRP.channID, amRP.package.type, amRP.package.buf(), amRP.package.size, amRP.package.resp);
    freeActorDataPackage(&(amRP.package));
}

corof::awaitable<> ServiceCore::on_AM_REGISTERQUEST(const ActorMsgPack &mpk)
{
    const auto sdRQ = mpk.deserialize<SDRegisterQuest>();
    m_questList[mpk.from()] = sdRQ;
    return {};
}

corof::awaitable<> ServiceCore::on_AM_GRANTITEMLIST(const ActorMsgPack &mpk)
{
    auto sdGIL = mpk.deserialize<SDGrantItemList>();
    fflassert(uidf::isPlayer(sdGIL.playerUID), sdGIL.playerUID);
    fflassert(std::ranges::all_of(sdGIL.itemList, [](const auto &item) -> bool { return item; }), sdGIL.itemList);

    switch(const auto rmpk = co_await m_actorPod->send(sdGIL.playerUID, {AM_GRANTITEMLIST, cerealf::serialize(sdGIL)}); rmpk.type()){
        case AM_OK:
            {
                co_return;
            }
        case AM_FALSE:
        case AM_BADACTORPOD:
            {
                break;
            }
        default:
            {
                throw fflvalue(rmpk.str());
            }
    }

    auto delivery = dbCreateDelivery(uidf::getPlayerDBID(sdGIL.playerUID), std::move(sdGIL.itemList));
    forwardNetPackage(sdGIL.playerUID, SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        std::move(delivery.message),
    }));
}

corof::awaitable<> ServiceCore::on_AM_QUERYMAPLIST(const ActorMsgPack &rstMPK)
{
    AMMapList amML;
    std::memset(&amML, 0, sizeof(amML));

    size_t nIndex = 0;
    for(const auto mapUID: m_mapList){
        if(nIndex < std::extent_v<decltype(amML.MapList)>){
            amML.MapList[nIndex++] = uidf::getMapID(mapUID);
        }
        else{
            throw fflpanic("Need larger map list size in AMMapList");
        }
    }

    m_actorPod->post(rstMPK.fromAddr(), {AM_MAPLIST, amML});
    return {};
}

corof::awaitable<> ServiceCore::on_AM_LOADMAP(const ActorMsgPack &mpk)
{
    const auto amLM = mpk.conv<AMLoadMap>();
    if(const auto [loaded, newLoad] = co_await requestLoadMap(amLM); loaded){
        AMLoadMapOK amLMOK;
        std::memset(&amLMOK, 0, sizeof(amLMOK));

        amLMOK.newLoad = newLoad;
        m_actorPod->post(mpk.fromAddr(), {AM_LOADMAPOK, amLMOK});
    }
    else{
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
    }
}

corof::awaitable<> ServiceCore::on_AM_CLOSEMAP(const ActorMsgPack &mpk)
{
    // servicecore can close all maps
    // but it only close instance map through actor message
    // it closes base maps internally after all players are kicked offline on exiting

    const auto amCM = mpk.conv<AMCloseMap>();
    fflassert(uidf::isInstanceMap(amCM.mapUID), uidf::getUIDString(amCM.mapUID));

    if(const auto [closed, hasMap] = co_await requestCloseMap(amCM); closed){
        AMCloseMapOK amCMOK;
        std::memset(&amCMOK, 0, sizeof(amCMOK));

        amCMOK.hasMap = hasMap;
        m_actorPod->post(mpk.fromAddr(), {AM_CLOSEMAPOK, amCMOK});
    }
    else{
        AMCloseMapError amCME;
        std::memset(&amCME, 0, sizeof(amCME));

        amCME.hasMap = hasMap;
        m_actorPod->post(mpk.fromAddr(), {AM_CLOSEMAPERROR, amCME});
    }
}

corof::awaitable<> ServiceCore::on_AM_QUERYCOCOUNT(const ActorMsgPack &mpk)
{
    const auto amQCOC = mpk.conv<AMQueryCOCount>();
    const auto checkCount = [&amQCOC, this]()
    {
        if(amQCOC.mapUID){
            if(m_mapList.contains(amQCOC.mapUID)){
                return 1;
            }
            else{
                return 0;
            }
        }
        return -1;
    }();

    switch(checkCount){
        case 0:
            {
                m_actorPod->post(mpk.fromAddr(), AM_ERROR);
                co_return;
            }
        case 1:
            {
                switch(const auto rmpk = co_await m_actorPod->send(amQCOC.mapUID, {AM_QUERYCOCOUNT, amQCOC}); rmpk.type()){
                    case AM_COCOUNT:
                        {
                            m_actorPod->post(mpk.fromAddr(), {AM_COCOUNT, rmpk.data(), rmpk.size()});
                            co_return;
                        }
                    case AM_ERROR:
                    default:
                        {
                            m_actorPod->post(mpk.fromAddr(), AM_ERROR);
                            co_return;
                        }
                }
            }
        default:
            {
                size_t coCount = 0;
                for(const auto mapUID: m_mapList){
                    switch(const auto rmpk = co_await m_actorPod->send(mapUID, {AM_QUERYCOCOUNT, amQCOC}); rmpk.type()){
                        case AM_COCOUNT:
                            {
                                const auto amCOC = rmpk.conv<AMCOCount>();
                                coCount += amCOC.Count;
                                break;
                            }
                        case AM_ERROR:
                        default:
                            {
                                m_actorPod->post(mpk.fromAddr(), AM_ERROR);
                                co_return;
                            }
                    }
                }

                AMCOCount amCOC;
                std::memset(&amCOC, 0, sizeof(amCOC));

                amCOC.Count = coCount;
                m_actorPod->post(mpk.fromAddr(), {AM_COCOUNT, amCOC});
                break;
            }
    }
}

corof::awaitable<> ServiceCore::on_AM_MODIFYQUESTTRIGGERTYPE(const ActorMsgPack &mpk)
{
    const auto amMQTT = mpk.conv<AMModifyQuestTriggerType>();

    fflassert(amMQTT.type >= SYS_ON_BEGIN, amMQTT.type);
    fflassert(amMQTT.type <  SYS_ON_END  , amMQTT.type);

    if(amMQTT.enable){
        m_questTriggerList[amMQTT.type].insert(mpk.from());
    }
    else{
        m_questTriggerList[amMQTT.type].erase(mpk.from());
    }

    // give an response
    // helps quest side to confirm that enable/disable is done
    m_actorPod->post(mpk.fromAddr(), AM_OK);
    return {};
}

corof::awaitable<> ServiceCore::on_AM_QUERYQUESTTRIGGERLIST(const ActorMsgPack &mpk)
{
    const auto amQQTL = mpk.conv<AMQueryQuestTriggerList>();

    fflassert(amQQTL.type >= SYS_ON_BEGIN, amQQTL.type);
    fflassert(amQQTL.type <  SYS_ON_END  , amQQTL.type);

    std::vector<uint64_t> uidList;
    if(const auto p = m_questTriggerList.find(amQQTL.type); p != m_questTriggerList.end()){
        uidList.assign(p->second.begin(), p->second.end());
    }

    m_actorPod->post(mpk.fromAddr(), {AM_OK, cerealf::serialize(uidList)});
    return {};
}

corof::awaitable<> ServiceCore::on_AM_QUERYQUESTUID(const ActorMsgPack &mpk)
{
    const auto sdQQUID = mpk.deserialize<SDQueryQuestUID>();

    uint64_t questUID = 0;
    for(const auto &[uid, sdRQ]: m_questList){
        if(sdQQUID.name == sdRQ.name){
            questUID = uid;
            break;
        }
    }

    AMUID amUID;
    std::memset(&amUID, 0, sizeof(amUID));

    amUID.uid = questUID;
    m_actorPod->post(mpk.fromAddr(), {AM_UID, amUID});
    return {};
}

corof::awaitable<> ServiceCore::on_AM_QUERYQUESTUIDLIST(const ActorMsgPack &mpk)
{
    SDUIDList uidList;
    uidList.reserve(m_questList.size());

    for(const auto &[uid, sdRQ]: m_questList){
        uidList.push_back(uid);
    }

    m_actorPod->post(mpk.fromAddr(), {AM_UIDLIST, cerealf::serialize(uidList)});
    return {};
}

corof::awaitable<> ServiceCore::on_AM_PLAYERBROADCAST(const ActorMsgPack &mpk)
{
    const auto amPB = mpk.conv<AMPlayerBroadcast>();
    for(const auto &[channID, session]: m_sessionList){
        if(session.dbid){
            m_actorPod->post(uidf::getPlayerUID(session.dbid), {AM_PLAYERBROADCAST, amPB});
        }
    }
    return {};
}

corof::awaitable<> ServiceCore::on_AM_PLAYERLOGOUT(const ActorMsgPack &mpk)
{
    const auto amPL = mpk.conv<AMPlayerLogout>();
    fflassert(uidf::isPlayer(amPL.uid), uidf::getUIDString(amPL.uid));

    // player actor has been detached, but mailbox may not be erased yet
    // need to wait until it's gone, otherwise CM_ONLINE fails to add the same player UID again

    while(g_server->actorPool->checkUIDExist(amPL.uid)){
        co_await asyncWait(10);
    }

    // channel may be closed during waiting, then AM_BADCHANNEL already erased the entry
    if(auto p = m_sessionList.find(amPL.channID); (p != m_sessionList.end()) && (p->second.dbid == uidf::getPlayerDBID(amPL.uid))){
        p->second.dbid = 0;
        m_actorPod->postNet(amPL.channID, SM_LOGOUTOK, nullptr, 0, 0);
    }
}

corof::awaitable<> ServiceCore::on_AM_PLAYERHOSTED(const ActorMsgPack &mpk)
{
    const auto amPH = mpk.conv<AMPlayerHosted>();
    fflassert(uidf::isPlayer(amPH.uid), uidf::getUIDString(amPH.uid));

    // player actor stays on map, client goes back to character selection
    // no need to wait, the same client or another one can login and rebind the actor

    if(auto p = m_sessionList.find(amPH.channID); (p != m_sessionList.end()) && (p->second.dbid == uidf::getPlayerDBID(amPH.uid))){
        p->second.dbid = 0;
        m_actorPod->postNet(amPH.channID, SM_LOGOUTOK, nullptr, 0, 0);
    }
    return {};
}

corof::awaitable<> ServiceCore::on_AM_BADCHANNEL(const ActorMsgPack &mpk)
{
    const auto amBC = mpk.conv<AMBadChannel>();
    m_sessionList.erase(amBC.channID);
    return {};
}

corof::awaitable<> ServiceCore::on_AM_STOPSERVER(const ActorMsgPack &)
{
    // from Server::requestStop(), removes the game world on every peer in the order of StopPhaseType
    // the pool can't stop here: the main thread stops it after notifyGameStopped(), joining workers on a worker deadlocks
    if(m_stopping){
        co_return;
    }

    m_stopping = true;
    co_await waitActivated();

    g_server->addLog(LOGTYPE_INFO, "Server is stopping, %zu clients logged in", m_sessionList.size());
    for(const auto &[channID, session]: m_sessionList){
        m_actorPod->postNet(channID, SM_SERVERSTOPPING, nullptr, 0, 0);
    }

    // give clients time to show the notice before their players log out and the connections close
    if(!m_sessionList.empty()){
        co_await asyncWait(1000);
    }

    for(int phase = STOPPHASE_BEGIN; phase < STOPPHASE_DONE; ++phase){
        // each round posts AM_STOPPHASE again, to the actors created since the last round too
        // the phase is done when every peer has no actor of the phase left, deleted, not only deactivated
        const uint64_t timeout = (phase == STOPPHASE_PLY) ? 30000 : 10000;
        const hres_timer timer;

        while(true){
            size_t remain = runStopPhase(phase);
            for(size_t peerIndex = 1; peerIndex <= g_server->actorPool->peerCount(); ++peerIndex){
                AMStopPhase amSP;
                std::memset(&amSP, 0, sizeof(amSP));

                amSP.phase = phase;
                switch(const auto rmpk = co_await m_actorPod->send(uidf::getPeerCoreUID(peerIndex), {AM_STOPPHASE, amSP}); rmpk.type()){
                    case AM_STOPPHASECOUNT:
                        {
                            remain += rmpk.conv<AMStopPhaseCount>().count;
                            break;
                        }
                    default:
                        {
                            g_server->addLog(LOGTYPE_WARNING, "Peer %zu failed in stop phase %s: %s", peerIndex, stopPhaseName(phase), mpkName(rmpk.type()));
                            break;
                        }
                }
            }

            if(remain == 0){
                break;
            }

            if(timer.diff_msec() > timeout){
                g_server->addLog(LOGTYPE_WARNING, "Stop phase %s timed out, %zu actors left, stopping the pool deletes them", stopPhaseName(phase), remain);
                break;
            }
            co_await asyncWait(200);
        }
        g_server->addLog(LOGTYPE_INFO, "Stop phase %s done in %llu ms", stopPhaseName(phase), to_llu(timer.diff_msec()));
    }

    for(size_t peerIndex = 1; peerIndex <= g_server->actorPool->peerCount(); ++peerIndex){
        AMStopPhase amSP;
        std::memset(&amSP, 0, sizeof(amSP));

        amSP.phase = STOPPHASE_DONE;
        m_actorPod->post(uidf::getPeerCoreUID(peerIndex), {AM_STOPPHASE, amSP});
    }
    g_server->notifyGameStopped();
}
