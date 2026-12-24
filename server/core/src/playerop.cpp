#include <cinttypes>
#include "totype.hpp"
#include "luaf.hpp"
#include "uidsf.hpp"
#include "mathf.hpp"
#include "pathf.hpp"
#include "player.hpp"
#include "dbcomid.hpp"
#include "friendtype.hpp"
#include "actorpod.hpp"
#include "server.hpp"
#include "cerealf.hpp"
#include "serdesmsg.hpp"
#include "inventorydb.hpp"
#include "buildconfig.hpp"

extern std::unique_ptr<Server> g_server;

namespace
{
    bool sameDirectTradeItem(const SDItem &lhs, const SDItem &rhs)
    {
        return lhs.itemID == rhs.itemID
            && lhs.seqID == rhs.seqID
            && lhs.count == rhs.count
            && lhs.duration[0] == rhs.duration[0]
            && lhs.duration[1] == rhs.duration[1]
            && lhs.extAttrList == rhs.extAttrList;
    }

    bool sameDirectTradeOffer(const SDDirectTradeOffer &lhs, const SDDirectTradeOffer &rhs)
    {
        if(lhs.uid != rhs.uid
                || lhs.gold != rhs.gold
                || lhs.locked != rhs.locked
                || lhs.confirmed != rhs.confirmed
                || lhs.itemList.size() != rhs.itemList.size()){
            return false;
        }

        for(size_t i = 0; i < lhs.itemList.size(); ++i){
            if(!sameDirectTradeItem(lhs.itemList.at(i), rhs.itemList.at(i))){
                return false;
            }
        }
        return true;
    }
}

corof::awaitable<> Player::on_AM_BADACTORPOD(const ActorMsgPack &mpk)
{
    AMBadActorPod amBAP;
    std::memcpy(&amBAP, mpk.data(), sizeof(amBAP));
    reportDeadUID(amBAP.UID);
    return {};
}

corof::awaitable<> Player::on_AM_BINDCHANNEL(const ActorMsgPack &mpk)
{
    AMBindChannel amBC;
    std::memcpy(&amBC, mpk.data(), sizeof(amBC));

    // bind channel here
    // BINDCHANNEL message sent by servermap, not servicecore or g_netDirver

    fflassert(amBC.channID);
    fflassert(m_connState == CONNSTATE_BINDING, m_connState);

    if(!m_actorPod->bindNet(amBC.channID)){
        // channel closed before binding, no client controls this player
        logout();
        return {};
    }

    m_connState = CONNSTATE_ONLINE;
    m_channID = amBC.channID;

    postOnlineOK();
    setupWearBuff();
    return {};
}

corof::awaitable<> Player::on_AM_REBINDCHANNEL(const ActorMsgPack &mpk)
{
    // sent by servicecore, a new client takes control of this hosted player
    // the actor keeps running, no reload from database

    const auto amRC = mpk.conv<AMRebindChannel>();
    fflassert(amRC.channID);

    if(m_connState != CONNSTATE_HOSTED || !m_actorPod->bindNet(amRC.channID)){
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
        return {};
    }

    m_connState = CONNSTATE_ONLINE;
    m_channID = amRC.channID;
    m_actorPod->post(mpk.fromAddr(), AM_OK);

    postOnlineOK();
    postRebindOK();
    return {};
}

corof::awaitable<> Player::on_AM_SENDPACKAGE(const ActorMsgPack &mpk)
{
    const auto sdSP = mpk.deserialize<SDSendPackage>();
    postNetMessage(sdSP.type, sdSP.buf.empty() ? nullptr : sdSP.buf.data(), sdSP.buf.size(), 0);
    return {};
}

corof::awaitable<> Player::on_AM_PLAYERSAY(const ActorMsgPack &mpk)
{
    const auto amPS = mpk.conv<AMPlayerSay>();

    SMPlayerSay smPS;
    std::memset(&smPS, 0, sizeof(smPS));

    smPS.uid = amPS.uid;
    std::memcpy(smPS.content, amPS.content, sizeof(smPS.content));
    postNetMessage(SM_PLAYERSAY, smPS);
    return {};
}

