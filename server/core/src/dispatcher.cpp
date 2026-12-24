#include <cinttypes>
#include "uidf.hpp"
#include "actorpool.hpp"
#include "server.hpp"
#include "dispatcher.hpp"
#include "actormsgpack.hpp"
#include "serverargparser.hpp"

extern std::unique_ptr<Server> g_server;

bool Dispatcher::post(uint64_t uid, const ActorMsgBuf &msgBuf, uint64_t resp)
{
    fflassert(uid);
    if(g_server->argParser->sharedConfig().traceActorMessage){
        g_server->addLog(LOGTYPE_TRACE, "DISPATCHER -> %s", to_cstr(ActorMsgPack(msgBuf, 0, 0, resp).str(uid)));
    }
    return g_server->actorPool->postMessage(uid, {msgBuf, 0, 0, resp});
}
