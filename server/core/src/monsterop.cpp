#include <algorithm>
#include <memory>
#include "player.hpp"
#include "monster.hpp"
#include "sysconst.hpp"
#include "actorpod.hpp"
#include "mathf.hpp"
#include "server.hpp"
#include "friendtype.hpp"
#include "dbcomid.hpp"

extern std::unique_ptr<Server> g_server;

corof::awaitable<> Monster::on_AM_FORCEOFF(const ActorMsgPack &mpk)
{
    m_actorPod->post(mpk.fromAddr(), AM_OK);
    deactivate();
    return {};
}

corof::awaitable<> Monster::on_AM_MISS(const ActorMsgPack &mpk)
{
    const auto amM = mpk.conv<AMMiss>();
    if(amM.UID == UID()){
        SMMiss smM;
        std::memset(&smM, 0, sizeof(smM));

        smM.UID = amM.UID;
        dispatchObserverNetPackage(SM_MISS, smM);
    }
    return {};
}

corof::awaitable<> Monster::on_AM_HEAL(const ActorMsgPack &mpk)
{
    const auto amH = mpk.conv<AMHeal>();
    if(amH.mapUID == mapUID()){
        updateHealth(amH.addHP, amH.addMP);
    }
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYCORECORD(const ActorMsgPack &rstMPK)
{
    AMQueryCORecord amQCOR;
    std::memcpy(&amQCOR, rstMPK.data(), sizeof(amQCOR));

    reportCO(amQCOR.UID);
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYCONAME(const ActorMsgPack &mpk)
{
    if(uidf::isPlayer(mpk.from())){
        forwardNetPackage(mpk.from(), SM_CONAME, cerealf::serialize(SDCOName
        {
            .uid = UID(),
            .name = m_altName,
        }));
    }
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYUIDBUFF(const ActorMsgPack &mpk)
{
    forwardNetPackage(mpk.from(), SM_BUFFIDLIST, cerealf::serialize(SDBuffIDList
    {
        .uid = UID(),
        .idList = m_buffList.getIDList(),
    }));
    return {};
}

corof::awaitable<> Monster::on_AM_ADDBUFF(const ActorMsgPack &mpk)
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

corof::awaitable<> Monster::on_AM_REMOVEBUFF(const ActorMsgPack &mpk)
{
    const auto amRB = mpk.conv<AMRemoveBuff>();
    removeFromBuff(amRB.fromUID, amRB.fromBuffSeq, true);
    return {};
}

corof::awaitable<> Monster::on_AM_EXP(const ActorMsgPack &rstMPK)
{
    if(masterUID()){
        m_actorPod->post(masterUID(), {rstMPK.type(), rstMPK.data(), rstMPK.size()});
    }
    return {};
}

corof::awaitable<> Monster::on_AM_ACTION(const ActorMsgPack &rstMPK)
{
    const auto amA = rstMPK.conv<AMAction>();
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

    const auto addedInView = updateInViewCO(COLocation
    {
        .uid = amA.UID,
        .mapUID = amA.mapUID,

        .x = dstX,
        .y = dstY,
        .direction = amA.action.direction,
        .enterTime = actionEnterTime(amA.action),
    });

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

    if(distChanged){
        co_await m_buffList.updateAura(amA.UID);
    }

    // if sent is a player and is removed from this inview CO list
    // then this CO doesn't need to send its location to player, player should call trimInViewCO()

    if(addedInView > 0){
        dispatchAction(amA.UID, makeActionStand());
        if(uidf::isPlayer(amA.UID)){
            dispatchHealth(amA.UID);
            if(m_idleWaitToken.has_value()){
                m_actorPod->cancelWaitToken(m_idleWaitToken.value());
                m_idleWaitToken.reset();
            }
        }
    }
}

corof::awaitable<> Monster::on_AM_OBSERVE(const ActorMsgPack &mpk)
{
    const auto amO = mpk.conv<AMObserve>();
    if(mpk.from() != mapUID()){
        return {};
    }

    if(m_sdHealth.dead()){
        notifyDead(amO.UID);
        return {};
    }

    dispatchAction(amO.UID, makeActionStand());

    if(uidf::isPlayer(amO.UID)){
        dispatchHealth(amO.UID);
        if(m_idleWaitToken.has_value()){
            m_actorPod->cancelWaitToken(m_idleWaitToken.value());
            m_idleWaitToken.reset();
        }
    }
    return {};
}

corof::awaitable<> Monster::on_AM_ATTACK(const ActorMsgPack &mpk)
{
    if(const auto amA = mpk.conv<AMAttack>(); co_await safeZoneBlocksAttack(amA.UID, amA.X, amA.Y)){
        co_return;
    }
    co_await onAMAttack(mpk);
}

corof::awaitable<> Monster::on_AM_MAPSWITCHTRIGGER(const ActorMsgPack &mpk)
{
    if(mpk.seqID()){
        m_actorPod->post(mpk.fromAddr(), AM_ERROR);
    }
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYLOCATION(const ActorMsgPack &rstMPK)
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

corof::awaitable<> Monster::on_AM_BADACTORPOD(const ActorMsgPack &)
{
    return {};
}

corof::awaitable<> Monster::on_AM_DEADFADEOUT(const ActorMsgPack &mpk)
{
    const auto amDFO = mpk.conv<AMDeadFadeOut>();
    m_inViewCOList.erase(amDFO.UID);
    return {};
}

corof::awaitable<> Monster::on_AM_NOTIFYDEAD(const ActorMsgPack &mpk)
{
    const auto amND = mpk.conv<AMNotifyDead>();
    m_inViewCOList.erase(amND.UID);
    removeOffender(amND.UID);
    return {};
}

corof::awaitable<> Monster::on_AM_OFFLINE(const ActorMsgPack &mpk)
{
    const auto amO = mpk.conv<AMOffline>();
    m_inViewCOList.erase(amO.UID);

    if(true
            && amO.UID
            && amO.UID == masterUID()){
        goDie();
    }
    return {};
}

corof::awaitable<> Monster::on_AM_CODISAPPEAR(const ActorMsgPack &mpk)
{
    const auto amCOD = mpk.conv<AMCODisappear>();
    if(amCOD.mapUID != mapUID()){
        co_return;
    }

    if(removeInViewCO(amCOD.UID)){
        co_await m_buffList.updateAura(amCOD.UID);
    }
}

corof::awaitable<> Monster::on_AM_CHECKMASTER(const ActorMsgPack &rstMPK)
{
    m_actorPod->post(rstMPK.fromAddr(), AM_CHECKMASTEROK);
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYHEALTH(const ActorMsgPack &rmpk)
{
    m_actorPod->post(rmpk.fromAddr(), {AM_HEALTH, cerealf::serialize(m_sdHealth)});
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYMASTER(const ActorMsgPack &mpk)
{
    AMUID amUID;
    std::memset(&amUID, 0, sizeof(amUID));

    amUID.uid = masterUID() ? masterUID() : UID();
    m_actorPod->post(mpk.fromAddr(), {AM_UID, amUID});
    return {};
}

corof::awaitable<> Monster::on_AM_QUERYFINALMASTER(const ActorMsgPack &mpk)
{
    const auto finalMasterUID = co_await queryFinalMaster(UID());
    AMUID amUID;
    std::memset(&amUID, 0, sizeof(amUID));

    amUID.uid = finalMasterUID;
    m_actorPod->post(mpk.fromAddr(), {AM_UID, amUID});
}

corof::awaitable<> Monster::on_AM_QUERYFRIENDTYPE(const ActorMsgPack &mpk)
{
    AMQueryFriendType amQFT;
    std::memcpy(&amQFT, mpk.data(), sizeof(amQFT));

    const auto friendType = co_await checkFriend(amQFT.UID);

    AMFriendType amFT;
    std::memset(&amFT, 0, sizeof(amFT));

    amFT.Type = friendType;
    m_actorPod->post(mpk.fromAddr(), {AM_FRIENDTYPE, amFT});
}

corof::awaitable<> Monster::on_AM_QUERYNAMECOLOR(const ActorMsgPack &mpk)
{
    AMNameColor amNC;
    std::memset(&amNC, 0, sizeof(amNC));

    amNC.Color = 'W';
    m_actorPod->post(mpk.fromAddr(), {AM_NAMECOLOR, amNC});
    return {};
}

corof::awaitable<> Monster::on_AM_MASTERKILL(const ActorMsgPack &mpk)
{
    if(masterUID() && (mpk.from() == masterUID())){
        goDie();
    }
    return {};
}

corof::awaitable<> Monster::on_AM_FORCEDIE(const ActorMsgPack &mpk)
{
    const auto amFD = mpk.conv<AMForceDie>();

    m_dropOnDie = amFD.drop;
    m_sendExpOnDie = amFD.sendExp;

    goDie();
    return {};
}

corof::awaitable<> Monster::on_AM_SETDROPONDIE(const ActorMsgPack &mpk)
{
    if(m_sdHealth.dead()){
        m_actorPod->post(mpk.fromAddr(), AM_FALSE);
        return {};
    }

    setDropOnDie(mpk.deserialize<SDDropOnDie>());
    m_actorPod->post(mpk.fromAddr(), AM_TRUE);
    return {};
}

corof::awaitable<> Monster::on_AM_MASTERHITTED(const ActorMsgPack &mpk)
{
    co_await onAMMasterHitted(mpk);
}

corof::awaitable<> Monster::on_AM_REMOTECALL(const ActorMsgPack &mpk)
{
    // lazily create the Lua VM
    // only monsters that receive a remote call get one

    if(!m_luaRunner){
        m_luaRunner = std::make_unique<Monster::LuaThreadRunner>(this);
    }

    auto sdRC = mpk.deserialize<SDRemoteCall>();
    m_luaRunner->spawn(m_threadKey++, mpk.fromAddr(), std::move(sdRC.code), std::move(sdRC.args));
    return {};
}