corof::awaitable<> Player::on_AM_PLAYERBROADCAST(const ActorMsgPack &mpk)
{
    const auto amPB = mpk.conv<AMPlayerBroadcast>();

    SMPlayerBroadcast smPB;
    std::memset(&smPB, 0, sizeof(smPB));

    smPB.uid = amPB.uid;
    std::memcpy(smPB.content, amPB.content, sizeof(smPB.content));
    postNetMessage(SM_PLAYERBROADCAST, smPB);
    return {};
}

corof::awaitable<> Player::on_AM_RECVPACKAGE(const ActorMsgPack &mpk)
{
    /* const */ auto amRP = mpk.conv<AMRecvPackage>();
    if(m_channID){
        co_await operateNet(amRP.package.type, amRP.package.buf(), amRP.package.size, amRP.package.resp);
    }
    freeActorDataPackage(&(amRP.package));
}

corof::awaitable<> Player::on_AM_ACTION(const ActorMsgPack &mpk)
{
    const auto amA = mpk.conv<AMAction>();
    if(amA.UID == UID()){
        co_return;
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

    if(distChanged){
        co_await m_buffList.updateAura(amA.UID);
    }

    if(addedInView > 0){
        dispatchAction(amA.UID, makeActionStand());
    }

    if(uidf::isPlayer(amA.UID)){
        if(addedInView > 0){
            m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_APPEAR, %llu)", to_llu(amA.UID)));
        }
    }

    // always need to notify client for CO gets added/moved/removed
    reportAction(amA.UID, amA.mapUID, amA.action, amA.masterUID, amA.flags);

    // send removal after the final action, which could otherwise recreate the CO on the client.
    if(addedInView < 0){
        onInViewCODisappear(amA.UID);
    }
    else if((addedInView == 0) && !inView(amA.mapUID, dstX, dstY)){
        reportCODisappear(amA.UID);
    }

    if(m_teamLeader == amA.UID && m_followTeamLeader){
        co_await followTeamLeader();
    }
}

void Player::onInViewCODisappear(uint64_t uid)
{
    reportCODisappear(uid);

    if(uidf::isPlayer(uid)){
        m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_DISAPPEAR, %llu)", to_llu(uid)));
    }
}

corof::awaitable<> Player::on_AM_OBSERVE(const ActorMsgPack &mpk)
{
    const auto amO = mpk.conv<AMObserve>();
    if(mpk.from() != mapUID()){
        return {};
    }

    if(m_sdHealth.dead()){
        notifyDead(amO.UID);
    }
    else{
        dispatchAction(amO.UID, makeActionStand());
    }
    return {};
}

corof::awaitable<> Player::on_AM_QUERYHEALTH(const ActorMsgPack &rmpk)
{
    m_actorPod->post(rmpk.fromAddr(), {AM_HEALTH, cerealf::serialize(m_sdHealth)});
    return {};
}

corof::awaitable<> Player::on_AM_QUERYCORECORD(const ActorMsgPack &rstMPK)
{
    AMQueryCORecord amQCOR;
    std::memcpy(&amQCOR, rstMPK.data(), sizeof(amQCOR));

    reportCO(amQCOR.UID);
    return {};
}

corof::awaitable<> Player::on_AM_MAPSWITCHTRIGGER(const ActorMsgPack &mpk)
{
    const auto amMST = mpk.conv<AMMapSwitchTrigger>();
    fflassert(uidf::isMap(amMST.mapUID));
    fflassert(validMapGLoc(uidf::getMapID(amMST.mapUID), amMST.X, amMST.Y));

    const bool doneSwitch = (amMST.mapUID == mapUID()) ? (co_await requestSpaceMove(              amMST.X, amMST.Y, false))
                                                       : (co_await requestMapSwitch(amMST.mapUID, amMST.X, amMST.Y, false));
    if(mpk.seqID() > 0){
        m_actorPod->post(mpk.fromAddr(), doneSwitch ? AM_OK : AM_ERROR);
    }
}

corof::awaitable<> Player::on_AM_QUERYLOCATION(const ActorMsgPack &rstMPK)
{
    AMLocation amL;
    std::memset(&amL, 0, sizeof(amL));

    amL.UID       = UID();
    amL.mapUID    = mapUID();
    amL.X         = X();
    amL.Y         = Y();
    amL.Direction = Direction();

    m_actorPod->post(rstMPK.fromAddr(), {AM_LOCATION, amL});
    return {};
}

