#include <cstdio>
#include <atomic>
#include <cinttypes>

#include "protocoldef.hpp"
#include "stdf.hpp"
#include "uidf.hpp"
#include "totype.hpp"
#include "actorpod.hpp"
#include "actorpool.hpp"
#include "raiitimer.hpp"
#include "netdriver.hpp"
#include "serverobject.hpp"
#include "server.hpp"
#include "serverargparser.hpp"

extern std::unique_ptr<Server> g_server;

ActorPod::ActorPod(ServerObject *serverObject)
    : m_UID(serverObject->UID())
    , m_SO (serverObject)
{
    fflassert(UID());
    fflassert(getSO());

    registerOp(AM_ACTIVATE, [thisptr = this](this auto, const ActorMsgPack &) -> corof::awaitable<>
    {
        if(thisptr->m_SO->m_activated){
            throw fflpanic("ServerObject has been activated twice: {}", to_cstr(uidf::getUIDString(thisptr->UID())));
        }

        co_await thisptr->m_SO->onActivate();
        thisptr->m_SO->m_activated = true;

        for(auto &handle: thisptr->m_SO->m_waitActivatedOps){
            handle.resume();
        }
        thisptr->m_SO->m_waitActivatedOps.clear();
    });

    registerOp(AM_WAITACTIVATED, [thisptr = this](this auto, const ActorMsgPack &mpk) -> corof::awaitable<>
    {
        co_await thisptr->m_SO->waitActivated();
        thisptr->post(mpk.fromAddr(), AM_WAITACTIVATEDOK);
    });

    registerOp(AM_STOPPHASE, [thisptr = this](this auto, const ActorMsgPack &mpk) -> corof::awaitable<>
    {
        co_await thisptr->m_SO->onStopPhase(mpk);
    });
}

ActorPod::~ActorPod()
{
    // don't call destructor in running actor thread
    // could be its actor thread or the stealing actor thread

    // we can't check it here...
    // in ActorPod it shouldn't be aware who is calling itself

    // a pod never attached has nothing to detach, unit tests use pods without an actor pool
    if(!m_attached){
        return;
    }

    try{
        g_server->actorPool->detach(this, nullptr);
    }
    catch(...){
        g_server->propagateException();
    }
}

void ActorPod::innHandler(const ActorMsgPack &mpk)
{
    if(g_server->argParser->sharedConfig().traceActorMessage){
        g_server->addLog(LOGTYPE_TRACE, "%s <- %s", to_cstr(uidf::getUIDString(UID())), to_cstr(mpk.str(UID())));
    }

    if(mpk.respID()){
        if(auto p = m_respondCBList.find(mpk.respID()); p != m_respondCBList.end()){
            std::visit(stdf::VarDispatcher
            {
                [&mpk, this](RespondSlot *slot)
                {
                    if(slot && slot->handle){
                        m_podMonitor.amProcMonitorList[mpk.type()].recvCount++;
                        {
                            raii_timer stTimer(&(m_podMonitor.amProcMonitorList[mpk.type()].procTick));
                            slot->mpkOpt = mpk;
                            slot->handle.resume();
                        }
                    }
                    else{
                        throw fflpanic("{} <- {}: coroutine is not executable", to_cstr(uidf::getUIDString(UID())), to_cstr(mpk.str(UID())));
                    }
                },

                [&mpk, this](std::function<void(const ActorMsgPack &)> &op)
                {
                    if(op){
                        op(mpk);
                    }
                    else{
                        throw fflpanic("{} <- {}: callback is not executable", to_cstr(uidf::getUIDString(UID())), to_cstr(mpk.str(UID())));
                    }
                },
            },

            m_respondCBList.extract(p).mapped());
        }
        else{
            throw fflpanic("{} <- {}: no corresponding coroutine exists", to_cstr(uidf::getUIDString(UID())), to_cstr(mpk.str(UID())));
        }
    }
    else{
        m_podMonitor.amProcMonitorList[mpk.type()].recvCount++;
        {
            coroSpawn([mpk = mpk, thisptr = this](this auto) -> corof::awaitable<> // save mpk into coroutine state
            {
                const raii_timer tickTimer(std::addressof(thisptr->m_podMonitor.amProcMonitorList[mpk.type()].procTick));
                if(const auto &mpkFunc = thisptr->m_msgOpList.at(mpk.type())){
                    co_await mpkFunc(mpk);
                }
                else{
                    co_await thisptr->m_SO->onActorMsg(mpk);
                }
            }());
        }
    }

    // trigger is for all types of messages
    // currently we don't take trigger time into consideration
    {
        raii_timer stTimer(&(m_podMonitor.triggerMonitor.procTick));
        m_SO->afterActorMsg();
    }
}

uint64_t ActorPod::rollSeqID()
{
    if(g_server->argParser->sharedConfig().enableUniqueActorMessageID){
        static std::atomic<uint64_t> s_nextSeqID {1}; // shared by all ActorPod
        return s_nextSeqID.fetch_add(1);
    }
    else{
        return m_nextSeqID++;
    }
}

