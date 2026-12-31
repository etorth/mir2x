#include <cstring>
#include <climits>
#include <cinttypes>
#include <limits>
#include <unordered_set>
#include "dbpod.hpp"
#include "uidsf.hpp"
#include "player.hpp"
#include "message.hpp"
#include "actorpod.hpp"
#include "actorpool.hpp"
#include "server.hpp"
#include "dbcomid.hpp"
#include "utf8f.hpp"
#include "parserf.hpp"
#include "stalldb.hpp"
#include "serverargparser.hpp"
#include "serverconfig.hpp"
#include "servermsg.hpp"
#include "serdesmsg.hpp"
#include "auctiondb.hpp"
#include "chatdb.hpp"
#include "inventorydb.hpp"

extern std::unique_ptr<Server> g_server;
corof::awaitable<> Player::net_CM_ACTION(uint8_t, const uint8_t *pBuf, size_t, uint64_t)
{
    // keep the front when dropping the waiting ones
    // an empty queue means no loop running, a second loop would start

    if(const auto maxSize = g_server->argParser->sharedConfig().maxActionQueueSize; maxSize > 0 && m_cmActionQueue.size() >= to_uz(maxSize)){
        m_cmActionQueue.erase(m_cmActionQueue.begin() + 1, m_cmActionQueue.end());
        reportStand();
        co_return;
    }

    CMAction cmA;
    std::memcpy(&cmA, pBuf, sizeof(cmA));

    cmA.flags &= ACTF_INTERRUPT; // other flags are server-only
    m_cmActionQueue.push_back(cmA);

    if(m_cmActionQueue.size() > 1){
        co_return;
    }

    while(!m_cmActionQueue.empty()){
        co_await onCMAction(m_cmActionQueue.front());
        m_cmActionQueue.pop_front();
    }
}

corof::awaitable<> Player::net_CM_QUERYCORECORD(uint8_t, const uint8_t *pBuf, size_t, uint64_t)
{
    CMQueryCORecord stCMQCOR;
    std::memcpy(&stCMQCOR, pBuf, sizeof(stCMQCOR));

    if(true
            && stCMQCOR.AimUID
            && stCMQCOR.AimUID != UID()){

        AMQueryCORecord amQCOR;
        std::memset(&amQCOR, 0, sizeof(amQCOR));

        // target UID can ignore it
        // send the query without response requirement

        amQCOR.UID = UID();
        if(!m_actorPod->post(stCMQCOR.AimUID, {AM_QUERYCORECORD, amQCOR})){
            reportDeadUID(stCMQCOR.AimUID);
        }
    }
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTRETRIEVESECUREDITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        return {};
    }

    const auto cmRRSI = ClientMsg::conv<CMRequestRetrieveSecuredItem>(buf);
    removeSecuredItem(cmRRSI.itemID, cmRRSI.seqID);
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTSPACEMOVE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        co_return;
    }

    const auto cmRSM = ClientMsg::conv<CMRequestSpaceMove>(buf);
    if(cmRSM.mapUID == mapUID()){
        if(co_await requestSpaceMove(cmRSM.X, cmRSM.Y, false)){
            dbUpdateMapGLoc();
        }
    }
    else{
        if(co_await requestMapSwitch(cmRSM.mapUID, cmRSM.X, cmRSM.Y, false)){
            dbUpdateMapGLoc();
        }
    }
}

corof::awaitable<> Player::net_CM_REQUESTMAGICDAMAGE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        co_return;
    }

    const auto cmRMD = ClientMsg::conv<CMRequestMagicDamage>(buf);
    if(co_await canDamageTarget(cmRMD.aimUID)){
        markAggression(co_await queryPlayerController(cmRMD.aimUID));
        dispatchAttackDamage(cmRMD.aimUID, cmRMD.magicID, 0);
    }
    co_return;
}

corof::awaitable<> Player::net_CM_REQUESTADDHEALTH(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRAH = ClientMsg::conv<CMRequestAddHealth>(buf);

    const auto addHP = std::max<int>(0, cmRAH.addHP);
    const auto addMP = std::max<int>(0, cmRAH.addMP);

    // debug command, adding HP to dead player pulls up the body where it died
    // adding MP only never pulls up the body

    if(m_sdHealth.dead() && addHP > 0){
        setHealth(addHP, m_sdHealth.mp + addMP);
        onRevive();
    }
    else{
        updateHealth(addHP, addMP);
    }
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTREVIVE(uint8_t, const uint8_t *, size_t, uint64_t)
{
    if(stallSelling()){
        co_return;
    }

    if(!m_sdHealth.dead()){
        co_return;
    }

    const auto [reviveMapID, reviveX, reviveY] = [this]() -> std::tuple<uint32_t, int, int>
    {
        if(const auto &rp = DBCOM_MAPRECORD(mapID()).revivePoint){
            return {DBCOM_MAPID(rp.mapName), rp.x, rp.y};
        }
        return {DBCOM_MAPID(u8"道馆_1"), 405, 120};
    }();

    const auto reviveMapUID = (reviveMapID == mapID()) ? mapUID() : uidsf::getBaseMapUID(reviveMapID);

    // revive is a system relocation, not an action
    // move the dead body to revive point first, then pull it up, so it never stands up where it died

    if(!co_await requestRevive(reviveMapUID, reviveX, reviveY)){
        co_return;
    }

    postNetMessage(SM_REVIVE, SMRevive
    {
        .mapUID    = mapUID(),
        .x         = static_cast<uint32_t>(X()),
        .y         = static_cast<uint32_t>(Y()),
        .direction = static_cast<uint16_t>(Direction()),
    });

    setHealth(std::max<int>(1, m_sdHealth.getMaxHP() / 10), std::max<int>(1, m_sdHealth.getMaxMP() / 10));
    onRevive();
    dbUpdateMapGLoc();
}

corof::awaitable<> Player::net_CM_REQUESTLOGOUT(uint8_t, const uint8_t *, size_t, uint64_t)
{
    logout(false);
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTHOSTOFFLINE(uint8_t, const uint8_t *, size_t, uint64_t)
{
    hostOffline();
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTADDEXP(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRAE = ClientMsg::conv<CMRequestAddExp>(buf);
    gainExp(cmRAE.addExp);
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTDIE(uint8_t, const uint8_t *, size_t, uint64_t)
{
    requestDie();
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTKILLPETS(uint8_t, const uint8_t *, size_t, uint64_t)
{
    requestKillPets();
    return {};
}

corof::awaitable<> Player::net_CM_PICKUP(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        co_return;
    }

    const auto cmPU = ClientMsg::conv<CMPickUp>(buf);
    if(cmPU.mapUID != mapUID()){
        co_return;
    }

    if(!(cmPU.x == X() && cmPU.y == Y())){
        reportStand();
        co_return;
    }

    const auto fnPostPickUpError = [this](uint32_t itemID)
    {
        SMPickUpError smPUE;
        std::memset(&smPUE, 0, sizeof(smPUE));
        smPUE.failedItemID = itemID;
        postNetMessage(SM_PICKUPERROR, smPUE);
    };

    if(m_pickUpLock){
        fnPostPickUpError(0);
        co_return;
    }

    AMPickUp amPU;
    std::memset(&amPU, 0, sizeof(amPU));
    amPU.x = cmPU.x;
    amPU.y = cmPU.y;
    amPU.availableWeight = 500;

    m_pickUpLock = true;
    const auto pickUpLockSg = stdf::guard([this]() noexcept { m_pickUpLock = false; });

    switch(const auto mpk = co_await m_actorPod->send(mapUID(), {AM_PICKUP, amPU}); mpk.type()){
        case AM_PICKUPITEMLIST:
            {
                auto sdPUIL = cerealf::deserialize<SDPickUpItemList>(mpk.data(), mpk.size());
                for(auto &item: sdPUIL.itemList){
                    fflassert(item);
                    const auto &ir = DBCOM_ITEMRECORD(item.itemID);

                    fflassert(ir);
                    if(item.isGold()){
                        // map has removed it, put it back if over SYS_MAXGOLD
                        if(!addGold(item.count)){
                            m_actorPod->post(mapUID(), {AM_DROPITEMLIST, cerealf::serialize(SDDropItemList
                            {
                                .x = X(),
                                .y = Y(),
                                .itemList {std::move(item)},
                            })});
                        }
                    }
                    else{
                        addInventoryItem(std::move(item), false);
                    }
                }

                if(sdPUIL.failedItemID){
                    fnPostPickUpError(sdPUIL.failedItemID);
                }
                break;
            }
        default:
            {
                break;
            }
    }
}

corof::awaitable<> Player::net_CM_PING(uint8_t, const uint8_t *pBuf, size_t, uint64_t)
{
    SMPing smP;
    std::memset(&smP, 0, sizeof(smP));
    smP.Tick = ((CMPing *)(pBuf))->Tick; // strict-aliasing issue
    postNetMessage(SM_PING, smP);
    return {};
}

corof::awaitable<> Player::net_CM_QUERYBASEMAPUID(uint8_t, const uint8_t *buf, size_t size, uint64_t respID)
{
    const auto cmQMBUID = ClientMsg::conv<CMQueryBaseMapUID>(buf, size);
    if(DBCOM_MAPRECORD(cmQMBUID.mapID)){
        SMUID smUID;
        std::memset(&smUID, 0, sizeof(smUID));

        smUID.uid = uidsf::getBaseMapUID(cmQMBUID.mapID);
        postNetMessage(SM_UID, smUID, respID);
    }
    else{
        postNetMessage(SM_ERROR, respID);
    }
    return {};
}

corof::awaitable<> Player::net_CM_QUERYGOLD(uint8_t, const uint8_t *, size_t, uint64_t)
{
    reportGold();
    return {};
}

corof::awaitable<> Player::net_CM_NPCEVENT(uint8_t, const uint8_t *buf, size_t bufLen, uint64_t)
{
    if(stallSelling()){
        postNetMessage(SM_NPCERROR, SMNPCError
        {
            .error = NPCE_STALLSELLING,
        });
        return {};
    }

    const auto cmNPCE = ClientMsg::conv<CMNPCEvent>(buf, bufLen);
    m_actorPod->post(cmNPCE.uid, {AM_NPCEVENT, cerealf::serialize(SDNPCEvent
    {
        .x = X(),
        .y = Y(),
        .mapUID = mapUID(),

        .path = cmNPCE.path,
        .event = cmNPCE.event,
        .value = [&cmNPCE]() -> std::optional<std::string>
        {
            if(cmNPCE.valueSize >= 0){
                return std::string(cmNPCE.value, cmNPCE.valueSize);
            }
            return {};
        }(),
    })});
    return {};
}

corof::awaitable<> Player::net_CM_QUERYSELLITEMLIST(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQSIL = ClientMsg::conv<CMQuerySellItemList>(buf);
    AMQuerySellItemList amQSIL;

    std::memset(&amQSIL, 0, sizeof(amQSIL));
    amQSIL.itemID = cmQSIL.itemID;
    m_actorPod->post(cmQSIL.npcUID, {AM_QUERYSELLITEMLIST, amQSIL});
    return {};
}

corof::awaitable<> Player::net_CM_QUERYAUCTIONITEMLIST(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQAIL = ClientMsg::conv<CMQueryAuctionItemList>(buf);
    fflassert(cmQAIL.category >= AUCTIONCAT_BEGIN && cmQAIL.category < AUCTIONCAT_END, cmQAIL.category);
    postNetMessage(SM_AUCTIONITEMLIST, cerealf::serialize(dbQueryAuctionItemList(cmQAIL.category), true));
    return {};
}

corof::awaitable<> Player::net_CM_REGISTERAUCTIONITEM(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmRAI = ClientMsg::conv<CMRegisterAuctionItem>(buf);
    const auto postError = [respID, this](int error)
    {
        postNetMessage(SM_AUCTIONREGISTERERROR, SMAuctionRegisterError{.error = to_u8(error)}, respID);
    };

    if(stallSelling()){
        postError(AUCTIONREGERR_STALLSELLING);
        return {};
    }

    if(cmRAI.note.size > cmRAI.note.capacity()){
        postError(AUCTIONREGERR_BADNOTE);
        return {};
    }

    const auto note = cmRAI.note.to_str();
    if(!utf8f::valid(note)){
        postError(AUCTIONREGERR_BADNOTE);
        return {};
    }

    if(!parserf::valid_price(cmRAI.price)){
        postError(AUCTIONREGERR_BADPRICE);
        return {};
    }

    if(true
            && DBCOM_ITEMRECORD(cmRAI.itemID)
            && cmRAI.seqID > 0
            && hasInventoryItem(cmRAI.itemID, cmRAI.seqID, 1)){

        const auto itemPtr = findInventoryItem(cmRAI.itemID, cmRAI.seqID);
        if(itemPtr && !itemPtr->isGold() && dbRegisterAuctionItem(dbid(), *itemPtr, note, cmRAI.price)){
            const auto item = *itemPtr; // keep a copy, remove() invalidates itemPtr
            const auto [removedCount, removedSeqID, removedItemPtr] = m_sdItemStorage.inventory.remove(item.itemID, item.seqID, item.count, true);
            fflassert(removedCount == item.count, removedCount, item.count);
            fflassert(removedSeqID == item.seqID, removedSeqID, item.seqID);
            fflassert(!removedItemPtr);

            reportRemoveItem(item.itemID, item.seqID, item.count);
            postNetMessage(SM_OK, respID);
            return {};
        }
    }

    postError(AUCTIONREGERR_BADITEM);
    return {};
}

corof::awaitable<> Player::net_CM_BUYAUCTIONITEM(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmBAI = ClientMsg::conv<CMBuyAuctionItem>(buf);
    auto buyResult = dbBuyAuctionItem(dbid(), cmBAI.auctionID);

    if(!buyResult.has_value()){
        postNetMessage(SM_AUCTIONBUYERROR, SMAuctionBuyError
        {
            .error = to_u8(buyResult.error()),
        }, respID);
        return {};
    }

    auto result = std::move(buyResult.value());
    setGold(result.buyerGold);

    postNetMessage(SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        std::move(result.buyerMessage),
    }));

    forwardNetPackage(uidf::getPlayerUID(result.sellerDBID), SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        std::move(result.sellerMessage),
    }));

    postNetMessage(SM_OK, respID);
    return {};
}