corof::awaitable<> Player::on_AM_ATTACK(const ActorMsgPack &mpk)
{
    const auto amA = mpk.conv<AMAttack>();
    if(amA.UID == UID()){
        co_return;
    }

    if(m_sdHealth.dead()){
        if(const auto attackerPlayerUID = co_await queryPlayerController(amA.UID)){
            notifyDead(attackerPlayerUID);
        }
        else{
            notifyDead(amA.UID);
        }
        co_return;
    }

    if(co_await safeZoneBlocksAttack(amA.UID, amA.X, amA.Y)){
        co_return;
    }

    if(const auto &mr = DBCOM_MAGICRECORD(amA.damage.magicID); !pathf::inDCCastRange(mr.castRange, X(), Y(), amA.X, amA.Y)){
        switch(uidf::getUIDType(amA.UID)){
            case UID_MON:
            case UID_PLY:
                {
                    AMMiss amM;
                    std::memset(&amM, 0, sizeof(amM));

                    amM.UID = amA.UID;
                    m_actorPod->post(amA.UID, {AM_MISS, amM});
                    co_return;
                }
            default:
                {
                    co_return;
                }
        }
    }

    for(auto slaveUID: m_slaveList){
        m_actorPod->post(slaveUID, AM_MASTERHITTED);
    }

    const ActionHitted hitted
    {
        .direction = Direction(),
        .x = X(),
        .y = Y(),
        .fromUID = amA.UID,
    };

    dispatchAction(hitted);
    reportAction(UID(), mapUID(), hitted);

    if(const auto attackerPlayerUID = co_await queryPlayerController(amA.UID)){
        struckDamage(attackerPlayerUID, amA.damage);
    }
    else{
        struckDamage(amA.UID, amA.damage);
    }
    co_return;
}

corof::awaitable<> Player::on_AM_DEADFADEOUT(const ActorMsgPack &mpk)
{
    const auto amDFO = mpk.conv<AMDeadFadeOut>();
    m_inViewCOList.erase(amDFO.UID);

    if(amDFO.UID != UID()){
        SMDeadFadeOut smDFO;
        std::memset(&smDFO, 0, sizeof(smDFO));

        smDFO.UID    = amDFO.UID;
        smDFO.mapUID = amDFO.mapUID;
        smDFO.X      = amDFO.X;
        smDFO.Y      = amDFO.Y;

        postNetMessage(SM_DEADFADEOUT, smDFO);
    }
    return {};
}

corof::awaitable<> Player::on_AM_ADDBUFF(const ActorMsgPack &mpk)
{
    const auto amAB = mpk.conv<AMAddBuff>();
    fflassert(amAB.id);

    const auto &br = DBCOM_BUFFRECORD(amAB.id);
    fflassert(br);

    switch(const auto friendType = co_await checkFriend(amAB.fromUID); friendType){
        case FT_FRIEND:
            {
                if(br.favor & FAVOR_FRIEND){
                    addBuff(amAB.fromUID, amAB.fromBuffSeq, amAB.id);
                }
                break;
            }
        case FT_ENEMY:
            {
                if(br.favor & FAVOR_ENEMY){
                    addBuff(amAB.fromUID, amAB.fromBuffSeq, amAB.id);
                }
                break;
            }
        case FT_NEUTRAL:
            {
                addBuff(amAB.fromUID, amAB.fromBuffSeq, amAB.id);
                break;
            }
        default:
            {
                break;
            }
    }
}

corof::awaitable<> Player::on_AM_REMOVEBUFF(const ActorMsgPack &mpk)
{
    const auto amRB = mpk.conv<AMRemoveBuff>();
    removeFromBuff(amRB.fromUID, amRB.fromBuffSeq, true);
    return {};
}

corof::awaitable<> Player::on_AM_EXP(const ActorMsgPack &mpk)
{
    const auto amE = mpk.conv<AMExp>();
    if(!m_slaveList.contains(mpk.from()) && uidf::isMonster(mpk.from())){
        m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_KILL, %llu)", to_llu(mpk.from())));
    }

    fflassert(amE.exp >= 0, amE.exp);

    // share kill exp equally with teammates in view, exp shared by teammate is not shared again
    if(m_teamLeader && !uidf::isPlayer(mpk.from())){
        std::vector<uint64_t> mateList;
        for(const auto uid: m_teamMemberList){
            if(uid != UID() && getInViewCOPtr(uid)){
                mateList.push_back(uid);
            }
        }

        if(const int share = amE.exp / to_d(mateList.size() + 1); share > 0 && !mateList.empty()){
            AMExp amSE;
            std::memset(&amSE, 0, sizeof(amSE));

            amSE.exp = share;
            for(const auto uid: mateList){
                m_actorPod->post(uid, {AM_EXP, amSE});
            }

            gainExp(to_uz(amE.exp - share * to_d(mateList.size())));
            return {};
        }
    }

    gainExp(to_uz(amE.exp));
    return {};
}

