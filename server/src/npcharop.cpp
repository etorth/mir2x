#include "mathf.hpp"
#include "utf8f.hpp"
#include "parserf.hpp"
#include "npchar.hpp"
#include "dbcomid.hpp"
#include "servermsg.hpp"
#include "serdesmsg.hpp"
#include "actormsgpack.hpp"

corof::awaitable<> NPChar::on_AM_FORCEOFF(const ActorMsgPack &mpk)
{
    m_actorPod->post(mpk.fromAddr(), AM_OK);
    deactivate();
    return {};
}

corof::awaitable<> NPChar::on_AM_ATTACK(const ActorMsgPack &)
{
    return {};
}

corof::awaitable<> NPChar::on_AM_ACTION(const ActorMsgPack &mpk)
{
    const auto amA = mpk.conv<AMAction>();
    if(amA.UID == UID()){
        return {};
    }

    const auto [dstX, dstY] = [&amA]() -> std::tuple<int, int>
    {
        switch(amA.action.type){
            case ACTION_MOVE:
            case ACTION_SPACEMOVE:
                {
                    return amA.action.aimLoc();
                }
            default:
                {
                    return amA.action.loc();
                }
        }
    }();

    const auto distChanged = [dstX, dstY, amA, this]() -> bool
    {
        if(amA.mapUID != mapUID()){
            return true;
        }

        if(const auto coLocPtr = getInViewCOPtr(amA.UID)){
            return mathf::LDistance2<int>(X(), Y(), coLocPtr->x, coLocPtr->y) != mathf::LDistance2<int>(X(), Y(), dstX, dstY);
        }
        return true;
    }();

    const auto addedInView = updateInViewCO(COLocation
    {
        .uid    = amA.UID,
        .mapUID = amA.mapUID,

        .x = dstX,
        .y = dstY,
        .direction = amA.action.direction,
        .enterTime = actionEnterTime(amA.action),
    });

    switch(uidf::getUIDType(amA.UID)){
        case UID_PLY:
            {
                if(addedInView > 0){
                    dispatchAction(amA.UID, makeActionStand());
                    if(!hidden()){
                        m_luaRunner->spawn(amA.UID, str_printf("_RSVD_NAME_trigger(SYS_ON_APPEAR, %llu)", to_llu(amA.UID)));
                    }
                }
                else if(addedInView < 0){
                    onInViewCODisappear(amA.UID);
                }

                if(distChanged){
                    // TODO support aura for NPC
                }

                return {};
            }
        default:
            {
                return {};
            }
    }
}

void NPChar::onInViewCODisappear(uint64_t uid)
{
    if(uidf::isPlayer(uid)){
        m_luaRunner->spawn(uid, str_printf("_RSVD_NAME_trigger(SYS_ON_DISAPPEAR, %llu)", to_llu(uid)));
    }
}