corof::awaitable<> Player::net_CM_UNREGISTERAUCTIONITEM(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmUAI = ClientMsg::conv<CMUnregisterAuctionItem>(buf);
    auto unregisterResult = dbUnregisterAuctionItem(dbid(), cmUAI.auctionID);

    if(!unregisterResult.has_value()){
        postNetMessage(SM_AUCTIONUNREGISTERERROR, SMAuctionUnregisterError
        {
            .error = to_u8(unregisterResult.error()),
        }, respID);
        return {};
    }

    postNetMessage(SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
    {
        std::move(unregisterResult->sellerMessage),
    }));

    postNetMessage(SM_OK, respID);
    return {};
}

corof::awaitable<> Player::net_CM_QUERYUIDBUFF(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQUIDB = ClientMsg::conv<CMQueryUIDBuff>(buf);
    if(cmQUIDB.uid == UID()){
        postNetMessage(SM_BUFFIDLIST, cerealf::serialize(SDBuffIDList
        {
            .uid = UID(),
            .idList = m_buffList.getIDList(),
        }));
    }
    else{
        switch(uidf::getUIDType(cmQUIDB.uid)){
            case UID_PLY:
            case UID_MON:
                {
                    m_actorPod->post(cmQUIDB.uid, AM_QUERYUIDBUFF);
                    break;
                }
            default:
                {
                    throw fflpanic("invalid uid: {}, type: {}", cmQUIDB.uid, uidf::getUIDTypeCStr(cmQUIDB.uid));
                }
        }
    }
    return {};
}

corof::awaitable<> Player::net_CM_QUERYCONAME(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQCON = ClientMsg::conv<CMQueryCOName>(buf);
    if(cmQCON.uid == UID()){
        postNetMessage(SM_CONAME, cerealf::serialize(SDCOName
        {
            .uid = UID(),
            .name = name(),
            .nameColor = nameColor(),
        }));
    }
    else if(uidf::isPlayer(cmQCON.uid) || uidf::isNPChar(cmQCON.uid) || uidf::isMonster(cmQCON.uid)){
        m_actorPod->post(cmQCON.uid, AM_QUERYCONAME);
    }
    return {};
}

corof::awaitable<> Player::net_CM_QUERYPLAYERWLDESP(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQPWLD = ClientMsg::conv<CMQueryPlayerWLDesp>(buf);
    if(cmQPWLD.uid == UID()){
        postNetMessage(SM_PLAYERWLDESP, cerealf::serialize(SDUIDWLDesp
        {
            .uid = UID(),
            .desp
            {
                .wear = m_sdItemStorage.wear,
                .hair = m_hair,
                .hairColor = m_hairColor,
            },
        }, true));
    }
    else if(uidf::getUIDType(cmQPWLD.uid) == UID_PLY){
        m_actorPod->post(cmQPWLD.uid, AM_QUERYPLAYERWLDESP);
    }
    else{
        throw fflpanic("invalid uid: {}, type: {}", cmQPWLD.uid, uidf::getUIDTypeCStr(cmQPWLD.uid));
    }
    return {};
}

corof::awaitable<> Player::net_CM_QUERYCHATPEERLIST(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmQPCL = ClientMsg::conv<CMQueryChatPeerList>(buf);
    const auto input = cmQPCL.input.to_str();

    if(input.empty()){
        postNetMessage(SM_ERROR, respID);
    }
    else{
        postNetMessage(SM_QUERYCHATPEERLISTOK, cerealf::serialize(dbQueryChatPeerList(input, true, true)), respID);
    }
    return {};
}

corof::awaitable<> Player::net_CM_QUERYCHATMESSAGE(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmQCM = ClientMsg::conv<CMQueryChatMessage>(buf);
    if(auto msgOpt = dbQueryChatMessage(cmQCM.msgid); msgOpt.has_value()){
        postNetMessage(SM_QUERYCHATMESSAGEOK, cerealf::serialize(msgOpt.value()), respID);
    }
    else{
        postNetMessage(SM_ERROR, respID);
    }
    return {};
}

corof::awaitable<> Player::net_CM_CHATMESSAGE(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t respID)
{
    fflassert(bufSize >= sizeof(CMChatMessageHeader), bufSize);

    CMChatMessageHeader cmCMH;
    std::memcpy(&cmCMH, buf, sizeof(CMChatMessageHeader));

    const SDChatPeerID toCPID(cmCMH.toCPID);
    const auto refIDOpt = cmCMH.hasRef ? std::optional<uint64_t>(to_u64(cmCMH.refID)) : std::nullopt;

    std::string msgBuf;
    msgBuf = as_sv(buf + sizeof(CMChatMessageHeader), bufSize - sizeof(CMChatMessageHeader));

    const auto [msgId, tstamp] = dbSaveChatMessage(cpid(), toCPID, msgBuf, refIDOpt);
    const auto fnForwardChatMessage = [toCPID, refIDOpt, msgBuf, msgId, tstamp, this](uint32_t playerDBID)
    {
        forwardNetPackage(uidf::getPlayerUID(playerDBID), SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
        {
            SDChatMessage
            {
                .seq = SDChatMessageDBSeq
                {
                    .id = msgId,
                    .timestamp = tstamp,
                },

                .refer = refIDOpt,

                .from = cpid(),
                .to   = toCPID,

                .message = msgBuf, // keep serialized
            },
        }));
    };

    switch(toCPID.type()){
        case CPR_SPECIAL:
            {
                break;
            }
        case CPR_PLAYER:
            {
                if(toCPID != cpid()){
                    fnForwardChatMessage(toCPID.id());
                }
                break;
            }
        case CPR_GROUP:
            {
                for(const auto memberDBID: dbLoadChatGroupMemberList(toCPID.id())){
                    if(memberDBID != dbid()){
                        fnForwardChatMessage(memberDBID);
                    }
                }
                break;
            }
        default:
            {
                throw fflvalue(toCPID.asU64());
            }
    }

    postNetMessage(SM_CHATMESSAGEOK, cerealf::serialize(SDChatMessageDBSeq
    {
        .id = msgId,
        .timestamp = tstamp,

    }), respID);

    return {};
}

corof::awaitable<> Player::net_CM_PLAYERSAY(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    const auto cmPS = ClientMsg::conv<CMPlayerSay>(buf, bufSize);
    if(!str_haschar(cmPS.content)){
        return {};
    }

    AMPlayerSay amPS;
    std::memset(&amPS, 0, sizeof(amPS));

    amPS.uid = UID();
    std::memcpy(amPS.content, cmPS.content, sizeof(amPS.content));

    SMPlayerSay smPS;
    std::memset(&smPS, 0, sizeof(smPS));

    smPS.uid = amPS.uid;
    std::memcpy(smPS.content, amPS.content, sizeof(smPS.content));
    postNetMessage(SM_PLAYERSAY, smPS);

    for(const auto &[uid, coLoc]: m_inViewCOList){
        if(uidf::getUIDType(coLoc.uid) == UID_PLY){
            m_actorPod->post(uid, {AM_PLAYERSAY, amPS});
        }
    }
    return {};
}