corof::awaitable<> Player::on_AM_GRANTITEMLIST(const ActorMsgPack &mpk)
{
    fflassert(mpk.from() == uidf::getServiceCoreUID(), uidf::getUIDString(mpk.from()));
    const auto grant = mpk.deserialize<SDGrantItemList>();
    fflassert(grant.playerUID == UID(), grant.playerUID, UID());

    // decline before granting anything if in a pending trade
    // a pending trade may replace the inventory with its committed snapshot
    if(!m_channID || directTradeBusy()){
        m_actorPod->post(mpk.fromAddr(), AM_FALSE);
        return {};
    }

    auto result = dbGrantItemList(dbid(), grant.itemList);
    if(!result.has_value()){
        m_actorPod->post(mpk.fromAddr(), AM_FALSE);
        return {};
    }

    const bool goldChanged = result->gold != gold();
    m_sdItemStorage.gold = result->gold;
    m_sdItemStorage.inventory = std::move(result->inventory);

    m_actorPod->post(mpk.fromAddr(), AM_OK);
    if(goldChanged){
        reportGold();
    }

    postNetMessage(SM_INVENTORY, cerealf::serialize(m_sdItemStorage.inventory));
    for(const auto &item: grant.itemList){
        if(!item.isGold()){
            m_luaRunner->spawn(m_threadKey++, str_printf("_RSVD_NAME_trigger(SYS_ON_GAINITEM, %llu)", to_llu(item.itemID)));
        }
    }
    return {};
}

corof::awaitable<> Player::on_AM_MISS(const ActorMsgPack &mpk)
{
    const auto amM = mpk.conv<AMMiss>();
    if(amM.UID != UID()){
        return {};
    }

    SMMiss smM;
    std::memset(&smM, 0, sizeof(smM));

    smM.UID = amM.UID;
    dispatchNetPackage(true, SM_MISS, smM);
    return {};
}

corof::awaitable<> Player::on_AM_HEAL(const ActorMsgPack &mpk)
{
    const auto amH = mpk.conv<AMHeal>();
    if(amH.mapUID == mapUID()){
        updateHealth(amH.addHP, amH.addMP);
    }
    return {};
}

corof::awaitable<> Player::on_AM_BADCHANNEL(const ActorMsgPack &mpk)
{
    const auto amBC = mpk.conv<AMBadChannel>();

    // check channID still valid
    // channel can be closed before player unbinds it during soft logout or hosting, or a new channel has been rebound

    if(!m_channID || m_channID != amBC.channID){
        return {};
    }

    // AM_BADCHANNEL is sent by Channel::dtor
    // when player get this message the channel has already been destructed

    logout();
    return {};
}

corof::awaitable<> Player::on_AM_OFFLINE(const ActorMsgPack &rstMPK)
{
    AMOffline amO;
    std::memcpy(&amO, rstMPK.data(), sizeof(amO));

    reportOffline(amO.UID, amO.mapUID);
    return {};
}

corof::awaitable<> Player::on_AM_CODISAPPEAR(const ActorMsgPack &mpk)
{
    const auto amCOD = mpk.conv<AMCODisappear>();
    if(amCOD.mapUID != mapUID()){
        co_return;
    }

    if(removeInViewCO(amCOD.UID)){
        co_await m_buffList.updateAura(amCOD.UID);
        onInViewCODisappear(amCOD.UID);
    }
    else{
        reportCODisappear(amCOD.UID);
    }
}

corof::awaitable<> Player::on_AM_QUERYUIDBUFF(const ActorMsgPack &mpk)
{
    forwardNetPackage(mpk.from(), SM_BUFFIDLIST, cerealf::serialize(SDBuffIDList
    {
        .uid = UID(),
        .idList = m_buffList.getIDList(),
    }));
    return {};
}

