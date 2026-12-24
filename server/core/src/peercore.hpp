#pragma once
#include <string>
#include <utility>
#include <unordered_set>
#include <unordered_map>
#include "serdesmsg.hpp"
#include "enableaddco.hpp"
#include "serverobject.hpp"

class PeerCore: public ServerObject
{
    protected:
        std::unique_ptr<EnableAddCO> m_addCO;

    protected:
        std::unordered_set<uint64_t> m_mapList;

    public:
        PeerCore();
        ~PeerCore() = default;

    protected:
        void beforeActivate() override
        {
            ServerObject::beforeActivate();
            m_addCO = std::make_unique<EnableAddCO>(m_actorPod);
        }

    protected:
        corof::awaitable<> onActivate() override
        {
            co_await ServerObject::onActivate();
        }

    public:
        std::pair<bool, bool> loadMap(uint64_t); // {loadOK, newLoad}

    protected:
        // runs a server stop phase on the actors of this peer, returns how many of them are still in the pool
        // ServiceCore calls it for the master and sends AM_STOPPHASE to the slaves' PeerCore
        size_t runStopPhase(int);
        corof::awaitable<> onStopPhase(const ActorMsgPack &) override;

    protected:
        corof::awaitable<> onActorMsg(const ActorMsgPack &) override;

    protected:
        corof::awaitable<> on_AM_PEERCONFIG(const ActorMsgPack &);
        corof::awaitable<> on_AM_LOADMAP   (const ActorMsgPack &);
        corof::awaitable<> on_AM_CLOSEMAP  (const ActorMsgPack &);
};