corof::awaitable<> Player::net_CM_PLAYERBROADCAST(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    const auto cmPB = ClientMsg::conv<CMPlayerBroadcast>(buf, bufSize);
    if(!str_haschar(cmPB.content)){
        return {};
    }

    AMPlayerBroadcast amPB;
    std::memset(&amPB, 0, sizeof(amPB));

    amPB.uid = UID();
    std::memcpy(amPB.content, cmPB.content, sizeof(amPB.content));
    m_actorPod->post(uidf::getServiceCoreUID(), {AM_PLAYERBROADCAST, amPB});
    return {};
}

corof::awaitable<> Player::net_CM_ADDFRIEND(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto fnPostNetMessage = [respID, this](int notif)
    {
        postNetMessage(SM_ADDFRIENDOK, cerealf::serialize(SDAddFriendNotif
        {
            .notif = notif,
        }),

        respID);
    };

    const auto cmAF = ClientMsg::conv<CMAddFriend>(buf);
    const SDChatPeerID sdCPID(cmAF.cpid);

    if(sdCPID == cpid()){
        fnPostNetMessage(AF_INVALID);
        return {};
    }

    if(!dbHasPlayer(sdCPID.id())){
        fnPostNetMessage(AF_INVALID);
        return {};
    }

    if(findFriendChatPeer(sdCPID)){
        fnPostNetMessage(AF_EXIST);
        return {};
    }

    if(dbIsBlocked(sdCPID.id(), dbid())){
        fnPostNetMessage(AF_BLOCKED);
        return {};
    }

    const auto fnForwardSystemMessage = [&sdCPID, this](const std::string xmlChatMsg)
    {
        const auto msgBuf = cerealf::serialize(xmlChatMsg);
        const auto [msgId, tstamp] = dbSaveChatMessage(SDChatPeerID(CPR_SPECIAL, SYS_CHATDBID_SYSTEM), sdCPID, msgBuf, std::nullopt);

        forwardNetPackage(uidf::getPlayerUID(sdCPID.id()), SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
        {
            SDChatMessage
            {
                .seq = SDChatMessageDBSeq
                {
                    .id = msgId,
                    .timestamp = tstamp,
                },

                .refer = std::nullopt,

                .from {CPR_SPECIAL, SYS_CHATDBID_SYSTEM},
                .to   {CPR_PLAYER, sdCPID.id()},

                .message = msgBuf, // keep serialized
            },
        }));
    };

    switch(SDRuntimeConfig_getConfig<RTCFG_好友申请>(dbGetRuntimeConfig(sdCPID.id()))){
        case FR_ACCEPT:
            {
                const auto notif = dbAddFriend(dbid(), sdCPID.id());
                fnPostNetMessage(notif);

                if(notif == AF_ACCEPTED){
                    if(auto sdCPOpt = dbLoadChatPeer(sdCPID.asU64()); sdCPOpt.has_value() && !findFriendChatPeer(sdCPID)){
                        m_sdFriendList.push_back(std::move(sdCPOpt.value()));
                    }
                    fnForwardSystemMessage(str_printf(R"###(<layout><par>%s已经添加你为好友。</par></layout>)###", to_cstr(m_name)));
                }
                return {};
            }
        case FR_REJECT:
            {
                fnPostNetMessage(AF_REJECTED);
                return {};
            }
        default:
            {
                fnPostNetMessage(AF_PENDING);
                if(dbIsFriend(sdCPID.id(), dbid())){
                    fnForwardSystemMessage(str_printf(R"###(
                    <layout>
                        <par><t color="red">%s</t>申请添加你为好友，你可以选择</par>
                        <par><event id="%s" accept="" cpid="%llu"             >同意</event></par>
                        <par><event id="%s" reject="" cpid="%llu"             >拒绝</event></par>
                        <par><event id="%s" reject="" cpid="%llu"     block="">拒绝并将对方加入黑名单</event></par>
                    </layout>
                    )###",

                    to_cstr(m_name),
                    SYS_AFRESP, to_llu(cpid().asU64()),
                    SYS_AFRESP, to_llu(cpid().asU64()),
                    SYS_AFRESP, to_llu(cpid().asU64())));
                }
                else{
                    fnForwardSystemMessage(str_printf(R"###(
                    <layout>
                        <par><t color="red">%s</t>申请添加你为好友，你可以选择</par>
                        <par><event id="%s" accept="" cpid="%llu"             >同意</event></par>
                        <par><event id="%s" accept="" cpid="%llu" addfriend="">同意并添加对方为好友</event></par>
                        <par><event id="%s" reject="" cpid="%llu"             >拒绝</event></par>
                        <par><event id="%s" reject="" cpid="%llu"     block="">拒绝并将对方加入黑名单</event></par>
                    </layout>
                    )###",

                    to_cstr(m_name),
                    SYS_AFRESP, to_llu(cpid().asU64()),
                    SYS_AFRESP, to_llu(cpid().asU64()),
                    SYS_AFRESP, to_llu(cpid().asU64()),
                    SYS_AFRESP, to_llu(cpid().asU64())));
                }
                return {};
            }
    }
}