corof::awaitable<> Player::on_AM_QUERYCONAME(const ActorMsgPack &mpk)
{
    if(uidf::isPlayer(mpk.from())){
        forwardNetPackage(mpk.from(), SM_CONAME, cerealf::serialize(SDCOName
        {
            .uid = UID(),
            .name = name(),
            .nameColor = nameColor(),
        }));
    }
    return {};
}

corof::awaitable<> Player::on_AM_QUERYPLAYERWLDESP(const ActorMsgPack &mpk)
{
    forwardNetPackage(mpk.from(), SM_PLAYERWLDESP, cerealf::serialize(SDUIDWLDesp
    {
        .uid = UID(),
        .desp
        {
            .wear = m_sdItemStorage.wear,
            .hair = m_hair,
            .hairColor = m_hairColor,
        },
    }, true));
    return {};
}

corof::awaitable<> Player::on_AM_QUERYREDNAME(const ActorMsgPack &mpk)
{
    m_actorPod->post(mpk.fromAddr(), redName() ? AM_TRUE : AM_FALSE);
    return {};
}

corof::awaitable<> Player::on_AM_QUERYFRIENDTYPE(const ActorMsgPack &mpk)
{
    const auto amQFT = mpk.conv<AMQueryFriendType>();
    const auto friendType = co_await checkFriend(amQFT.UID);

    AMFriendType amFT;
    std::memset(&amFT, 0, sizeof(amFT));

    amFT.Type = friendType;
    m_actorPod->post(mpk.fromAddr(), {AM_FRIENDTYPE, amFT});
}

corof::awaitable<> Player::on_AM_REMOVEGROUNDITEM(const ActorMsgPack &rstMPK)
{
    AMRemoveGroundItem amRGI;
    std::memcpy(&amRGI, rstMPK.data(), sizeof(amRGI));

    SMRemoveGroundItem smRGI;
    smRGI.X    = amRGI.X;
    smRGI.Y    = amRGI.Y;
    smRGI.ID   = amRGI.ID;
    smRGI.DBID = amRGI.DBID;

    postNetMessage(SM_REMOVEGROUNDITEM, smRGI);
    return {};
}

corof::awaitable<> Player::on_AM_CORECORD(const ActorMsgPack &mpk)
{
    const auto amCOR = mpk.conv<AMCORecord>();

    SMCORecord smCOR;
    std::memset(&smCOR, 0, sizeof(smCOR));

    smCOR.flags = amCOR.flags;
    smCOR.UID = amCOR.UID;
    smCOR.mapUID = amCOR.mapUID;
    smCOR.action = amCOR.action;

    switch(uidf::getUIDType(amCOR.UID)){
        case UID_PLY:
            {
                smCOR.Player.gender = amCOR.Player.gender;
                smCOR.Player.job = amCOR.Player.job;
                smCOR.Player.teamLeader = amCOR.Player.teamLeader;
                smCOR.Player.stall      = amCOR.Player.stall;
                smCOR.Player.horse      = amCOR.Player.horse;
                smCOR.Player.Level = amCOR.Player.Level;
                break;
            }
        case UID_MON:
            {
                smCOR.Monster.MonsterID = amCOR.Monster.MonsterID;
                smCOR.Monster.masterUID = amCOR.Monster.masterUID;
                break;
            }
        default:
            {
                break;
            }
    }

    postNetMessage(SM_CORECORD, smCOR);
    return {};
}

corof::awaitable<> Player::on_AM_NOTIFYDEAD(const ActorMsgPack &mpk)
{
    const auto amND = mpk.conv<AMNotifyDead>();

    // I just killed amND.UID
    //
    // don't ask the offender list here: the dead one lands on it the moment it defends itself,
    // which would turn every murder into self defense. the aggression mark was taken when I
    // opened fire, before the victim could hit back, so it is the only honest answer
    //
    // killing a member of a guild my guild is at war with is no murder

    if(amND.UID && uidf::isPlayer(amND.UID) && hasAggression(amND.UID) && !atGuildWar(amND.UID)){
        addPKPoint(SYS_PKPOINTPERKILL);
    }

    m_aggressionList.erase(amND.UID);
    return {};
}