std::pair<uint64_t, uint64_t> ActorPod::doCreateWaitToken(uint64_t tick, std::function<void(const ActorMsgPack &)> op)
{
    const auto seqID = rollSeqID();
    const auto empOK = m_respondCBList.try_emplace(seqID, std::move(op)); // prepare cb before request timeout

    fflassert(empOK.second);
    return
    {
        g_server->actorPool->requestTimeout({UID(), seqID}, tick),
        seqID,
    };
}

void ActorPod::cancelWaitToken(const std::pair<uint64_t, uint64_t> &token)
{
    g_server->actorPool->cancelTimeout(token.first);
}

std::optional<uint64_t> ActorPod::doPost(const std::pair<uint64_t, uint64_t> &addr, ActorMsgBuf mbuf, bool waitResp)
{
    const auto uid = addr.first;
    const auto respID = addr.second;

    if(!uid){
        throw fflpanic("{} -> ZERO: {}", to_cstr(uidf::getUIDString(UID())), to_cstr(mbuf.str()));
    }

    if(uid == UID()){
        throw fflpanic("{} -> SELF: {}", to_cstr(uidf::getUIDString(UID())), to_cstr(mbuf.str()));
    }

    if(!mbuf){
        throw fflpanic("{} -> {}: {}", to_cstr(uidf::getUIDString(UID())), to_cstr(uidf::getUIDString(uid)), to_cstr(mbuf.str()));
    }

    const auto seqID = waitResp ? rollSeqID() : UINT64_C(0);
    if(g_server->argParser->sharedConfig().traceActorMessage){
        g_server->addLog(LOGTYPE_TRACE, "%s -> %s", to_cstr(uidf::getUIDString(UID())), to_cstr(ActorMsgPack(mbuf, UID(), seqID, respID).str(uid)));
    }

    m_podMonitor.amProcMonitorList[mbuf.type()].sendCount++;
    if(g_server->actorPool->postMessage(uid, {mbuf, UID(), seqID, respID})){
        return seqID;
    }
    else{
        return std::nullopt;
    }
}

void ActorPod::attach()
{
    g_server->actorPool->attach(this);
    m_attached = true;
}

void ActorPod::detach(std::function<void()> fnAtExit) const
{
    // we can call detach in its message handler
    // remember the message handler can be executed by worker thread or stealing worker thread
    // we can't guarantee that after detach no thread can access the actor
    //
    //  void MessageHandler()
    //  {
    //      if(bNeedDetach){
    //          detach();
    //          OtherRelease(); // here still accessing the actor
    //          return;         // after this line we can guarantee actor is not running
    //      }
    //  }
    //
    // it's worse to call it out of its message handler
    // when detach returns we can't guarantee if the actor is till handling message
    //
    g_server->actorPool->detach(this, std::move(fnAtExit));
}

bool ActorPod::checkUIDValid(uint64_t uid)
{
    if(!uid){
        throw fflpanic("invalid zero UID");
    }
    return g_server->actorPool->checkUIDValid(uid);
}

void ActorPod::PrintMonitor() const
{
    for(size_t nIndex = 0; nIndex < m_podMonitor.amProcMonitorList.size(); ++nIndex){
        const uint64_t nProcTick  = m_podMonitor.amProcMonitorList[nIndex].procTick / 1000000;
        const uint64_t nSendCount = m_podMonitor.amProcMonitorList[nIndex].sendCount;
        const uint64_t nRecvCount = m_podMonitor.amProcMonitorList[nIndex].recvCount;
        if(nSendCount || nRecvCount){
            g_server->addLog(LOGTYPE_INFO, "UID: %s %s: procTick %llu ms, sendCount %llu, recvCount %llu", uidf::getUIDString(UID()).c_str(), mpkName(nIndex), to_llu(nProcTick), to_llu(nSendCount), to_llu(nRecvCount));
        }
    }
}

void ActorPod::postNet(uint32_t channID, uint8_t headCode, const void *buf, size_t bufSize, uint64_t respID)
{
    fflassert(channID);
    g_server->actorPool->m_netDriver->post(channID, headCode, buf, bufSize, respID);
}

void ActorPod::postNet(uint8_t headCode, const void *buf, size_t bufSize, uint64_t respID)
{
    fflassert(m_channID);
    g_server->actorPool->m_netDriver->post(m_channID, headCode, buf, bufSize, respID);
}

bool ActorPod::bindNet(uint32_t channID)
{
    fflassert(!m_channID, m_channID);

    // channel can be closed before binding, then nothing to bind
    if(g_server->actorPool->m_netDriver->bindPlayer(channID, UID())){
        m_channID = channID;
        return true;
    }
    return false;
}

void ActorPod::unbindNet()
{
    if(m_channID){
        g_server->actorPool->m_netDriver->unbindPlayer(m_channID, UID());
        m_channID = 0;
    }
}

void ActorPod::closeNet()
{
    if(m_channID){
        g_server->actorPool->m_netDriver->close(m_channID);
        m_channID = 0;
    }
}