corof::awaitable<> Player::net_CM_ACCEPTADDFRIEND(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmAAF = ClientMsg::conv<CMAcceptAddFriend>(buf);
    const SDChatPeerID sdCPID(cmAAF.cpid);

    if(sdCPID == cpid()){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    if(!dbHasPlayer(sdCPID.id())){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    const auto notif = dbAddFriend(sdCPID.id(), dbid());
    postNetMessage(SM_OK, respID);

    if(notif == AF_ACCEPTED){
        forwardNetPackage(uidf::getPlayerUID(sdCPID.id()), SM_ADDFRIENDACCEPTED, cerealf::serialize(dbLoadChatPeer(cpid().asU64()).value()));
    }

    return {};
}

corof::awaitable<> Player::net_CM_REJECTADDFRIEND(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmRAF = ClientMsg::conv<CMRejectAddFriend>(buf);
    const SDChatPeerID sdCPID(cmRAF.cpid);

    if(sdCPID == cpid()){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    if(!dbHasPlayer(sdCPID.id())){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    postNetMessage(SM_OK, respID);
    forwardNetPackage(uidf::getPlayerUID(sdCPID.id()), SM_ADDFRIENDREJECTED, cerealf::serialize(dbLoadChatPeer(cpid().asU64()).value()));
    return {};
}

corof::awaitable<> Player::net_CM_BLOCKPLAYER(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmBP = ClientMsg::conv<CMBlockPlayer>(buf);
    const SDChatPeerID sdCPID(cmBP.cpid);

    if(sdCPID == cpid()){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    if(!dbHasPlayer(sdCPID.id())){
        postNetMessage(SM_ERROR, respID);
        return {};
    }

    dbBlockPlayer(dbid(), sdCPID.id());
    postNetMessage(SM_OK, respID);
    return {};
}

corof::awaitable<> Player::net_CM_BUY(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmB = ClientMsg::conv<CMBuy>(buf);
    if(uidf::getUIDType(cmB.npcUID) != UID_NPC){
        throw fflpanic("invalid uid: {}, type: {}", cmB.npcUID, uidf::getUIDTypeCStr(cmB.npcUID));
    }

    const auto fnPostBuyError = [&cmB, this](int buyError)
    {
        SMBuyError smBE;
        std::memset(&smBE, 0, sizeof(smBE));

        smBE.npcUID = cmB.npcUID;
        smBE.itemID = cmB.itemID;
        smBE. seqID = cmB. seqID;
        smBE. error =   buyError;
        postNetMessage(SM_BUYERROR, smBE);
    };

    if(stallSelling()){
        fnPostBuyError(BUYERR_STALLSELLING);
        co_return;
    }

    if(!parserf::valid_itemcount(cmB.count)){
        fnPostBuyError(BUYERR_BADCOUNT);
        co_return;
    }

    AMBuy amB;
    std::memset(&amB, 0, sizeof(amB));

    amB.itemID = cmB.itemID;
    amB.seqID  = cmB.seqID;
    amB.count  = cmB.count;

    const auto mpk = co_await m_actorPod->send(cmB.npcUID, {AM_BUY, amB});

    switch(mpk.type()){
        case AM_BUYCOST:
            {
                uint32_t lackItemID = 0;
                const auto sdBC = cerealf::deserialize<SDBuyCost>(mpk.data(), mpk.size());

                if(cmB.itemID != sdBC.item.itemID || cmB.seqID != sdBC.item.seqID){
                    throw fflpanic("item asked and sold are not same: buyItemID = {}, buySeqID = {}, soldItemID = {}, soldSeqID = {}", cmB.itemID, cmB.seqID, sdBC.item.itemID, sdBC.item.seqID);
                }

                for(const auto &costItem: sdBC.costList){
                    if(costItem.isGold()){
                        if(m_sdItemStorage.gold < costItem.count){
                            lackItemID = costItem.itemID;
                            break;
                        }
                    }
                    else if(!hasInventoryItem(costItem.itemID, 0, costItem.count)){
                        lackItemID = costItem.itemID;
                        break;
                    }
                }

                if(lackItemID){
                    m_actorPod->post(mpk.fromAddr(), AM_ERROR);
                    fnPostBuyError(BUYERR_INSUFFCIENT);
                }
                else{
                    for(const auto &costItem: sdBC.costList){
                        if(costItem.isGold()){
                            setGold(m_sdItemStorage.gold - costItem.count);
                        }
                        else{
                            removeInventoryItem(costItem.itemID, 0, costItem.count);
                        }
                    }

                    const auto &ir = DBCOM_ITEMRECORD(sdBC.item.itemID);
                    if(!ir){
                        throw fflpanic("bad item: itemID = {}", sdBC.item.itemID);
                    }

                    if(ir.canStack()){
                        size_t doneCount = 0;
                        while(doneCount < sdBC.item.count){
                            const auto currCount = std::min<size_t>(SYS_INVGRIDMAXHOLD, sdBC.item.count - doneCount);
                            doneCount += addInventoryItem(SDItem
                            {
                                .itemID = sdBC.item.itemID,
                                .count = currCount,
                            }, false).count;
                        }
                    }
                    else{
                        addInventoryItem(sdBC.item, false);
                    }
                    m_actorPod->post(mpk.fromAddr(), AM_OK);

                    if(!ir.canStack()){
                        SMBuySucceed smBS;
                        std::memset(&smBS, 0, sizeof(smBS));

                        smBS.npcUID = mpk.from();
                        smBS.itemID = sdBC.item.itemID;
                        smBS. seqID = sdBC.item.seqID;
                        postNetMessage(SM_BUYSUCCEED, smBS);
                    }
                }
                break;
            }
        case AM_BUYERROR:
            {
                fnPostBuyError(mpk.conv<AMBuyError>().error);
                break;
            }
        default:
            {
                throw fflvalue(mpkName(mpk.type()));
            }
    }
}

corof::awaitable<> Player::net_CM_REQUESTEQUIPWEAR(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmREW = ClientMsg::conv<CMRequestEquipWear>(buf);
    const auto fnPostEquipError = [&cmREW, this](int equipError)
    {
        SMEquipWearError smEWE;
        std::memset(&smEWE, 0, sizeof(smEWE));

        smEWE.itemID = cmREW.itemID;
        smEWE.seqID = cmREW.seqID;
        smEWE.error = equipError;
        postNetMessage(SM_EQUIPWEARERROR, smEWE);
    };

    if(stallSelling()){
        fnPostEquipError(EQWERR_STALLSELLING);
        return {};
    }

    const auto &ir = DBCOM_ITEMRECORD(cmREW.itemID);
    if(!ir){
        fnPostEquipError(EQWERR_BADITEM);
        return {};
    }

    const auto wltype = to_d(cmREW.wltype);
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        fnPostEquipError(EQWERR_BADWLTYPE);
        return {};
    }

    if(!ir.canWear(wltype)){
        fnPostEquipError(EQWERR_BADWLTYPE);
        return {};
    }

    const auto itemPtr = findInventoryItem(cmREW.itemID, cmREW.seqID);
    if(!itemPtr){
        fnPostEquipError(EQWERR_NOITEM);
        return {};
    }

    if(!canWear(cmREW.itemID, wltype)){
        fnPostEquipError(EQWERR_BADWLTYPE);
        return {};
    }

    if(const auto equipError = getCombatNode(m_sdItemStorage.wear, {}, job(), level()).checkEquip(*itemPtr, job(), to_d(level())); equipError != EQWERR_NONE){
        fnPostEquipError(equipError);
        return {};
    }

    const auto item = *itemPtr; // keep a copy, removeInventoryItem() invalidates itemPtr

    const auto currItem = m_sdItemStorage.wear.getWLItem(wltype);
    setWLItem(cmREW.wltype, item);

    removeInventoryItem(item);
    dbUpdateWearItem(wltype, item);
    postNetMessage(SM_EQUIPWEAR, cerealf::serialize(SDEquipWear
    {
        .uid = UID(),
        .wltype = wltype,
        .item = item,
    }));

    // put last item into inventory
    // should I support to set it as grabbed?
    // when user finishes item switch, they usually directly put it into inventory

    if(currItem){
        addInventoryItem(currItem, false);
        triggerWLOff(wltype);
    }

    if(const auto buffIDOpt = item.getExtAttr<SDItem::EA_BUFFID_t>(); buffIDOpt.has_value() && buffIDOpt.value()){
        if(const auto pbuff = addBuff(UID(), 0, buffIDOpt.value())){
            addWLOffTrigger(wltype, [buffSeq = pbuff->buffSeq(), this]()
            {
                removeBuff(buffSeq, true);
            });
        }
    }

    return {};
}

corof::awaitable<> Player::net_CM_REQUESTEQUIPBELT(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmREB = ClientMsg::conv<CMRequestEquipBelt>(buf);
    const auto fnPostEquipError = [&cmREB, this](int equipError)
    {
        SMEquipBeltError smEBE;
        std::memset(&smEBE, 0, sizeof(smEBE));

        smEBE.itemID = cmREB.itemID;
        smEBE.seqID = cmREB.seqID;
        smEBE.error = equipError;
        postNetMessage(SM_EQUIPBELTERROR, smEBE);
    };

    if(stallSelling()){
        fnPostEquipError(EQBERR_STALLSELLING);
        return {};
    }

    const auto &ir = DBCOM_ITEMRECORD(cmREB.itemID);
    if(!ir){
        fnPostEquipError(EQBERR_BADITEM);
        return {};
    }

    if(!ir.canBelt()){
        fnPostEquipError(EQBERR_BADITEMTYPE);
        return {};
    }

    const auto slot = to_d(cmREB.slot);
    if(!(slot >= 0 && slot < 6)){
        fnPostEquipError(EQBERR_BADSLOT);
        return {};
    }

    const auto itemPtr = findInventoryItem(cmREB.itemID, cmREB.seqID);
    if(!itemPtr){
        fnPostEquipError(EQBERR_NOITEM);
        return {};
    }

    const auto item = *itemPtr; // keep a copy, removeInventoryItem() invalidates itemPtr
    const auto currItem = m_sdItemStorage.belt.list.at(slot);
    m_sdItemStorage.belt.list.at(slot) = item;

    removeInventoryItem(item);
    dbUpdateBeltItem(slot, item);
    postNetMessage(SM_EQUIPBELT, cerealf::serialize(SDEquipBelt
    {
        .slot = slot,
        .item = item,
    }));

    // put last item into inventory
    // should I support to set it as grabbed?
    // when user finishes item switch, they usually directly put it into inventory

    if(currItem){
        addInventoryItem(currItem, false);
    }

    return {};
}

corof::awaitable<> Player::net_CM_REQUESTGRABWEAR(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRGW = ClientMsg::conv<CMRequestGrabWear>(buf);
    const auto wltype = to_d(cmRGW.wltype);
    const auto fnPostGrabError = [this](int grabError)
    {
        SMGrabWearError smGWE;
        std::memset(&smGWE, 0, sizeof(smGWE));
        smGWE.error = grabError;
        postNetMessage(SM_GRABWEARERROR, smGWE);
    };

    if(stallSelling()){
        fnPostGrabError(GWERR_STALLSELLING);
        return {};
    }

    const auto currItem = m_sdItemStorage.wear.getWLItem(wltype);
    if(!currItem){
        fnPostGrabError(GWERR_NOITEM);
        return {};
    }

    // a bound item stays on until a script takes it off, see SDItem::EA_BIND
    if(currItem.getExtAttr<SDItem::EA_BIND_t>().value_or(false)){
        fnPostGrabError(GWERR_BIND);
        return {};
    }

    // server doesn not track if item is grabbed or in inventory
    // when disarms the wear item, server always put it into the inventory

    setWLItem(wltype, {});
    dbRemoveWearItem(wltype);

    const auto &addedItem = m_sdItemStorage.inventory.add(currItem, false);
    dbUpdateInventoryItem(dbid(), addedItem);

    postNetMessage(SM_GRABWEAR, cerealf::serialize(SDGrabWear
    {
        .wltype = wltype,
        .item = addedItem,
    }));

    triggerWLOff(wltype);

    return {};
}

corof::awaitable<> Player::net_CM_REQUESTGRABBELT(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRGB = ClientMsg::conv<CMRequestGrabBelt>(buf);
    const auto fnPostGrabError = [this](int grabError)
    {
        SMGrabBeltError smGBE;
        std::memset(&smGBE, 0, sizeof(smGBE));
        smGBE.error = grabError;
        postNetMessage(SM_GRABBELTERROR, smGBE);
    };

    if(stallSelling()){
        fnPostGrabError(GBERR_STALLSELLING);
        return {};
    }

    const auto currItem = m_sdItemStorage.belt.list.at(cmRGB.slot);
    if(!currItem){
        fnPostGrabError(GBERR_NOITEM);
        return {};
    }

    // server doesn not track if item is grabbed or in inventory
    // when disarms the wear item, server always put it into the inventory

    m_sdItemStorage.belt.list.at(cmRGB.slot) = {};
    dbRemoveBeltItem(cmRGB.slot);

    const auto &addedItem = m_sdItemStorage.inventory.add(currItem, false);
    dbUpdateInventoryItem(dbid(), addedItem);

    postNetMessage(SM_GRABBELT, cerealf::serialize(SDGrabBelt
    {
        .slot = to_d(cmRGB.slot),
        .item = addedItem,
    }));

    return {};
}

corof::awaitable<> Player::net_CM_REQUESTCONSUMEBELT(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        return {};
    }

    const auto cmRCB = ClientMsg::conv<CMRequestConsumeBelt>(buf);
    const auto slot = to_uz(cmRCB.slot);

    if(slot >= m_sdItemStorage.belt.list.size()){
        return {};
    }

    auto &item = m_sdItemStorage.belt.list.at(slot);
    if(!item){
        return {};
    }

    const auto &ir = DBCOM_ITEMRECORD(item.itemID);
    fflassert(ir.canBelt(), item.itemID);

    // TODO: 传送卷轴 can be put on belt but not consumable yet
    if(!(ir.isPotion() && consumePotion(item.itemID))){
        return {};
    }

    if(item.count > 1){
        item.count--;
        dbUpdateBeltItem(slot, item);
    }
    else{
        item = {};
        dbRemoveBeltItem(slot);
    }

    postNetMessage(SM_BELT, cerealf::serialize(m_sdItemStorage.belt));
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTJOINTEAM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRJT = ClientMsg::conv<CMRequestJoinTeam>(buf);
    if(!uidf::isPlayer(cmRJT.uid)){
        co_return;
    }

    if(cmRJT.uid == UID()){
        if(m_teamLeader){
            postTeamError(TEAMERR_INTEAM);
        }
        else{
            setTeamLeader(UID());
            m_teamMemberList = std::vector<uint64_t>{UID()};
            m_teamRequirement = {};
            co_await reportTeamMemberList();
        }
    }
    else if(m_teamLeader == UID()){
        if(!m_teamCandidateSet.erase(cmRJT.uid)){
            postTeamError(TEAMERR_BADCANDIDATE);
        }
        else if(const auto error = co_await addTeamMember(cmRJT.uid); error != TEAMERR_NONE){
            postTeamError(error);
        }
    }
    else if(m_teamLeader){
        postTeamError(TEAMERR_INTEAM);
    }
    else{
        SDRequestJoinTeam sdRJT
        {
            .player
            {
                .uid = UID(),
                .level = level(),
                .job = job(),
                .name = name(),
            },

            .job = job(),
            .stat = teamStat(),
        };

        for(const auto &magic: m_sdLearnedMagicList.magicList){
            sdRJT.magicIDList.push_back(magic.magicID);
        }

        switch(const auto rmpk = co_await m_actorPod->send(cmRJT.uid, {AM_REQUESTJOINTEAM, cerealf::serialize(sdRJT)}); rmpk.type()){
            case AM_OK:
                {
                    break;
                }
            case AM_TEAMERROR:
                {
                    postTeamError(rmpk.conv<AMTeamError>().error);
                    break;
                }
            default:
                {
                    postTeamError(TEAMERR_NOTEAM);
                    break;
                }
        }
    }
}

corof::awaitable<> Player::net_CM_REQUESTLEAVETEAM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRLT = ClientMsg::conv<CMRequestLeaveTeam>(buf);
    if(!uidf::isPlayer(cmRLT.uid)){
        co_return;
    }

    if(!m_teamLeader){
        co_return;
    }

    if(m_teamLeader == UID()){
        for(const auto member: m_teamMemberList){
            if(member != UID()){
                m_actorPod->post(member, AM_TEAMUPDATE);
            }
        }

        if(cmRLT.uid == UID()){
            setTeamLeader(0);
            m_teamMemberList.clear();
        }
        else{
            m_teamMemberList.erase(std::remove(m_teamMemberList.begin(), m_teamMemberList.end(), cmRLT.uid), m_teamMemberList.end());
        }

        co_await reportTeamMemberList();
    }
    else if(cmRLT.uid == UID()){
        leaveTeam(); // don't wait for leader, it can be offline
        postNetMessage(SM_TEAMMEMBERLIST, cerealf::serialize(SDTeamMemberList{}));
    }
}

corof::awaitable<> Player::net_CM_CREATETEAM(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    auto sdTR = cerealf::deserialize<SDTeamReq>(buf, bufSize);
    if(m_teamLeader){
        postTeamError(TEAMERR_INTEAM);
        co_return;
    }

    if(!sdTR.valid()){
        postTeamError(TEAMERR_BADREQUIREMENT);
        co_return;
    }

    setTeamLeader(UID());
    m_teamMemberList = std::vector<uint64_t>{UID()};
    m_teamRequirement = std::move(sdTR);
    co_await reportTeamMemberList();
}

corof::awaitable<> Player::net_CM_QUERYTEAMINFO(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQTI = ClientMsg::conv<CMQueryTeamInfo>(buf);
    if(!uidf::isPlayer(cmQTI.uid) || cmQTI.uid == UID() || !getInViewCOPtr(cmQTI.uid)){
        co_return;
    }

    switch(const auto rmpk = co_await m_actorPod->send(cmQTI.uid, AM_QUERYTEAMINFO); rmpk.type()){
        case AM_TEAMINFO:
            {
                postNetMessage(SM_TEAMINFO, static_cast<const void *>(rmpk.data()), rmpk.size());
                break;
            }
        default:
            {
                break;
            }
    }
}

corof::awaitable<> Player::net_CM_TRANSFERTEAMLEADER(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmTTL = ClientMsg::conv<CMTransferTeamLeader>(buf);
    if(m_teamLeader != UID()){
        postTeamError(TEAMERR_NOTLEADER);
        co_return;
    }

    if(cmTTL.uid == UID() || !std::ranges::contains(m_teamMemberList, cmTTL.uid)){
        postTeamError(TEAMERR_TRANSFERLEADER);
        co_return;
    }

    switch(const auto rmpk = co_await m_actorPod->send(cmTTL.uid, {AM_TRANSFERTEAMLEADER, cerealf::serialize(SDTransferTeamLeader
    {
        .memberList = m_teamMemberList,
        .req = m_teamRequirement,
    })}); rmpk.type()){
        case AM_OK:
            {
                // new leader also posts AM_TEAMUPDATE to refresh this player's client
                // keep m_teamMemberList as the member copy, AM_TEAMUPDATE can arrive before this
                setTeamLeader(cmTTL.uid);
                m_teamRequirement = {};
                break;
            }
        default:
            {
                postTeamError(TEAMERR_TRANSFERLEADER);
                break;
            }
    }
}

corof::awaitable<> Player::net_CM_SETFOLLOWTEAMLEADER(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    m_followTeamLeader = ClientMsg::conv<CMSetFollowTeamLeader>(buf).follow;
    return {};
}

corof::awaitable<> Player::net_CM_SETTEAMREQUIREMENT(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    auto sdTR = cerealf::deserialize<SDTeamReq>(buf, bufSize);
    if(m_teamLeader != UID()){
        postTeamError(TEAMERR_NOTLEADER);
        co_return;
    }

    if(!sdTR.valid()){
        postTeamError(TEAMERR_BADREQUIREMENT);
        co_return;
    }

    m_teamRequirement = std::move(sdTR);
    postTeamUpdate();
    co_await reportTeamMemberList();
}

corof::awaitable<> Player::net_CM_DROPITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        return {};
    }

    const auto cmDI = ClientMsg::conv<CMDropItem>(buf);
    auto dropItem = [&cmDI, this]() -> SDItem
    {
        if(const auto singleItem = findInventoryItem(cmDI.itemID, cmDI.seqID)){
            return *singleItem;
        }

        if(hasInventoryItem(cmDI.itemID, cmDI.seqID, cmDI.count)){
            return SDItem
            {
                .itemID = cmDI.itemID,
                .seqID = cmDI.seqID,
                .count = to_uz(cmDI.count),
            };
        }

        return {};
    }();

    fflassert(dropItem);
    removeInventoryItem(dropItem);

    m_actorPod->post(mapUID(), {AM_DROPITEMLIST, cerealf::serialize(SDDropItemList
    {
        .x = X(),
        .y = Y(),
        .itemList {std::move(dropItem)},
    })});

    return {};
}