corof::awaitable<> Player::on_AM_CHECKMASTER(const ActorMsgPack &rstMPK)
{
    const auto combNode = getCombatNode(m_sdItemStorage.wear, m_sdLearnedMagicList, job(), level());

    AMCheckMasterOK amCMOK;
    std::memset(&amCMOK, 0, sizeof(amCMOK));

    amCMOK.dc[0] = combNode.dc[0];
    amCMOK.dc[1] = combNode.dc[1];

    amCMOK.mc[0] = combNode.mc[0];
    amCMOK.mc[1] = combNode.mc[1];

    amCMOK.sc[0] = combNode.sc[0];
    amCMOK.sc[1] = combNode.sc[1];

    amCMOK.ac[0] = combNode.ac[0];
    amCMOK.ac[1] = combNode.ac[1];

    amCMOK.mac[0] = combNode.mac[0];
    amCMOK.mac[1] = combNode.mac[1];

    m_slaveList.insert(rstMPK.from());
    m_actorPod->post(rstMPK.fromAddr(), {AM_CHECKMASTEROK, amCMOK});
    return {};
}

corof::awaitable<> Player::on_AM_REMOTECALL(const ActorMsgPack &mpk)
{
    auto sdRC = mpk.deserialize<SDRemoteCall>();
    m_luaRunner->spawn(m_threadKey++, mpk.fromAddr(), std::move(sdRC.code), std::move(sdRC.args));
    return {};
}

corof::awaitable<> Player::on_AM_REQUESTJOINTEAM(const ActorMsgPack &mpk)
{
    const auto sdRJT = mpk.deserialize<SDRequestJoinTeam>();
    const auto error = [&sdRJT, this]() -> int
    {
        if(m_teamLeader != UID()){
            return TEAMERR_NOTEAM;
        }

        if(std::ranges::contains(m_teamMemberList, sdRJT.player.uid)){
            return TEAMERR_INTEAM;
        }

        if(m_teamMemberList.size() >= to_uz(m_teamRequirement.memberLimit())){
            return TEAMERR_FULL;
        }

        if(!m_teamRequirement.accept(sdRJT.job, to_d(sdRJT.player.level), sdRJT.stat, [&sdRJT](uint32_t magicID){ return std::ranges::contains(sdRJT.magicIDList, magicID); })){
            return TEAMERR_REQUIREMENT;
        }

        return TEAMERR_NONE;
    }();

    if(error != TEAMERR_NONE){
        AMTeamError amTE;
        std::memset(&amTE, 0, sizeof(amTE));

        amTE.error = error;
        m_actorPod->post(mpk.fromAddr(), {AM_TEAMERROR, amTE});
        co_return;
    }

    m_actorPod->post(mpk.fromAddr(), AM_OK);
    if(m_teamRequirement.autoAccept){
        co_await addTeamMember(sdRJT.player.uid);
    }
    else{
        m_teamCandidateSet.insert(sdRJT.player.uid);
        postNetMessage(SM_TEAMCANDIDATE, cerealf::serialize(SDTeamCandidate
        {
            .player = sdRJT.player,
        }));
    }
}

corof::awaitable<> Player::on_AM_QUERYTEAMINFO(const ActorMsgPack &mpk)
{
    if(m_teamLeader != UID()){
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
        return {};
    }

    m_actorPod->post(mpk.fromAddr(), {AM_TEAMINFO, cerealf::serialize(SDTeamInfo
    {
        .leader = UID(),
        .name = name(),

        .job = job(),
        .level = to_d(level()),

        .memberCount = to_d(m_teamMemberList.size()),
        .req = m_teamRequirement,
    })});
    return {};
}

corof::awaitable<> Player::on_AM_TRANSFERTEAMLEADER(const ActorMsgPack &mpk)
{
    // previous leader posts without waiting for response if it goes offline
    auto sdTTL = mpk.deserialize<SDTransferTeamLeader>();
    if(m_teamLeader != mpk.from() || !std::ranges::contains(sdTTL.memberList, UID())){
        if(mpk.seqID() > 0){
            m_actorPod->post(mpk.fromAddr(), AM_ERROR);
        }
        co_return;
    }

    setTeamLeader(UID());
    m_teamMemberList = std::move(sdTTL.memberList);
    m_teamRequirement = std::move(sdTTL.req);

    if(mpk.seqID() > 0){
        m_actorPod->post(mpk.fromAddr(), AM_OK);
    }
    postTeamUpdate(); // includes previous leader
    co_await reportTeamMemberList();
}