corof::awaitable<> NPChar::on_AM_NPCEVENT(const ActorMsgPack &mpk)
{
    fflassert(mpk.from());
    auto sdNPCE = mpk.deserialize<SDNPCEvent>();

    if(!sdNPCE.event.empty() && sdNPCE.event != SYS_ENTER){
        sdNPCE.event = AESHelper(this, mpk.from()).decode(sdNPCE.event.c_str());
        m_xmlLayoutSeqIDList.erase(mpk.from()); // this prevents repeat-clicks
    }

    // when CO initially sends a message to NPC, we assume its UID is the callStackUID
    // when NPC querys CO attributes the response should be handled in actor response handler, not here

    if(!utf8f::valid(sdNPCE.event) // caused by repeat-clicks
            || sdNPCE.event == SYS_EXIT
            || sdNPCE.event == SYS_NPCERROR){
        m_luaRunner->close(mpk.from());
        return {};
    }

    // can be SYS_ENTER or scritp event
    // script event defines like text button pressed etc

    if(sdNPCE.mapUID != mapUID() || mathf::LDistance2(sdNPCE.x, sdNPCE.y, X(), Y()) >= SYS_MAXNPCDISTANCE * SYS_MAXNPCDISTANCE){
        SMNPCError smNPCE;
        std::memset(&smNPCE, 0, sizeof(smNPCE));

        smNPCE.error = NPCE_TOOFAR;
        forwardNetPackage(mpk.from(), SM_NPCERROR, smNPCE);

        m_luaRunner->close(mpk.from());
        return {};
    }

    // last call stack may have not been done yet
    // but player initializes new call stack, have to abandon last call stack and start a new one

    for(const auto seqID: m_luaRunner->getSeqID(mpk.from())){
        m_luaRunner->close(mpk.from(), seqID);
    }

    m_luaRunner->spawn(mpk.from(), str_printf("return _RSVD_NAME_npc_main(%llu, %s, %s, %s)",
                to_llu(mpk.from()),

                sdNPCE.path .empty() ? "nil" : luaf::quotedLuaString(sdNPCE.path ).c_str(),
                sdNPCE.event.empty() ? "nil" : luaf::quotedLuaString(sdNPCE.event).c_str(),

                sdNPCE.value.has_value() ? luaf::quotedLuaString(sdNPCE.value.value()).c_str() : "nil"));
    return {};
}

corof::awaitable<> NPChar::on_AM_NOTIFYDEAD(const ActorMsgPack &)
{
    return {};
}

corof::awaitable<> NPChar::on_AM_OBSERVE(const ActorMsgPack &mpk)
{
    const auto amO = mpk.conv<AMObserve>();
    if(mpk.from() == mapUID()){
        dispatchAction(amO.UID, makeActionStand());
    }
    return {};
}

corof::awaitable<> NPChar::on_AM_QUERYCONAME(const ActorMsgPack &mpk)
{
    if(uidf::isPlayer(mpk.from())){
        forwardNetPackage(mpk.from(), SM_CONAME, cerealf::serialize(SDCOName
        {
            .uid = UID(),
            .name = m_npcName.substr(0, m_npcName.find('_')),
        }));
    }
    return {};
}

corof::awaitable<> NPChar::on_AM_QUERYCORECORD(const ActorMsgPack &mpk)
{
    const auto fromUID = mpk.conv<AMQueryCORecord>().UID;
    if(uidf::getUIDType(fromUID) != UID_PLY){
        throw fflpanic("NPC get AMQueryCORecord from {}", uidf::getUIDTypeCStr(fromUID));
    }
    dispatchAction(fromUID, makeActionStand());
    return {};
}

corof::awaitable<> NPChar::on_AM_QUERYLOCATION(const ActorMsgPack &mpk)
{
    AMLocation amL;
    std::memset(&amL, 0, sizeof(amL));

    amL.UID       = UID();
    amL.mapUID    = mapUID();
    amL.X         = X();
    amL.Y         = Y();
    amL.Direction = Direction();

    m_actorPod->post(mpk.fromAddr(), {AM_LOCATION, amL});
    return {};
}

corof::awaitable<> NPChar::on_AM_QUERYSELLITEMLIST(const ActorMsgPack &mpk)
{
    // 
    // query all selling items for one specified itemID

    const auto amQSIL = mpk.conv<AMQuerySellItemList>();
    SDSellItemList sdSIL;
    sdSIL.npcUID = UID();
    if(DBCOM_ITEMRECORD(amQSIL.itemID).canStack()){
        sdSIL.list.push_back(SDSellItem
        {
            .item     = m_sellItemList.at(amQSIL.itemID).at(0).item,
            .costList = m_sellItemList.at(amQSIL.itemID).at(0).costList,
        });
    }
    else{
        if(auto p = m_sellItemList.find(amQSIL.itemID); p != m_sellItemList.end()){
            for(const auto &[seqID, sellItem]: p->second){
                sdSIL.list.push_back(SDSellItem
                {
                    .item = sellItem.item,
                    .costList = sellItem.costList,
                });
            }
        }
    }
    forwardNetPackage(mpk.from(), SM_SELLITEMLIST, cerealf::serialize(sdSIL, true));
    return {};
}