corof::awaitable<> Player::net_CM_CONSUMEITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        return {};
    }

    const auto cmCI = ClientMsg::conv<CMConsumeItem>(buf);
    fflassert((SDItem
    {
        .itemID = cmCI.itemID,
        .seqID = cmCI.seqID,
        .count = to_uz(cmCI.count),
    }));

    const auto &ir = DBCOM_ITEMRECORD(cmCI.itemID);
    fflassert(ir);

    if(const auto itemPtr = findInventoryItem(cmCI.itemID, cmCI.seqID); !itemPtr || itemPtr->count < to_uz(cmCI.count)){
        return {};
    }

    bool consumed = false;
    if(ir.isBook()){
        consumed = consumeBook(cmCI.itemID);
    }
    else if(ir.isPotion()){
        consumed = consumePotion(cmCI.itemID);
    }
    else{
        // TODO
    }

    if(consumed){
        removeInventoryItem(cmCI.itemID, cmCI.seqID, cmCI.count);
    }

    return {};
}

corof::awaitable<> Player::net_CM_MAKEITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        return {};
    }

    const auto cmMI = ClientMsg::conv<CMMakeItem>(buf);
    if(!parserf::valid_itemcount(cmMI.count)){
        return {};
    }

    const auto &ir = DBCOM_ITEMRECORD(cmMI.itemID);
    if(!ir){
        return {};
    }

    if(ir.isGold()){
        addGold(cmMI.count);
        return {};
    }

    size_t done = 0;
    while(done < cmMI.count){
        const SDItem item
        {
            .itemID = cmMI.itemID,
            .count = ir.canStack() ? std::min<size_t>(SYS_INVGRIDMAXHOLD, cmMI.count - done) : to_uz(1),
        };

        fflassert(item, item.itemID, item.count);
        addInventoryItem(item, false);

        done += item.count;
    }

    return {};
}

corof::awaitable<> Player::net_CM_SETMAGICKEY(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmSMK = ClientMsg::conv<CMSetMagicKey>(buf);
    if(SDMagicKeyList::validKey(cmSMK.key)){
        dbUpdateMagicKey(cmSMK.magicID, cmSMK.key);
    }
    return {};
}

corof::awaitable<> Player::net_CM_SETRUNTIMECONFIG(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmSRC = ClientMsg::conv<CMSetRuntimeConfig>(buf);

    fflassert(cmSRC.type >= RTCFG_BEGIN, cmSRC.type);
    fflassert(cmSRC.type <  RTCFG_END  , cmSRC.type);

    if(m_sdPlayerConfig.runtimeConfig.setConfig(cmSRC.keyBuf.to_str(), cmSRC.valueBuf.to_str())){
        dbUpdateRuntimeConfig();
    }

    return {};
}

corof::awaitable<> Player::net_CM_CLIENTPLATFORM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmCP = ClientMsg::conv<CMClientPlatform>(buf);

    fflassert(cmCP.platform >= PLATFORM_BEGIN, to_d(cmCP.platform));
    fflassert(cmCP.platform <  PLATFORM_END  , to_d(cmCP.platform));

    m_clientPlatform = cmCP.platform;
    return {};
}

corof::awaitable<> Player::net_CM_MOUNT(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmM = ClientMsg::conv<CMMount>(buf);
    if(!cmM.mount){
        setOnHorse(false);
        return {};
    }

    if(onHorse()){
        return {};
    }

    if(m_sdHealth.dead()){
        postMountError(MNTERR_DEAD);
        return {};
    }

    if(m_horse == HORSE_NONE){
        postMountError(MNTERR_NOHORSE);
        return {};
    }

    if(stallSelling()){
        postMountError(MNTERR_STALLSELLING);
        return {};
    }

    // mount only when standing, the client checks it too
    if(!m_cmActionQueue.empty()){
        postMountError(MNTERR_BUSY);
        return {};
    }

    setOnHorse(true);
    return {};
}

bool Player::hasAdminAuth(std::string_view adminKey) const
{
    if(uidf::isGM(UID())){
        return true;
    }

    const auto &expected = g_server->argParser->masterConfig().adminKey;
    if(expected.size() != SYS_ADMINKEYSIZE || adminKey.size() != SYS_ADMINKEYSIZE){
        return false;
    }

    uint8_t diff = 0;
    for(size_t i = 0; i < expected.size(); ++i){
        diff |= static_cast<uint8_t>(expected[i]) ^ static_cast<uint8_t>(adminKey[i]);
    }
    return diff == 0;
}

