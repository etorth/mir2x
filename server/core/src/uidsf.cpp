#include "uidf.hpp"
#include "mathf.hpp"
#include "uidsf.hpp"
#include "fflerror.hpp"
#include "actorpool.hpp"
#include "serverargparser.hpp"
#include "server.hpp"

extern std::unique_ptr<Server> g_server;

size_t uidsf::peerCount()
{
    return g_server->actorPool->peerCount();
}

size_t uidsf::peerIndex()
{
    return g_server->actorPool->peerIndex();
}

size_t uidsf::pickPeerIndex(int uidType, std::optional<size_t> seedOpt)
{
    switch(uidType){
        case UID_MAP:
            {
                const size_t peerCount = uidsf::peerCount();
                const size_t seed = seedOpt.value_or(mathf::rand());

                if(peerCount > 0){
                    if(g_server->argParser->sharedConfig().lightMasterServer){
                        return (seed % peerCount) + 1;
                    }
                    else{
                        return seed % (peerCount + 1);
                    }
                }
                else{
                    return 0;
                }
            }
        default:
            {
                throw fflpanic("invalid uid type {}", uidType);
            }
    }
}

bool uidsf::isLocalUID(uint64_t uid)
{
    return uidf::peerIndex(uid) == uidsf::peerIndex();
}

uint64_t uidsf::getBaseMapUID(uint32_t mapID)
{
    return uidf::getBaseMapUID(mapID, uidsf::pickPeerIndex(UID_MAP, mapID));
}

uint64_t uidsf::buildMapUID(uint32_t mapID)
{
    return uidf::buildMapUID(mapID, uidsf::pickPeerIndex(UID_MAP)); // randomized peer index
}

uint64_t uidsf::getPeerCoreUID()
{
    return uidf::getPeerCoreUID(uidsf::peerIndex());
}