corof::awaitable<> NPChar::on_AM_REMOTECALL(const ActorMsgPack &mpk)
{
    auto sdRC = mpk.deserialize<SDRemoteCall>();
    m_luaRunner->spawn(mpk.from(), mpk.fromAddr(), std::move(sdRC.code), std::move(sdRC.args));
    return {};
}

corof::awaitable<> NPChar::on_AM_BADACTORPOD(const ActorMsgPack &mpk)
{
    const auto amBAP = mpk.conv<AMBadActorPod>();
    m_luaRunner->close(amBAP.UID);
    return {};
}

corof::awaitable<> NPChar::on_AM_BUY(const ActorMsgPack &mpk)
{
    const auto fnSendBuyError = [&mpk, this](int buyError)
    {
        AMBuyError amBE;
        std::memset(&amBE, 0, sizeof(amBE));
        amBE.error = buyError;
        m_actorPod->post(mpk.fromAddr(), {AM_BUYERROR, amBE});
    };

    const auto amB = mpk.conv<AMBuy>();
    const auto &ir = DBCOM_ITEMRECORD(amB.itemID);
    if(!ir){
        throw fflpanic("invalid itemID = {}", amB.itemID);
    }

    if(ir.isGold()){
        fnSendBuyError(BUYERR_BADITEM);
        co_return;
    }

    if(!parserf::valid_itemcount(amB.count) || (!ir.canStack() && amB.count > 1)){
        fnSendBuyError(BUYERR_BADCOUNT);
        co_return;
    }

    auto p = m_sellItemList.find(amB.itemID);
    if(p == m_sellItemList.end()){
        fnSendBuyError(BUYERR_BADITEM);
        co_return;
    }

    auto q = p->second.find(ir.canStack() ? 0 : amB.seqID);
    if(q == p->second.end()){
        fnSendBuyError(BUYERR_SOLDOUT);
        co_return;
    }

    if(q->second.locked){
        fnSendBuyError(BUYERR_LOCKED);
        co_return;
    }

    SDBuyCost sdBC;
    sdBC.item = q->second.item;
    sdBC.item.count = amB.count;
    sdBC.costList = q->second.costList;

    // listed cost is for one item
    // a price N is N count of gold, so total_price applies to any cost item
    for(auto &costItem: sdBC.costList){
        if(const auto totalCount = parserf::total_price(costItem.count, amB.count)){
            costItem.count = to_uz(totalCount.value());
        }
        else{
            fnSendBuyError(BUYERR_BADCOUNT);
            co_return;
        }
    }

    if(!ir.canStack()){
        q->second.locked = true;
    }

    const auto rmpk = co_await m_actorPod->send(mpk.fromAddr(), {AM_BUYCOST, cerealf::serialize(sdBC)});
    {
        const auto &ir = DBCOM_ITEMRECORD(amB.itemID);
        if(!ir){
            throw fflpanic("invalid itemID = {}", amB.itemID);
        }

        auto p = m_sellItemList.find(amB.itemID);
        if(p == m_sellItemList.end()){
            throw fflpanic("no item selling: itemID = {}", amB.itemID);
        }

        auto q = p->second.find(ir.canStack() ? 0 : amB.seqID);
        if(q == p->second.end()){
            throw fflpanic("no item selling: itemID = {}, seqID = {}", amB.itemID, amB.seqID);
        }

        if(!ir.canStack()){
            if(!q->second.locked){
                throw fflpanic("item lock released before get response");
            }
            q->second.locked = false;
        }

        switch(rmpk.type()){
            case AM_OK:
                {
                    if(!ir.canStack()){
                        p->second.erase(q);
                    }
                    co_return;
                }
            case AM_ERROR:
                {
                     co_return;
                }
            default:
                {
                    co_return;
                }
        }
    }
}