corof::awaitable<> Player::net_CM_STOPSERVER(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    // no reply if the stop starts, SM_SERVERSTOPPING comes to every client
    const auto fnStopServerError = [this](int error)
    {
        SMStopServerError smSSE;
        std::memset(&smSSE, 0, sizeof(smSSE));

        smSSE.error = to_u8(error);
        postNetMessage(SM_STOPSERVERERROR, smSSE);
    };

    const auto cmSS = ClientMsg::conv<CMStopServer>(buf, bufSize);
    if(!hasAdminAuth(cmSS.adminKey.as_sv())){
        fnStopServerError(STOPERR_NOTGM);
        return {};
    }

    if(g_server->stopRequested()){
        fnStopServerError(STOPERR_STOPPING);
        return {};
    }

    if(uidf::isGM(UID())){
        g_server->addLog(LOGTYPE_INFO, "GM %s requested server stop", to_cstr(name()));
    }
    else{
        g_server->addLog(LOGTYPE_INFO, "Player %s requested server stop with admin key", to_cstr(name()));
    }

    if(!g_server->requestStop()){
        fnStopServerError(STOPERR_FAILED);
    }
    return {};
}

void Player::postServerStatus()
{
    SDServerStatus sdSS
    {
        .uptime = g_server->uptime(),
        .playerCount = g_server->actorPool->countActors(UID_PLY),
        .monsterCount = g_server->actorPool->countActors(UID_MON),
        .lanDiscoverable = g_server->actorPool->lanDiscoverable(),
    };

    if(const auto *configHolder = g_server->configHolder){
        const auto config = configHolder->get();
        sdSS.experienceRate = config.experienceRate;
        sdSS.dropRate       = config.dropRate;
        sdSS.goldRate       = config.goldRate;
    }
    else if(g_server->argParser){
        const auto &config = g_server->argParser->masterConfig();
        sdSS.experienceRate = config.experienceRate;
        sdSS.dropRate       = config.dropRate;
        sdSS.goldRate       = config.goldRate;
    }

    postNetMessage(SM_SERVERSTATUS, cerealf::serialize(sdSS));
}

corof::awaitable<> Player::net_CM_QUERYSERVERSTATUS(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    const auto cmQSS = ClientMsg::conv<CMQueryServerStatus>(buf, bufSize);
    const auto fnSendError = [this](uint8_t error)
    {
        SMServerStatusError smSSE;
        std::memset(&smSSE, 0, sizeof(smSSE));

        smSSE.error = error;
        postNetMessage(SM_SERVERSTATUSERROR, smSSE);
    };

    if(!hasAdminAuth(cmQSS.adminKey.as_sv())){
        fnSendError(SVRSTSERR_UNAUTHORIZED);
        return {};
    }

    if(!g_server->actorPool){
        fnSendError(SVRSTSERR_FAILED);
        return {};
    }

    postServerStatus();
    return {};
}

corof::awaitable<> Player::net_CM_SETLANDISCOVERABLE(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    const auto cmSLD = ClientMsg::conv<CMSetLanDiscoverable>(buf, bufSize);
    const auto fnSendError = [this](uint8_t error)
    {
        SMSetLanDiscoverableError smE;
        std::memset(&smE, 0, sizeof(smE));

        smE.error = error;
        postNetMessage(SM_SETLANDISCOVERABLEERROR, smE);
    };

    if(!hasAdminAuth(cmSLD.adminKey.as_sv())){
        fnSendError(LANDISCERR_UNAUTHORIZED);
        return {};
    }

    if(!g_server->actorPool){
        fnSendError(LANDISCERR_FAILED);
        return {};
    }

    const bool discoverable = cmSLD.discoverable != 0;
    if(!g_server->actorPool->setLanDiscoverable(discoverable)){
        fnSendError(LANDISCERR_FAILED);
        return {};
    }

    if(uidf::isGM(UID())){
        g_server->addLog(LOGTYPE_INFO, "GM %s requested LAN discovery %s", to_cstr(name()), discoverable ? "enable" : "disable");
    }
    else{
        g_server->addLog(LOGTYPE_INFO, "Player %s requested LAN discovery %s with admin key", to_cstr(name()), discoverable ? "enable" : "disable");
    }

    postServerStatus();
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTLATESTCHATMESSAGE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRLCM = ClientMsg::conv<CMRequestLatestChatMessage>(buf);
    if(!cmRLCM.cpidList.empty()){
        postNetMessage(SM_CHATMESSAGELIST, cerealf::serialize(dbRetrieveLatestChatMessage(dbid(), as_span(cmRLCM.cpidList.data, cmRLCM.cpidList.size), cmRLCM.limitCount, cmRLCM.includeSend, cmRLCM.includeRecv)));
    }

    return {};
}

corof::awaitable<> Player::net_CM_QUERYRANKING(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQR = ClientMsg::conv<CMQueryRanking>(buf);
    fflassert(cmQR.type < RANKING_END, cmQR.type);

    SDRankingList sdRL;
    sdRL.type = cmQR.type;

    constexpr int limit = 100;
    const char *orderBy = (cmQR.type == RANKING_GOLD) ? "fld_gold" : "fld_exp";

    auto query = g_server->dbPod->createQuery(
        u8R"###( select fld_dbid, fld_name, fld_exp, fld_gold from tbl_char order by %s desc limit %d )###",
        orderBy, limit);

    while(query.executeStep()){
        sdRL.entries.push_back(SDRankingEntry
        {
            .dbid  = check_cast<uint32_t>(query.getColumn("fld_dbid").getInt64()),
            .level = std::get<0>(SYS_LEVEL(check_cast<size_t>(query.getColumn("fld_exp").getInt64()))),
            .gold  = check_cast<uint64_t>(query.getColumn("fld_gold").getInt64()),
            .name  = query.getColumn("fld_name").getString(),
        });
    }

    postNetMessage(SM_RANKINGLIST, cerealf::serialize(sdRL));
    return {};
}

corof::awaitable<> Player::net_CM_CLAIMDELIVERY(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmCD = ClientMsg::conv<CMClaimDelivery>(buf);
    if(cmCD.record.size != SYS_DELIVERYRECORDSIZE){
        postNetMessage(SM_CLAIMDELIVERYERROR, SMClaimDeliveryError{.error = to_u8(CDERR_INVALID_RECORD)}, respID);
        return {};
    }

    try{
        if(const auto error = claimDelivery(cmCD.record.to_str()); error.has_value()){
            postNetMessage(SM_CLAIMDELIVERYERROR, SMClaimDeliveryError{.error = to_u8(error.value())}, respID);
        }
        else{
            postNetMessage(SM_OK, respID);
        }
    }
    catch(...){
        postNetMessage(SM_CLAIMDELIVERYERROR, SMClaimDeliveryError{.error = to_u8(CDERR_UNKNOWN_ERROR)}, respID);
    }
    return {};
}

corof::awaitable<> Player::net_CM_CREATECHATGROUP(uint8_t, const uint8_t *buf, size_t, uint64_t respID)
{
    const auto cmCCG = ClientMsg::conv<CMCreateChatGroup>(buf);
    const auto sdBuf = cerealf::serialize(dbCreateChatGroup(dbid(), cmCCG.name.as_sv().data(), as_span(cmCCG.list.data, cmCCG.list.size)));

    for(const auto memberDBID: as_span<uint32_t>(cmCCG.list.data, cmCCG.list.size)){
        if(memberDBID != dbid()){
            forwardNetPackage(uidf::getPlayerUID(memberDBID), SM_CREATECHATGROUP, sdBuf);
        }
    }

    postNetMessage(SM_CREATECHATGROUPOK, sdBuf, respID);
    return {};
}

corof::awaitable<> Player::net_CM_REQUESTDIRECTTRADE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        postDirectTradeError(DTRADEERR_STALLSELLING);
        return {};
    }

    const auto cmRDT = ClientMsg::conv<CMRequestDirectTrade>(buf);

    if(!uidf::isPlayer(cmRDT.uid) || cmRDT.uid == UID()){
        postDirectTradeError(DTRADEERR_BADTARGET);
        return {};
    }

    if(!SDRuntimeConfig_getConfig<RTCFG_允许交易>(m_sdPlayerConfig.runtimeConfig)){
        postDirectTradeError(DTRADEERR_NOTALLOWED);
        return {};
    }

    if(!SDRuntimeConfig_getConfig<RTCFG_允许交易>(dbGetRuntimeConfig(uidf::getPlayerDBID(cmRDT.uid)))){
        postDirectTradeError(DTRADEERR_TARGETNOTALLOWED);
        return {};
    }

    if(m_sdHealth.dead()){
        postDirectTradeError(DTRADEERR_DEAD);
        return {};
    }

    if(directTradeBusy()){
        postDirectTradeError(DTRADEERR_BUSY);
        return {};
    }

    if(!getInViewCOPtr(cmRDT.uid)){
        postDirectTradeError(DTRADEERR_TOOFAR);
        return {};
    }

    m_directTradeStarted = false;
    m_directTradeOffer.clear();
    m_directTradePeerOffer.clear();
    m_directTradePeerOffer.uid = cmRDT.uid;

    SMRequestDirectTrade smRDT;
    std::memset(&smRDT, 0, sizeof(smRDT));

    smRDT.uid = UID();
    smRDT.name.assign(name());
    forwardNetPackage(cmRDT.uid, SM_REQUESTDIRECTTRADE, smRDT);
    return {};
}