corof::awaitable<> Player::on_AM_JOINTEAM(const ActorMsgPack &mpk)
{
    const auto sdTR = mpk.deserialize<SDTeamReq>();
    if(m_connState != CONNSTATE_ONLINE){
        // hosted player counts as offline
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
        return {};
    }

    const auto error = [&sdTR, this]() -> int
    {
        if(m_teamLeader){
            return TEAMERR_INTEAM;
        }

        if(!meetTeamRequirement(sdTR)){
            return TEAMERR_REQUIREMENT;
        }

        return TEAMERR_NONE;
    }();

    if(error == TEAMERR_NONE){
        setTeamLeader(mpk.from()); // reserve, confirmed or dropped by AM_TEAMUPDATE
        m_actorPod->post(mpk.fromAddr(), AM_OK);
    }
    else{
        postTeamError(error);
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
    }
    return {};
}

corof::awaitable<> Player::on_AM_ACCEPTDIRECTTRADE(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid != mpk.from() || m_directTradeStarted){
        m_actorPod->post(mpk.fromAddr(), AM_CANCELDIRECTTRADE);
        return {};
    }

    if(m_sdHealth.dead() || !getInViewCOPtr(mpk.from())){
        clearDirectTrade();
        m_actorPod->post(mpk.fromAddr(), AM_CANCELDIRECTTRADE);
        postDirectTradeError(m_sdHealth.dead() ? DTRADEERR_DEAD : DTRADEERR_TOOFAR);
        return {};
    }

    startDirectTrade();

    const auto amAccept = mpk.conv<AMDirectTradePeer>();
    AMDirectTradePeer amStart;
    std::memset(&amStart, 0, sizeof(amStart));

    amStart.name.assign(name());
    m_actorPod->post(mpk.fromAddr(), {AM_STARTDIRECTTRADE, amStart});

    SMStartDirectTrade smSDT;
    std::memset(&smSDT, 0, sizeof(smSDT));

    smSDT.uid = mpk.from();
    smSDT.name.assign(amAccept.name.as_sv());
    postNetMessage(SM_STARTDIRECTTRADE, smSDT);
    return {};
}

corof::awaitable<> Player::on_AM_REJECTDIRECTTRADE(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid == mpk.from() && !m_directTradeStarted){
        clearDirectTrade();
        postDirectTradeError(mpk.conv<AMDirectTradeError>().error);
    }
    return {};
}

corof::awaitable<> Player::on_AM_UPDATEDIRECTTRADE(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid != mpk.from() || !m_directTradeStarted){
        return {};
    }

    if(m_sdHealth.dead() || !getInViewCOPtr(mpk.from())){
        cancelDirectTrade();
        return {};
    }

    const auto offer = mpk.deserialize<SDDirectTradeOffer>();
    if(offer.uid != mpk.from()
            || (offer.confirmed && !offer.locked)){
        cancelDirectTrade();
        return {};
    }

    if(m_directTradePeerOffer.confirmed
            && !sameDirectTradeOffer(offer, m_directTradePeerOffer)){
        cancelDirectTrade();
        return {};
    }

    m_directTradePeerOffer = offer;
    postNetMessage(SM_UPDATEDIRECTTRADE, cerealf::serialize(offer));

    if(directTradeCoordinator() && directTradeConfirmed()){
        commitDirectTrade();
    }
    return {};
}

corof::awaitable<> Player::on_AM_COMPLETEDIRECTTRADE(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid != mpk.from() || !m_directTradeStarted){
        return {};
    }

    auto result = mpk.deserialize<SDDirectTradeResult>();
    if(result.uid != UID()){
        cancelDirectTrade();
        return {};
    }

    applyDirectTradeResult(std::move(result));
    return {};
}

corof::awaitable<> Player::on_AM_DIRECTTRADEERROR(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid == mpk.from()){
        postDirectTradeError(mpk.conv<AMDirectTradeError>().error);
    }
    return {};
}

corof::awaitable<> Player::on_AM_CANCELDIRECTTRADE(const ActorMsgPack &mpk)
{
    if(m_directTradePeerOffer.uid != mpk.from()){
        return {};
    }

    if(directTradeCoordinator()){
        cancelDirectTrade();
        return {};
    }

    const bool started = m_directTradeStarted;
    const auto peerUID = m_directTradePeerOffer.uid;

    clearDirectTrade();

    if(started){
        SMCloseDirectTrade smCDT;
        std::memset(&smCDT, 0, sizeof(smCDT));

        smCDT.uid = peerUID;
        postNetMessage(SM_CLOSEDIRECTTRADE, smCDT);
    }
    return {};
}

