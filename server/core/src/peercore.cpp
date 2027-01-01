#include <string>
#include <cstring>
#include "uidf.hpp"
#include "uidsf.hpp"
#include "quest.hpp"
#include "player.hpp"
#include "totype.hpp"
#include "filesys.hpp"
#include "rotatecoord.hpp"
#include "actorpod.hpp"
#include "actorpool.hpp"
#include "mapbindb.hpp"
#include "serdesmsg.hpp"
#include "server.hpp"
#include "servicecore.hpp"
#include "npchar.hpp"
#include "serverargparser.hpp"

extern std::unique_ptr<Server> g_server;

PeerCore::PeerCore()
    : ServerObject(uidsf::getPeerCoreUID())
{}

std::pair<bool, bool> PeerCore::loadMap(uint64_t mapUID)
{
    if(!g_server->mapBinDB->retrieve(uidf::getMapID(mapUID))){
        return {false, false};
    }

    if(m_mapList.contains(mapUID)){
        return {true, false};
    }

    if(g_server->gameFrozen()){
        return {false, false};
    }

    auto mapPtr = new ServerMap(mapUID);
    mapPtr->activate();

    m_mapList.insert(mapUID);
    return {true, true};
}

size_t PeerCore::runStopPhase(int phase)
{
    const auto uidTypeList = [phase]() -> std::vector<int>
    {
        switch(phase){
            case STOPPHASE_PLY: return {UID_PLY};
            case STOPPHASE_MON: return {UID_MON};
            case STOPPHASE_NPC: return {UID_NPC};
            case STOPPHASE_QST: return {UID_QST, UID_SLO};
            case STOPPHASE_MAP: return {UID_MAP};
            default           : throw fflvalue(phase);
        }
    };

    if(phase == STOPPHASE_FREEZE){
        g_server->freezeGame();
        return 0;
    }

    size_t count = 0;
    for(const auto uidType: uidTypeList()){
        // count detached actors too
        // a phase is done when its actors are deleted
        if(const auto typeCount = g_server->actorPool->countActors(uidType, false); typeCount > 0){
            count += typeCount;

            // post again each round, catches the actors created during the phase
            // posting to an actor deactivated after collecting the list fails silently

            AMStopPhase amSP;
            std::memset(&amSP, 0, sizeof(amSP));

            amSP.phase = phase;
            for(const auto uid: g_server->actorPool->getUIDList(uidType, true)){
                m_actorPod->post(uid, {AM_STOPPHASE, amSP});
            }
        }
    }
    return count;
}

corof::awaitable<> PeerCore::onStopPhase(const ActorMsgPack &mpk)
{
    // a slave's PeerCore, from ServiceCore
    const auto amSP = mpk.conv<AMStopPhase>();
    fflassert(uidf::isServiceCore(mpk.from()));

    if(amSP.phase == STOPPHASE_DONE){
        g_server->notifyGameStopped();
        return {};
    }

    AMStopPhaseCount amSPC;
    std::memset(&amSPC, 0, sizeof(amSPC));

    amSPC.count = runStopPhase(amSP.phase);
    m_actorPod->post(mpk.fromAddr(), {AM_STOPPHASECOUNT, amSPC});
    return {};
}

corof::awaitable<> PeerCore::onActorMsg(const ActorMsgPack &mpk)
{
    switch(mpk.type()){
        case AM_BADACTORPOD:
            {
                return {};
            }
        case AM_PEERCONFIG:
            {
                return on_AM_PEERCONFIG(mpk);
            }
        case AM_LOADMAP:
            {
                return on_AM_LOADMAP(mpk);
            }
        case AM_CLOSEMAP:
            {
                return on_AM_CLOSEMAP(mpk);
            }
        default:
            {
                throw fflvalue(mpkName(mpk.type()));
            }
    }
}