corof::awaitable<> Player::net_CM_RESPONDDIRECTTRADE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRDT = ClientMsg::conv<CMRespondDirectTrade>(buf);
    if(!uidf::isPlayer(cmRDT.uid) || cmRDT.uid == UID()){
        co_return;
    }

    const auto fnRejectTrade = [this, uid = cmRDT.uid](int error)
    {
        AMDirectTradeError amDTE;
        std::memset(&amDTE, 0, sizeof(amDTE));

        amDTE.error = to_u8(error);
        m_actorPod->post(uid, {AM_REJECTDIRECTTRADE, amDTE});
    };

    if(!to_bool(cmRDT.accept)){
        fnRejectTrade(DTRADEERR_REJECTED);
        co_return;
    }

    if(!SDRuntimeConfig_getConfig<RTCFG_允许交易>(m_sdPlayerConfig.runtimeConfig)){
        fnRejectTrade(DTRADEERR_TARGETNOTALLOWED);
        co_return;
    }

    if(m_sdHealth.dead()){
        fnRejectTrade(DTRADEERR_TARGETDEAD);
        co_return;
    }

    // selling player can't update or commit a trade
    if(directTradeBusy() || stallSelling()){
        fnRejectTrade(DTRADEERR_TARGETBUSY);
        co_return;
    }

    if(!getInViewCOPtr(cmRDT.uid)){
        fnRejectTrade(DTRADEERR_TOOFAR);
        co_return;
    }

    m_directTradeStarted = false;
    m_directTradeOffer.clear();
    m_directTradePeerOffer.clear();
    m_directTradePeerOffer.uid = cmRDT.uid;

    AMDirectTradePeer amDTP;
    std::memset(&amDTP, 0, sizeof(amDTP));

    amDTP.name.assign(name());
    const auto rmpk = co_await m_actorPod->send(cmRDT.uid, {AM_ACCEPTDIRECTTRADE, amDTP});

    switch(rmpk.type()){
        case AM_STARTDIRECTTRADE:
            {
                if(m_directTradePeerOffer.uid != rmpk.from() || m_directTradeStarted){
                    m_actorPod->post(cmRDT.uid, AM_CANCELDIRECTTRADE);
                    co_return;
                }

                if(m_sdHealth.dead() || !getInViewCOPtr(rmpk.from())){
                    clearDirectTrade();
                    m_actorPod->post(cmRDT.uid, AM_CANCELDIRECTTRADE);
                    postDirectTradeError(m_sdHealth.dead() ? DTRADEERR_DEAD : DTRADEERR_TOOFAR);
                    co_return;
                }

                startDirectTrade();

                const auto amSDT = rmpk.conv<AMDirectTradePeer>();
                SMStartDirectTrade smSDT;
                std::memset(&smSDT, 0, sizeof(smSDT));

                smSDT.uid = rmpk.from();
                smSDT.name.assign(amSDT.name.as_sv());
                postNetMessage(SM_STARTDIRECTTRADE, smSDT);
                co_return;
            }
        case AM_CANCELDIRECTTRADE:
            {
                if(m_directTradePeerOffer.uid == rmpk.from() && !m_directTradeStarted){
                    clearDirectTrade();
                }
                co_return;
            }
        case AM_BADACTORPOD:
            {
                if(m_directTradePeerOffer.uid == cmRDT.uid && !m_directTradeStarted){
                    clearDirectTrade();
                    postDirectTradeError(DTRADEERR_OFFLINE);
                }
                co_return;
            }
        default:
            {
                throw fflvalue(rmpk.str(UID()));
            }
    }
}

corof::awaitable<> Player::net_CM_UPDATEDIRECTTRADE(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    if(stallSelling()){
        postDirectTradeError(DTRADEERR_STALLSELLING);
        return {};
    }

    const auto sdDTOR = cerealf::deserialize<SDDirectTradeOfferRequest>(buf, bufSize);
    if(sdDTOR.uid != m_directTradePeerOffer.uid || !m_directTradeStarted){
        return {};
    }

    if(m_directTradeOffer.confirmed){
        postDirectTradeError(DTRADEERR_LOCKED);
        postNetMessage(SM_UPDATEDIRECTTRADE, cerealf::serialize(m_directTradeOffer));
        return {};
    }

    if(m_sdHealth.dead() || !getInViewCOPtr(sdDTOR.uid)){
        postDirectTradeError(m_sdHealth.dead() ? DTRADEERR_DEAD : DTRADEERR_TOOFAR);
        cancelDirectTrade();
        return {};
    }

    if(sdDTOR.gold > gold()){
        postDirectTradeError(DTRADEERR_BADGOLD);
        return {};
    }

    const auto fnMatchCurrOffer = [&sdDTOR, this]()
    {
        if((sdDTOR.gold != m_directTradeOffer.gold) || (sdDTOR.itemList.size() != m_directTradeOffer.itemList.size())){
            return false;
        }

        for(size_t i = 0; i < sdDTOR.itemList.size(); ++i){
            const auto &updatedItem =             sdDTOR.itemList.at(i);
            const auto &currentItem = m_directTradeOffer.itemList.at(i);

            if(false
                    || updatedItem.itemID != currentItem.itemID
                    || updatedItem.seqID  != currentItem.seqID
                    || updatedItem.count  != currentItem.count){
                return false;
            }
        }
        return true;
    };

    if(m_directTradeOffer.locked && (!sdDTOR.locked || !fnMatchCurrOffer())){
        postDirectTradeError(DTRADEERR_LOCKED);
        postNetMessage(SM_UPDATEDIRECTTRADE, cerealf::serialize(m_directTradeOffer));
        return {};
    }

    SDDirectTradeOffer offer
    {
        .uid = UID(),
        .gold = sdDTOR.gold,
        .locked = sdDTOR.locked,
        .confirmed = false,
    };

    offer.itemList.reserve(sdDTOR.itemList.size());
    std::unordered_set<uint64_t> itemSeqIDSet;

    for(const auto &updatedItem: sdDTOR.itemList){
        const auto &ir = DBCOM_ITEMRECORD(updatedItem.itemID);
        if(false
                || !ir
                || ir.isGold()
                || updatedItem.seqID == 0
                || updatedItem.count == 0
                || !itemSeqIDSet.insert(updatedItem.itemIDSeq()).second){
            postDirectTradeError(DTRADEERR_BADOFFER);
            return {};
        }

        const auto inventoryItem = findInventoryItem(updatedItem.itemID, updatedItem.seqID);
        if(!inventoryItem || updatedItem.count > inventoryItem->count){
            postDirectTradeError(DTRADEERR_BADOFFER);
            return {};
        }

        auto offeredItem = *inventoryItem;
        offeredItem.count = updatedItem.count;
        offer.itemList.push_back(std::move(offeredItem));
    }

    m_directTradeOffer = std::move(offer);
    const auto offerBuf = cerealf::serialize(m_directTradeOffer);

    postNetMessage(SM_UPDATEDIRECTTRADE, offerBuf);
    m_actorPod->post(sdDTOR.uid, {AM_UPDATEDIRECTTRADE, offerBuf});
    return {};
}

corof::awaitable<> Player::net_CM_COMMITDIRECTTRADE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    if(stallSelling()){
        postDirectTradeError(DTRADEERR_STALLSELLING);
        return {};
    }

    const auto cmCDT = ClientMsg::conv<CMCommitDirectTrade>(buf);
    if(cmCDT.uid != m_directTradePeerOffer.uid || !m_directTradeStarted){
        return {};
    }

    if(!directTradeReady()){
        postDirectTradeError(DTRADEERR_NOTREADY);
        return {};
    }

    if(m_sdHealth.dead() || !getInViewCOPtr(m_directTradePeerOffer.uid)){
        postDirectTradeError(m_sdHealth.dead() ? DTRADEERR_DEAD : DTRADEERR_TOOFAR);
        cancelDirectTrade();
        return {};
    }

    if(m_directTradeOffer.confirmed){
        return {};
    }

    m_directTradeOffer.confirmed = true;
    const auto offerBuf = cerealf::serialize(m_directTradeOffer);

    postNetMessage(SM_UPDATEDIRECTTRADE, offerBuf);
    m_actorPod->post(m_directTradePeerOffer.uid, {AM_UPDATEDIRECTTRADE, offerBuf});

    if(directTradeCoordinator() && directTradeConfirmed()){
        commitDirectTrade();
    }
    return {};
}

corof::awaitable<> Player::net_CM_CANCELDIRECTTRADE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmCDT = ClientMsg::conv<CMCancelDirectTrade>(buf);
    if(cmCDT.uid == m_directTradePeerOffer.uid){
        cancelDirectTrade();
    }
    return {};
}

corof::awaitable<> Player::net_CM_ADDSTALLITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmASI = ClientMsg::conv<CMAddStallItem>(buf);
    const auto error = [&cmASI, this]() -> int
    {
        if(stallSelling()){
            return STALLERR_SELLING;
        }

        if(m_sdHealth.dead()){
            return STALLERR_DEAD;
        }

        if(directTradeBusy()){
            return STALLERR_BUSY;
        }

        if(!parserf::valid_price(cmASI.price)){
            return STALLERR_BADPRICE;
        }

        if(!(DBCOM_ITEMRECORD(cmASI.itemID) && cmASI.seqID > 0)){
            return STALLERR_BADITEM;
        }

        const auto itemPtr = findInventoryItem(cmASI.itemID, cmASI.seqID);
        if(!itemPtr || itemPtr->isGold()){
            return STALLERR_BADITEM;
        }

        const auto item = *itemPtr; // keep a copy, remove() invalidates itemPtr
        if(const auto result = dbAddStallItem(dbid(), item, cmASI.price); !result.has_value()){
            return result.error();
        }

        const auto [removedCount, removedSeqID, removedItemPtr] = m_sdItemStorage.inventory.remove(item.itemID, item.seqID, item.count, true);
        fflassert(removedCount == item.count, removedCount, item.count);
        fflassert(removedSeqID == item.seqID, removedSeqID, item.seqID);
        fflassert(!removedItemPtr);

        reportRemoveItem(item.itemID, item.seqID, item.count);
        return STALLERR_NONE;
    }();

    if(error != STALLERR_NONE){
        postStallError(error);
    }

    reloadStall();
    return {};
}

corof::awaitable<> Player::net_CM_REMOVESTALLITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRSI = ClientMsg::conv<CMRemoveStallItem>(buf);

    // trade peer may apply a committed inventory snapshot later, which would drop the returned item
    if(directTradeBusy()){
        postStallError(STALLERR_BUSY);
        return {};
    }

    auto inventory = m_sdItemStorage.inventory;
    if(const auto result = dbRemoveStallItem(dbid(), inventory, cmRSI.itemID, cmRSI.seqID); result.has_value()){
        m_sdItemStorage.inventory = std::move(inventory);
        reportUpdateItem(result.value());
    }
    else{
        postStallError(result.error());
    }

    reloadStall();
    return {};
}

corof::awaitable<> Player::net_CM_STARTSTALL(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmSS = ClientMsg::conv<CMStartStall>(buf);
    const auto error = [&cmSS, this]() -> int
    {
        if(stallSelling()){
            return STALLERR_SELLING;
        }

        if(m_sdHealth.dead()){
            return STALLERR_DEAD;
        }

        if(directTradeBusy()){
            return STALLERR_BUSY;
        }

        // TODO stall should be allowed in safe zone only, but no safe zone is configurable yet
        // only base map supported, buyer distance check uses mapID
        if(!uidf::isBaseMap(mapUID())){
            return STALLERR_NOTALLOWED;
        }

        if(m_sdStall.empty()){
            return STALLERR_EMPTY;
        }

        if(cmSS.name.size == 0 || cmSS.name.size >= cmSS.name.capacity()){
            return STALLERR_BADNAME;
        }

        const auto name = cmSS.name.to_str();
        if(!utf8f::valid(name)){
            return STALLERR_BADNAME;
        }

        m_sdStall.name = name;
        if(!dbStartStall(dbid(), name, mapID(), X(), Y())){
            return STALLERR_DBFAILED;
        }

        dbUpdateMapGLoc();
        return STALLERR_NONE;
    }();

    if(error != STALLERR_NONE){
        postStallError(error);
    }

    reloadStall();

    if(stallSelling()){
        setOnHorse(false);
        const auto stand = makeActionStand();
        dispatchAction(stand);
        reportAction(UID(), mapUID(), stand);
    }
    return {};
}