corof::awaitable<> Player::on_AM_REQUESTLEAVETEAM(const ActorMsgPack &mpk)
{
    if(m_teamLeader == UID() && std::ranges::contains(m_teamMemberList, mpk.from())){
        std::erase(m_teamMemberList, mpk.from());
        postTeamUpdate();
        co_await reportTeamMemberList();
    }
}

corof::awaitable<> Player::on_AM_QUERYTEAMPLAYER(const ActorMsgPack &mpk)
{
    m_actorPod->post(mpk.fromAddr(), {AM_TEAMPLAYER, cerealf::serialize(SDTeamPlayer
    {
        .uid = UID(),
        .level = level(),
        .job = job(),
        .name = name(),
    })});
    return {};
}

corof::awaitable<> Player::on_AM_TEAMUPDATE(const ActorMsgPack &mpk)
{
    const auto fnDropTeam = [this](bool disbanded)
    {
        if(!m_teamMemberList.empty()){ // confirmed member, not a pending reservation
            postTeamError(disbanded ? TEAMERR_DISBANDED : TEAMERR_KICKED);
        }

        setTeamLeader(0);
        m_teamMemberList.clear();
        postNetMessage(SM_TEAMMEMBERLIST, cerealf::serialize(SDTeamMemberList{}));
    };

    switch(const auto rmpk = co_await m_actorPod->send(mpk.from(), AM_QUERYTEAMMEMBERLIST); rmpk.type()){
        case AM_TEAMMEMBERLIST:
            {
                const auto sdTML = rmpk.deserialize<SDTeamMemberList>();
                if(sdTML.hasMember(UID())){
                    // a player only gets listed after reserving itself, m_teamLeader can't be 0 here
                    // leader can change when transferred
                    if(m_teamLeader){
                        fflassert(sdTML.teamLeader == rmpk.from());
                        setTeamLeader(rmpk.from());

                        m_teamMemberList.clear();
                        for(const auto &member: sdTML.memberList){
                            m_teamMemberList.push_back(member.uid);
                        }
                        postNetMessage(SM_TEAMMEMBERLIST, cerealf::serialize(sdTML));
                    }
                }
                else if(m_teamLeader == rmpk.from()){
                    fnDropTeam(sdTML.teamLeader == 0);
                }
                break;
            }
        default:
            {
                if(m_teamLeader == mpk.from()){
                    fnDropTeam(true);
                }
                break;
            }
    }
}

corof::awaitable<> Player::on_AM_QUERYTEAMMEMBERLIST(const ActorMsgPack &mpk)
{
    const auto sdTML = co_await pullTeamMemberList();
    m_actorPod->post(mpk.fromAddr(), {AM_TEAMMEMBERLIST, cerealf::serialize(sdTML.value_or(SDTeamMemberList{}))});
}

corof::awaitable<> Player::on_AM_STALLSOLD(const ActorMsgPack &mpk)
{
    if(mpk.conv<AMStallSold>().sellerDBID == dbid()){
        reloadStall();
    }
    return {};
}

corof::awaitable<> Player::on_AM_GUILDUPDATE(const ActorMsgPack &)
{
    reloadGuild();
    postGuildInfo();
    refreshGuildWarList(false);
    return {};
}

corof::awaitable<> Player::on_AM_GUILDCHAT(const ActorMsgPack &mpk)
{
    const auto amGC = mpk.conv<AMGuildChat>();
    if(!m_guild || m_guild->guildID != amGC.guildID){
        return {};
    }

    if(!SDRuntimeConfig_getConfig<RTCFG_允许行会聊天>(m_sdPlayerConfig.runtimeConfig)){
        return {};
    }

    SMGuildChat smGC;
    std::memset(&smGC, 0, sizeof(smGC));

    smGC.uid = amGC.uid;
    smGC.name = amGC.name;
    std::memcpy(smGC.content, amGC.content, sizeof(smGC.content));
    postNetMessage(SM_GUILDCHAT, smGC);
    return {};
}