corof::awaitable<> Player::net_CM_CLOSESTALL(uint8_t, const uint8_t *, size_t, uint64_t)
{
    if(directTradeBusy()){
        postStallError(STALLERR_BUSY);
        return {};
    }

    closeStall();
    return {};
}

corof::awaitable<> Player::net_CM_QUERYSTALL(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQS = ClientMsg::conv<CMQueryStall>(buf);
    if(cmQS.dbid == 0 || cmQS.dbid > SYS_MAXDBID){
        co_return;
    }

    // buyer can only see an open stall
    // a stall not selling is reported as selling = false, without its items
    auto stall = dbLoadStall(cmQS.dbid).value_or(SDStall{});
    stall.dbid = cmQS.dbid;

    if(!stall.selling){
        stall.clear();
        stall.dbid = cmQS.dbid;
    }
    postNetMessage(SM_QUERYSTALLOK, cerealf::serialize(stall));
}

corof::awaitable<> Player::net_CM_BUYSTALLITEM(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmBSI = ClientMsg::conv<CMBuyStallItem>(buf);
    const auto error = [&cmBSI, this]() -> int
    {
        if(m_sdHealth.dead()){
            return STALLERR_DEAD;
        }

        if(directTradeBusy()){
            return STALLERR_BUSY;
        }

        if(!uidf::isBaseMap(mapUID())){
            return STALLERR_NOTALLOWED;
        }

        // stall lives with its seller actor, a leftover stall row of a crashed server can't be bought
        if(!g_server->actorPool->checkUIDExist(uidf::getPlayerUID(cmBSI.sellerDBID))){
            return STALLERR_NOTSELLING;
        }

        auto inventory = m_sdItemStorage.inventory;
        auto result = dbBuyStallItem(dbid(), inventory, cmBSI.sellerDBID, mapID(), X(), Y(), cmBSI.itemID, cmBSI.seqID, cmBSI.count, cmBSI.price);

        if(!result.has_value()){
            return result.error();
        }

        m_sdItemStorage.inventory = std::move(inventory);
        setGold(result->buyerGold);
        reportUpdateItem(result->buyerItem);

        const auto sellerUID = uidf::getPlayerUID(cmBSI.sellerDBID);
        forwardNetPackage(sellerUID, SM_CHATMESSAGELIST, cerealf::serialize(SDChatMessageList
        {
            std::move(result->sellerMessage),
        }));

        // seller reloads its stall, closes it if sold out
        AMStallSold amSS;
        std::memset(&amSS, 0, sizeof(amSS));

        amSS.sellerDBID = cmBSI.sellerDBID;
        m_actorPod->post(sellerUID, {AM_STALLSOLD, amSS});
        return STALLERR_NONE;
    }();

    if(error != STALLERR_NONE){
        postStallError(error);
    }

    // always refresh buyer's view of the stall
    CMQueryStall cmQS;
    std::memset(&cmQS, 0, sizeof(cmQS));

    cmQS.dbid = cmBSI.sellerDBID;
    co_await net_CM_QUERYSTALL(CM_QUERYSTALL, reinterpret_cast<const uint8_t *>(&cmQS), sizeof(cmQS), 0);
}

corof::awaitable<> Player::net_CM_QUERYPLAYERGUILD(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmQPG = ClientMsg::conv<CMQueryPlayerGuild>(buf);
    if(cmQPG.dbid == 0 || cmQPG.dbid > SYS_MAXDBID){
        return {};
    }

    postNetMessage(SM_PLAYERGUILD, cerealf::serialize(buildPlayerGuild(cmQPG.dbid, (cmQPG.dbid == dbid()) ? m_guild : dbLoadGuildMembership(cmQPG.dbid))));
    return {};
}

corof::awaitable<> Player::net_CM_QUERYGUILDINFO(uint8_t, const uint8_t *, size_t, uint64_t)
{
    postGuildInfo();
    return {};
}

corof::awaitable<> Player::net_CM_INVITEGUILDMEMBER(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmIGM = ClientMsg::conv<CMInviteGuildMember>(buf);
    const auto memberDBID = dbFindCharDBID(cmIGM.name.to_str());

    const auto error = [memberDBID, this]() -> int
    {
        if(!m_guild){
            return GUILDERR_NOGUILD;
        }

        if(m_guild->rank != GUILDRANK_LEADER){
            return GUILDERR_NOTLEADER;
        }

        if(!memberDBID){
            return GUILDERR_NOPLAYER;
        }

        if(!SDRuntimeConfig_getConfig<RTCFG_允许加入行会>(dbGetRuntimeConfig(memberDBID))){
            return GUILDERR_TARGETNOTALLOWED;
        }
        return dbInviteGuildMember(dbid(), memberDBID);
    }();

    if(error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    postSystemMessage(memberDBID, str_printf(R"###(
    <layout>
        <par>你被<t color="red">%s</t>邀请加入<t color="red">%s</t>行会，你可以选择</par>
        <par><event id="%s" accept="" guild="%llu">同意</event></par>
        <par><event id="%s" reject="" guild="%llu">拒绝</event></par>
    </layout>
    )###",

    to_cstr(m_name),
    m_guild->guildName.c_str(),
    SYS_GIRESP, to_llu(m_guild->guildID),
    SYS_GIRESP, to_llu(m_guild->guildID)));
    return {};
}

corof::awaitable<> Player::net_CM_RESPONDGUILDINVITE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmRGI = ClientMsg::conv<CMRespondGuildInvite>(buf);
    if(!to_bool(cmRGI.accept)){
        if(const auto inviter = dbRejectGuildInvite(dbid(), cmRGI.guildID); inviter.has_value()){
            postSystemMessage(inviter.value(), str_printf(R"###(<layout><par><t color="red">%s</t>拒绝了你的行会邀请。</par></layout>)###", to_cstr(m_name)));
        }
        else{
            postGuildError(GUILDERR_NOINVITE);
        }
        return {};
    }

    if(const auto error = dbAcceptGuildInvite(dbid(), cmRGI.guildID); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    updateGuild(dbLoadGuildMemberList(cmRGI.guildID));
    return {};
}

corof::awaitable<> Player::net_CM_LEAVEGUILD(uint8_t, const uint8_t *, size_t, uint64_t)
{
    const auto guildID = m_guild ? m_guild->guildID : 0;
    if(const auto error = dbLeaveGuild(dbid()); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    updateGuild(dbLoadGuildMemberList(guildID));
    return {};
}

corof::awaitable<> Player::net_CM_KICKGUILDMEMBER(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmKGM = ClientMsg::conv<CMKickGuildMember>(buf);
    if(const auto error = dbKickGuildMember(dbid(), cmKGM.dbid); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    auto dbidList = dbLoadGuildMemberList(dbLoadGuildID(dbid()));
    dbidList.push_back(cmKGM.dbid);

    updateGuild(dbidList);
    return {};
}

corof::awaitable<> Player::net_CM_TRANSFERGUILDLEADER(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmTGL = ClientMsg::conv<CMTransferGuildLeader>(buf);
    if(const auto error = dbTransferGuildLeader(dbid(), cmTGL.dbid); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    updateGuild(dbLoadGuildMemberList(dbLoadGuildID(dbid())));
    return {};
}

corof::awaitable<> Player::net_CM_DISBANDGUILD(uint8_t, const uint8_t *, size_t, uint64_t)
{
    if(const auto result = dbDisbandGuild(dbid()); result.has_value()){
        updateGuild(result.value());
    }
    else{
        postGuildError(result.error());
    }
    return {};
}

corof::awaitable<> Player::net_CM_SETGUILDNOTICE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmSGN = ClientMsg::conv<CMSetGuildNotice>(buf);

    auto notice = cmSGN.notice.to_str();
    std::erase(notice, '\r');

    if(const auto error = dbSetGuildNotice(dbid(), notice); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    updateGuild(dbLoadGuildMemberList(dbLoadGuildID(dbid())));
    return {};
}

corof::awaitable<> Player::net_CM_SETGUILDMEMBERTITLE(uint8_t, const uint8_t *buf, size_t, uint64_t)
{
    const auto cmSGMT = ClientMsg::conv<CMSetGuildMemberTitle>(buf);
    if(const auto error = dbSetGuildMemberTitle(dbid(), cmSGMT.dbid, cmSGMT.title.to_str()); error != GUILDERR_NONE){
        postGuildError(error);
        return {};
    }

    updateGuild(dbLoadGuildMemberList(dbLoadGuildID(dbid())));
    return {};
}

corof::awaitable<> Player::net_CM_GUILDCHAT(uint8_t, const uint8_t *buf, size_t bufSize, uint64_t)
{
    const auto cmGC = ClientMsg::conv<CMGuildChat>(buf, bufSize);
    if(!str_haschar(cmGC.content)){
        return {};
    }

    if(!m_guild){
        postGuildError(GUILDERR_NOGUILD);
        return {};
    }

    AMGuildChat amGC;
    std::memset(&amGC, 0, sizeof(amGC));

    amGC.guildID = m_guild->guildID;
    amGC.uid = UID();
    amGC.name.assign(name());
    std::memcpy(amGC.content, cmGC.content, sizeof(amGC.content) - 1);

    for(const auto memberDBID: dbLoadGuildMemberList(m_guild->guildID)){
        if(memberDBID != dbid()){
            m_actorPod->post(uidf::getPlayerUID(memberDBID), {AM_GUILDCHAT, amGC});
        }
    }

    SMGuildChat smGC;
    std::memset(&smGC, 0, sizeof(smGC));

    smGC.uid = amGC.uid;
    smGC.name = amGC.name;
    std::memcpy(smGC.content, amGC.content, sizeof(smGC.content));
    postNetMessage(SM_GUILDCHAT, smGC);
    return {};
}
