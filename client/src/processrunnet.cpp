#include <memory>
#include <cstring>
#include <utility>
#include "luaf.hpp"
#include "strf.hpp"
#include "log.hpp"
#include "pathf.hpp"
#include "client.hpp"
#include "dbcomid.hpp"
#include "clientargparser.hpp"
#include "clientmonster.hpp"
#include "clienttaodog.hpp"
#include "clienttaoskeleton.hpp"
#include "clienttaoskeletonext.hpp"
#include "clientnpc.hpp"
#include "uidf.hpp"
#include "sysconst.hpp"
#include "pngtexdb.hpp"
#include "raiitimer.hpp"
#include "sdldevice.hpp"
#include "processrun.hpp"
#include "processselectchar.hpp"
#include "cerealf.hpp"
#include "imeboard.hpp"
#include "minimapboard.hpp"
#include "gui/controlboard/controlboard.hpp"
#include "gui/friendchatboard/friendchatboard.hpp"
#include "gui/auctionboard/auctionboard.hpp"
#include "gui/directtradeboard/directtradeboard.hpp"
#include "gui/herostateboard/herostateboard.hpp"
#include "gui/stallboard/stallboard.hpp"
#include "inventoryboard.hpp"
#include "inputstringboard.hpp"
#include "guildboard.hpp"
#include "servermsg.hpp"
#include "serdesmsg.hpp"
#include "sdldevice.hpp"

extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

void ProcessRun::on_SM_STARTGAMESCENE(const uint8_t *buf, size_t bufSize)
{
    const auto sdSGS = cerealf::deserialize<SDStartGameScene>(buf, bufSize);

    // verfy mapID and myHeroUID
    // myHeroUID and mapID has been sent by smOnlineOK

    fflassert(sdSGS.mapUID == mapUID(), sdSGS.mapUID, mapUID());
    fflassert(sdSGS.uid == getMyHeroUID(), sdSGS.uid, getMyHeroUID());

    getMyHero()->parseAction(ActionStand
    {
        .direction = DIR_DOWN,
        .x = sdSGS.x,
        .y = sdSGS.y,
    });

    getMyHero()->setViewRange(sdSGS.viewRange);
    getMyHero()->setName(to_cstr(sdSGS.name), sdSGS.nameColor);
    getMyHero()->setWLDesp(std::move(sdSGS.desp));
    queryPlayerGuild(getMyHeroDBID());

    centerMyHero();
    getMyHero()->pullGold();

    if(!g_clientArgParser->inputScript.empty()){
        std::vector<std::string> error;
        const auto pfr = m_luaModule.execFile(g_clientArgParser->inputScript.c_str());

        if(m_luaModule.pfrCheck(pfr, [&error](const std::string &s){ error.push_back(s); })){
            addCBLog(CBLOG_SYS, u8"脚本返回: %s", str_any(pfr).c_str());
        }
        else{
            addCBLog(CBLOG_ERR, u8"脚本错误: %s", g_clientArgParser->inputScript.c_str());
            for(const auto &err: error){
                addCBLog(CBLOG_ERR, u8"%s", err.c_str());
            }
        }
    }
}

void ProcessRun::on_SM_PLAYERCONFIG(const uint8_t *buf, size_t bufSize)
{
    const auto sdPC = cerealf::deserialize<SDPlayerConfig>(buf, bufSize);
    dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"))->setConfig(sdPC.runtimeConfig);
    dynamic_cast<MagicSlotBoard     *>(getWidget("MagicSlotBoard"    ))->loadConfig();

    for(const auto &[magicID, key]: sdPC.magicKeyList.keyList){
        dynamic_cast<SkillBoard *>(getWidget("SkillBoard"))->getConfig().setMagicKey(magicID, key);
    }
}

void ProcessRun::on_SM_FRIENDLIST(const uint8_t *buf, size_t bufSize)
{
    const auto sdFL = cerealf::deserialize<SDFriendList>(buf, bufSize);
    dynamic_cast<FriendChatBoard *>(getWidget("FriendChatBoard"))->setFriendList(sdFL);
}

void ProcessRun::on_SM_CHATMESSAGELIST(const uint8_t *buf, size_t bufSize)
{
    for(const auto &message: cerealf::deserialize<SDChatMessageList>(buf, bufSize)){
        dynamic_cast<FriendChatBoard *>(getWidget("FriendChatBoard"))->addMessage({}, message);
    }
    dynamic_cast<ControlBoard *>(getWidget("ControlBoard"))->getButton("FriendChat")->setBlinkTime(100, 100, 5000);
}

void ProcessRun::on_SM_PLAYERSAY(const uint8_t *buf, size_t bufSize)
{
    const auto smPS = ServerMsg::conv<SMPlayerSay>(buf, bufSize);
    if(auto playerPtr = dynamic_cast<Hero *>(findUID(smPS.uid)); playerPtr){
        playerPtr->addPlayerSay(smPS.content);
    }

    if(smPS.uid != getMyHeroUID()){
        addCBLog(CBLOG_DEF, u8"%s", smPS.content);
    }
}

void ProcessRun::on_SM_PLAYERBROADCAST(const uint8_t *buf, size_t bufSize)
{
    const auto smPB = ServerMsg::conv<SMPlayerBroadcast>(buf, bufSize);
    if(auto playerPtr = dynamic_cast<Hero *>(findUID(smPB.uid)); playerPtr){
        addCBLog(CBLOG_SYS, u8"%s: %s", playerPtr->getName().c_str(), smPB.content);
    }
    else{
        addCBLog(CBLOG_SYS, u8"%s", smPB.content);
    }
}

void ProcessRun::on_SM_LEARNEDMAGICLIST(const uint8_t *buf, size_t bufSize)
{
    const auto sdLML = cerealf::deserialize<SDLearnedMagicList>(buf, bufSize);
    for(const auto &magic: sdLML.magicList){
        dynamic_cast<SkillBoard *>(getWidget("SkillBoard"))->getConfig().setMagicLevel(magic.magicID, 1);
    }
}

void ProcessRun::on_SM_SELLITEMLIST(const uint8_t *buf, size_t bufSize)
{
    auto sdSIL = cerealf::deserialize<SDSellItemList>(buf, bufSize);
    auto purchaseBoardPtr = dynamic_cast<PurchaseBoard *>(getGUIManager()->getWidget("PurchaseBoard"));
    purchaseBoardPtr->setSellItemList(std::move(sdSIL));
}

void ProcessRun::on_SM_AUCTIONITEMLIST(const uint8_t *buf, size_t bufSize)
{
    auto itemList = cerealf::deserialize<SDAuctionItemList>(buf, bufSize);
    auto auctionBoard = dynamic_cast<AuctionBoard *>(getWidget("AuctionBoard"));
    auctionBoard->setItemList(std::move(itemList));
    auctionBoard->setShow(true);
}

void ProcessRun::on_SM_ACTION(const uint8_t *bufPtr, size_t)
{
    SMAction smA;
    std::memcpy(&smA, bufPtr, sizeof(smA));
    getMyHero()->setPullbackCount(smA.pbc);

    // the monster may get created by this action
    // make sure to check after handling it

    const auto markAltName = stdf::guard([&smA, this]()
    {
        if(smA.flags & ACTF_ALTNAME){
            if(auto monPtr = dynamic_cast<ClientMonster *>(findUID(smA.UID, false))){
                monPtr->markAltName();
            }
        }
    });

    if(smA.mapUID != mapUID()){
        if(smA.UID != getMyHero()->UID()){
            m_coList.erase(smA.UID);
            return;
        }

        // detected map switch for myhero
        // need to do map switch and parse current action

        // call getMyHero before loadMap()
        // getMyHero() checks if current creature is on current map

        getMyHero()->flushForcedMotion();
        relocateMyHero(smA.mapUID, smA.action.x, smA.action.y, getMyHero()->currMotion()->direction);
        getMyHero()->parseAction(smA.action);
        return;
    }

    // map doesn't change
    // action from an existing charobject for current processrun

    if(auto coPtr = findUID(smA.UID)){
        // shouldn't accept ACTION_SPAWN
        // we shouldn't have spawn action after co created
        if(smA.action.type == ACTION_SPAWN){
            // TODO ACTION_SPAWN should be the first action
            //      but current implementation sometimes ACTION_SPAWN comes later, ignore it
            return;
        }

        // clear all pending action
        // this helps to avoid the motion run back and forth
        if(smA.UID == getMyHeroUID()){
            getMyHero()->clearActionQueue();
        }

        // a player interrupted its hop at x/y, the server moved it from the hop end
        // a turn walk goes on to aimX/aimY from where it's drawn, drawn too far away it catches up as usual
        // a stand, spell or spin kick stops the hop where it's drawn, then it's parsed as usual, which walks to x/y first if that's another grid

        if(smA.flags & ACTF_INTERRUPT){
            if(auto hero = dynamic_cast<Hero *>(coPtr)){
                if(smA.action.type == ACTION_MOVE){
                    if(hero->interruptAt(smA.action)){
                        return;
                    }
                }
                else{
                    hero->interruptHop();
                }
            }
        }

        coPtr->parseAction(smA.action);
        switch(smA.action.type){
            case ACTION_SPACEMOVE:
                {
                    if(smA.UID == m_myHeroUID){
                        centerMyHero();
                    }
                    return;
                }
            default:
                {
                    return;
                }
        }
        return;
    }

    // map doesn't change
    // action from an non-existing charobject, may need query

    switch(uidf::getUIDType(smA.UID)){
        case UID_PLY:
            {
                // do query only for player
                // can't create new player based on action information
                queryCORecord(smA.UID);
                return;
            }
        case UID_MON:
            {
                switch(smA.action.type){
                    case ACTION_SPAWN:
                        {
                            onActionSpawn(smA.UID, smA.masterUID, smA.action);
                            return;
                        }
                    default:
                        {
                            switch(uidf::getMonsterID(smA.UID)){
                                case DBCOM_MONSTERID(u8"变异骷髅"):
                                    {
                                        if(!m_actionBlocker.contains(smA.UID)){
                                            m_coList[smA.UID].reset(new ClientTaoSkeleton(smA.UID, smA.masterUID, this, smA.action));
                                            queryUIDBuff(smA.UID);
                                        }
                                        return;
                                    }
                                case DBCOM_MONSTERID(u8"超强骷髅"):
                                    {
                                        if(!m_actionBlocker.contains(smA.UID)){
                                            m_coList[smA.UID].reset(new ClientTaoSkeletonExt(smA.UID, smA.masterUID, this, smA.action));
                                            queryUIDBuff(smA.UID);
                                        }
                                        return;
                                    }
                                case DBCOM_MONSTERID(u8"神兽"):
                                    {
                                        if(!m_actionBlocker.contains(smA.UID)){
                                            m_coList[smA.UID].reset(new ClientTaoDog(smA.UID, smA.masterUID, this, smA.action));
                                            queryUIDBuff(smA.UID);
                                        }
                                        return;
                                    }
                                default:
                                    {
                                        m_coList[smA.UID].reset(ClientMonster::create(smA.UID, smA.masterUID, this, smA.action));
                                        queryUIDBuff(smA.UID);
                                        return;
                                    }
                            }
                            return;
                        }
                }
                return;
            }
        case UID_NPC:
            {
                m_coList[smA.UID].reset(new ClientNPC(smA.UID, this, smA.action));
                queryCOName(smA.UID);
                return;
            }
        default:
            {
                return;
            }
    }
}

void ProcessRun::on_SM_CORECORD(const uint8_t *bufPtr, size_t)
{
    const auto smCOR = ServerMsg::conv<SMCORecord>(bufPtr);
    if(smCOR.mapUID != mapUID()){
        return;
    }

    const auto markAltName = stdf::guard([&smCOR, this]()
    {
        if(smCOR.flags & ACTF_ALTNAME){
            if(auto monPtr = dynamic_cast<ClientMonster *>(findUID(smCOR.UID, false))){
                monPtr->markAltName();
            }
        }
    });

    if(auto p = m_coList.find(smCOR.UID); p != m_coList.end()){
        p->second->parseAction(smCOR.action);
        return;
    }

    // only create a new CO if it is within my hero's view range
    // otherwise a late/stale record could recreate a CO that has already left view

    const auto [cordX, cordY] = [&smCOR]() -> std::tuple<int, int>
    {
        switch(smCOR.action.type){
            case ACTION_MOVE:
            case ACTION_SPACEMOVE:
                {
                    return smCOR.action.aimLoc();
                }
            default:
                {
                    return smCOR.action.loc();
                }
        }
    }();

    if(!inMyHeroView(cordX, cordY)){
        return;
    }

    switch(uidf::getUIDType(smCOR.UID)){
        case UID_MON:
            {
                m_coList[smCOR.UID].reset(ClientMonster::create(smCOR.UID, smCOR.Monster.masterUID, this, smCOR.action));
                queryUIDBuff(smCOR.UID);
                break;
            }
        case UID_PLY:
            {
                auto heroPtr = new Hero(smCOR.UID, smCOR.Player.gender, smCOR.Player.job, this, smCOR.action, smCOR.Player.horse);
                heroPtr->setTeamLeader(smCOR.Player.teamLeader);
                heroPtr->setStallSelling(smCOR.Player.stall);

                m_coList[smCOR.UID].reset(heroPtr);
                queryUIDBuff(smCOR.UID);
                queryPlayerWLDesp(smCOR.UID);
                queryCOName(smCOR.UID);
                queryPlayerGuild(uidf::getPlayerDBID(smCOR.UID));
                break;
            }
        default:
            {
                break;
            }
    }
}

void ProcessRun::on_SM_HEALTH(const uint8_t *buf, size_t bufSize)
{
    auto sdH = cerealf::deserialize<SDHealth>(buf, bufSize);
    if(auto p = findUID(sdH.uid)){
        p->updateHealth(std::move(sdH));
    }
}

void ProcessRun::on_SM_BUFFIDLIST(const uint8_t *buf, size_t bufSize)
{
    auto sdBIDL = cerealf::deserialize<SDBuffIDList>(buf, bufSize);
    if(auto p = findUID(sdBIDL.uid)){
        p->setBuffIDList(std::move(sdBIDL));
    }
}

void ProcessRun::on_SM_NEXTSTRIKE(const uint8_t *, size_t)
{
    getMyHero()->setNextStrike(true);
}

void ProcessRun::on_SM_NOTIFYDEAD(const uint8_t *bufPtr, size_t)
{
    SMNotifyDead stSMND;
    std::memcpy(&stSMND, bufPtr, sizeof(stSMND));

    if(auto p = findUID(stSMND.UID)){
        p->parseAction(ActionDie
        {
            .x = p->x(),
            .y = p->y(),
        });
    }
}

void ProcessRun::on_SM_DEADFADEOUT(const uint8_t *bufPtr, size_t)
{
    SMDeadFadeOut stSMDFO;
    std::memcpy(&stSMDFO, bufPtr, sizeof(stSMDFO));

    if(stSMDFO.mapUID == mapUID()){
        if(auto p = findUID(stSMDFO.UID)){
            p->deadFadeOut();
        }
    }
}

void ProcessRun::on_SM_EXP(const uint8_t *buf, size_t)
{
    const auto smExp = ServerMsg::conv<SMExp>(buf);
    const auto currExp = getMyHero()->getExp();

    getMyHero()->setExp(smExp.exp);
    if((smExp.exp > currExp) && (currExp > 0)){
        addCBLog(CBLOG_SYS, u8"你获得了经验值%llu", to_llu(smExp.exp - currExp));
    }
}

void ProcessRun::on_SM_BUFF(const uint8_t *buf, size_t)
{
    const auto smB = ServerMsg::conv<SMBuff>(buf);
    if(auto coPtr = findUID(smB.uid)){
        coPtr->setBuff(smB.type, smB.state);
    }
}

void ProcessRun::on_SM_MISS(const uint8_t *bufPtr, size_t)
{
    SMMiss stSMM;
    std::memcpy(&stSMM, bufPtr, sizeof(stSMM));

    if(auto p = findUID(stSMM.UID)){
        int nX = p->x() * SYS_MAPGRIDXP + SYS_MAPGRIDXP / 2 - 20;
        int nY = p->y() * SYS_MAPGRIDYP - SYS_MAPGRIDYP * 1;
        addAscendStr(ASCENDSTR_MISS, 0, nX, nY);
    }
}

void ProcessRun::on_SM_PING(const uint8_t *bufPtr, size_t)
{
    if(m_lastPingDone){
        throw fflpanic("received echo while no ping has been sent to server");
    }

    const auto currTick = SDL_GetTicks();
    const auto smP = ServerMsg::conv<SMPing>(bufPtr);

    if(currTick < smP.Tick){
        throw fflpanic("invalid ping tick: {} -> {}", smP.Tick, currTick);
    }

    m_lastPingDone = true;
    addCBLog(CBLOG_SYS, u8"延迟%llums", to_llu(currTick - smP.Tick));
}

void ProcessRun::on_SM_BUYERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smBE = ServerMsg::conv<SMBuyError>(buf, bufSize);
    switch(smBE.error){
        case BUYERR_INSUFFCIENT:
            {
                addCBLog(CBLOG_ERR, u8"金币不够");
                break;
            }
        case BUYERR_STALLSELLING:
            {
                addCBLog(CBLOG_ERR, u8"无法在摆摊时购买");
                break;
            }
        case BUYERR_BADCOUNT:
            {
                addCBLog(CBLOG_ERR, u8"无效的购买数量");
                break;
            }
        default:
            {
                addCBLog(CBLOG_ERR, u8"购买失败");
                break;
            }
    }
}

void ProcessRun::on_SM_BUYSUCCEED(const uint8_t *buf, size_t)
{
    const auto smBS = ServerMsg::conv<SMBuySucceed>(buf);
    dynamic_cast<PurchaseBoard *>(getWidget("PurchaseBoard"))->onBuySucceed(smBS.npcUID, smBS.itemID, smBS.seqID);
}

void ProcessRun::on_SM_GROUNDITEMIDLIST(const uint8_t *buf, size_t bufSize)
{
    const auto sdGIIDL = cerealf::deserialize<SDGroundItemIDList>(buf, bufSize);
    if(sdGIIDL.mapUID != mapUID()){
        return;
    }

    for(const auto &[x, y, itemIDList]: sdGIIDL.gridItemIDList){
        if(!onMap(x, y)){
            throw fflpanic("invalid grid: x= {}, y = {}", x, y);
        }

        clearGroundItemIDList(x, y);
        for(const auto itemID: itemIDList){
            if(!DBCOM_ITEMRECORD(itemID)){
                throw fflpanic("invalid itemID = {}", itemID);
            }
            addGroundItemID(itemID, x, y);
        }
    }
}

void ProcessRun::on_SM_SAFEZONELIST(const uint8_t *buf, size_t bufSize)
{
    m_safeZoneList = cerealf::deserialize<SDSafeZoneList>(buf, bufSize);
    resetSafeZoneEdge();
}

void ProcessRun::on_SM_GROUNDFIREWALLLIST(const uint8_t *buf, size_t bufSize)
{
    const auto sdGFWL = cerealf::deserialize<SDGroundFireWallList>(buf, bufSize);
    if(sdGFWL.mapUID != mapUID()){
        return;
    }

    for(auto p = sdGFWL.fireWallList.begin(); p != sdGFWL.fireWallList.end(); ++p){
        fflassert(p->count >= 0);
        fflassert(onMap(p->x, p->y));

        std::vector<FireWall_RUN *> runList;
        for(auto imagic = m_fixedLocMagicList.begin(); imagic != m_fixedLocMagicList.end(); imagic++){
            if(true
                    && imagic->get()->x() == p->x
                    && imagic->get()->y() == p->y
                    && imagic->get()->checkMagic(u8"火墙", u8"运行")){
                if(auto magicPtr = dynamic_cast<FireWall_RUN *>(imagic->get()); magicPtr && !magicPtr->hasFadeOut()){
                    runList.push_back(magicPtr);
                }
            }
        }

        // damage is done by server
        // client side firewall doesn't need to keep caster infomation

        if(const int irunDiff = to_d(runList.size()) - p->count; irunDiff != 0){
            if(irunDiff > 0){
                for(int i = 0; i < irunDiff; ++i){
                    constexpr int fadeOutTime = 3000;
                    runList[i]->setFadeOut(fadeOutTime);
                    addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FireAshEffect_RUN
                    {
                        p->x,
                        p->y,
                        fadeOutTime, // use fadeOutTime as FireAsh fadeIn time
                    }));
                }
            }
            else{
                for(int i = 0; i < std::abs(irunDiff); ++i){
                    addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FireWall_RUN
                    {
                        p->x,
                        p->y,
                    }))->addTrigger([this](BaseMagic *magic)
                    {
                        if(const auto fireWallMagic = dynamic_cast<FireWall_RUN *>(magic)){
                            if(const auto seffIDOpt = fireWallMagic->getSeffID(); seffIDOpt.has_value()){
                                playSoundEffectAt(seffIDOpt.value(), fireWallMagic->x(), fireWallMagic->y());
                            }
                        }
                        return true;
                    });
                }
            }
        }
    }
}

void ProcessRun::on_SM_CASTMAGIC(const uint8_t *bufPtr, size_t)
{
    const auto smCM = ServerMsg::conv<SMCastMagic>(bufPtr);
    const auto &mr = DBCOM_MAGICRECORD(smCM.Magic);

    if(!mr){
        return;
    }

    addCBLog(CBLOG_SYS, u8"使用魔法: %s", mr.name);
    switch(smCM.Magic){
        case DBCOM_MAGICID(u8"魔法盾"):
            {
                if(auto coPtr = findUID(smCM.UID)){
                    coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"魔法盾", u8"运行")))->addOnDone([smCM, this](BaseMagic *)
                    {
                        if(auto coPtr = findUID(smCM.UID)){
                            coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"魔法盾", u8"持续")));
                        }
                    });
                }
                return;
            }
        case DBCOM_MAGICID(u8"阴阳法环"):
            {
                if(auto coPtr = findUID(smCM.UID)){
                    coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"阴阳法环", u8"运行")))->addOnDone([smCM, this](BaseMagic *)
                    {
                        if(auto coPtr = findUID(smCM.UID)){
                            coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new TaoYellowBlueRing()));
                        }
                    });
                }
                return;
            }
        case DBCOM_MAGICID(u8"雷电术"):
        case DBCOM_MAGICID(u8"沃玛教主_雷电术"):
            {
                if(auto coPtr = findUID(smCM.AimUID)){
                    coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new Thunderbolt()))->addTrigger([smCM, this](BaseMagic *magic)
                    {
                        if(auto targetPtr = findUID(smCM.AimUID)){
                            if(const auto seffIDOpt = magic->getSeffID(); seffIDOpt.has_value()){
                                targetPtr->playSoundEffect(seffIDOpt.value());
                            }
                        }
                        return true;
                    });
                }
                return;
            }
        case DBCOM_MAGICID(u8"灵魂火符"):
            {
                return;
            }
        default:
            {
                break;
            }
    }
}

void ProcessRun::on_SM_CODISAPPEAR(const uint8_t *bufPtr, size_t)
{
    const auto smCOD = ServerMsg::conv<SMCODisappear>(bufPtr);
    if(smCOD.mapUID == mapUID()){
        fflassert(smCOD.UID);
        fflassert(smCOD.UID != m_myHeroUID);

        m_actionBlocker.erase(smCOD.UID);
        m_coList.erase(smCOD.UID);
    }
}

void ProcessRun::on_SM_VIEWRANGE(const uint8_t *bufPtr, size_t)
{
    getMyHero()->setViewRange(ServerMsg::conv<SMViewRange>(bufPtr).viewRange);
}

void ProcessRun::on_SM_OFFLINE(const uint8_t *bufPtr, size_t)
{
    // a server stop logs my hero out
    // the connection closes right after its SM_OFFLINE

    const auto smO = ServerMsg::conv<SMOffline>(bufPtr);
    if(smO.UID == m_myHeroUID){
        return;
    }

    if(smO.mapUID == mapUID()){
        m_coList.erase(smO.UID);
        // if(auto coPtr = findUID(smO.UID)){
        //     coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"瞬息移动", u8"启动")));
        // }
    }
}

void ProcessRun::on_SM_REVIVE(const uint8_t *bufPtr, size_t)
{
    // revive is a system relocation, not an action
    // dead body may still have MOTION_DIE as current motion, which can not be flushed, so drop all pending motions
    // health and the stand-up action come by following SM_HEALTH and SM_ACTION

    const auto smR = ServerMsg::conv<SMRevive>(bufPtr);

    dynamic_cast<MyHero *>(m_coList.at(m_myHeroUID).get())->clearActionQueue();
    relocateMyHero(smR.mapUID, smR.x, smR.y, smR.direction);
}

void ProcessRun::on_SM_LOGOUTOK(const uint8_t *, size_t)
{
    g_client->requestProcess<ProcessSelectChar>();
}

void ProcessRun::on_SM_PICKUPERROR(const uint8_t *buf, size_t)
{
    const auto smPUE = ServerMsg::conv<SMPickUpError>(buf);
    if(smPUE.failedItemID){
        if(const auto &ir = DBCOM_ITEMRECORD(smPUE.failedItemID)){
            addCBLog(CBLOG_SYS, u8"无法捡起%s", to_cstr(ir.name));
        }
        else{
            addCBLog(CBLOG_SYS, u8"无法捡起物品ID = %llu", to_llu(smPUE.failedItemID));
        }
    }
    else{
        addCBLog(CBLOG_SYS, u8"当前无法捡起物品，请稍后再试");
    }
}

void ProcessRun::on_SM_STARTINVOP(const uint8_t *buf, size_t size)
{
    fflassert(buf);
    fflassert(size > 0);
    auto invBoardPtr = dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"));

    invBoardPtr->setShow(true);
    invBoardPtr->moveAt(DIR_UPRIGHT, g_sdlDevice->getWindowLogicalWidth() - 1, 0);
    invBoardPtr->startInvOp(cerealf::deserialize<SDStartInvOp>(buf, size));
}

void ProcessRun::on_SM_GOLD(const uint8_t *buf, size_t)
{
    auto myHeroPtr = getMyHero();
    const auto lastGold = myHeroPtr->getGold();
    const auto newGold = to_uz(ServerMsg::conv<SMGold>(buf).gold);

    myHeroPtr->setGold(newGold);
    if(lastGold < newGold){
        addCBLog(CBLOG_SYS, u8"你获得了%zu金币", newGold - lastGold);
    }
    else if(lastGold > newGold){
        addCBLog(CBLOG_SYS, u8"你失去了%zu金币", lastGold - newGold);
    }
}

void ProcessRun::on_SM_INVOPCOST(const uint8_t *buf, size_t)
{
    const auto smIOPC = ServerMsg::conv<SMInvOpCost>(buf);
    dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"))->setInvOpCost(smIOPC.invOp, smIOPC.itemID, smIOPC.seqID, smIOPC.cost);
}

void ProcessRun::on_SM_NPCXMLLAYOUT(const uint8_t *buf, size_t bufSize)
{
    const auto sdNPCXMLL = cerealf::deserialize<SDNPCXMLLayout>(buf, bufSize);
    auto npcChatBoardPtr  = dynamic_cast<NPCChatBoard  *>(getGUIManager()->getWidget("NPCChatBoard"));
    auto purchaseBoardPtr = dynamic_cast<PurchaseBoard *>(getGUIManager()->getWidget("PurchaseBoard"));

    npcChatBoardPtr->loadXML(sdNPCXMLL.npcUID, sdNPCXMLL.eventPath.c_str(), sdNPCXMLL.xmlLayout.c_str());
    npcChatBoardPtr->setShow(true);
    purchaseBoardPtr->close();
}

void ProcessRun::on_SM_NPCSELL(const uint8_t *buf, size_t bufSize)
{
    auto sdNPCS = cerealf::deserialize<SDNPCSell>(buf, bufSize);
    auto purchaseBoardPtr = dynamic_cast<PurchaseBoard *>(getGUIManager()->getWidget("PurchaseBoard"));
    auto npcChatBoardPtr  = dynamic_cast<NPCChatBoard  *>(getGUIManager()->getWidget("NPCChatBoard"));

    if(npcChatBoardPtr->show()){
        // purchaseBoardPtr->moveTo(npcChatBoardPtr->x(), npcChatBoardPtr->y() + npcChatBoardPtr->h());
        purchaseBoardPtr->moveTo(0, 0 + npcChatBoardPtr->h());
    }
    else{
        purchaseBoardPtr->moveTo(0, 0);
    }

    purchaseBoardPtr->loadSell(sdNPCS.npcUID, std::move(sdNPCS.itemList));
    purchaseBoardPtr->setShow(true);
}

void ProcessRun::on_SM_TEXT(const uint8_t *buf, size_t bufSize)
{
    addCBLog(CBLOG_SYS, u8"%s", std::string(buf, buf + bufSize).c_str());
}

void ProcessRun::on_SM_PARTEXT(const uint8_t *buf, size_t bufSize)
{
    addCBParLog(u8"%s", std::string(buf, buf + bufSize).c_str());
}

void ProcessRun::on_SM_PLAYERWLDESP(const uint8_t *buf, size_t bufSize)
{
    auto sdUIDWLD = cerealf::deserialize<SDUIDWLDesp>(buf, bufSize);
    if(uidf::getUIDType(sdUIDWLD.uid) != UID_PLY){
        throw fflpanic("invalid uid type: {}", uidf::getUIDTypeCStr(sdUIDWLD.uid));
    }

    if(auto playerPtr = dynamic_cast<Hero *>(findUID(sdUIDWLD.uid)); playerPtr){
        playerPtr->setWLDesp(std::move(sdUIDWLD.desp));
    }
}

void ProcessRun::on_SM_PLAYERTEAMLEADER(const uint8_t *buf, size_t bufSize)
{
    const auto smPTL = ServerMsg::conv<SMPlayerTeamLeader>(buf, bufSize);
    if(auto heroPtr = dynamic_cast<Hero *>(findUID(smPTL.uid))){
        heroPtr->setTeamLeader(smPTL.teamLeader);
    }
}

void ProcessRun::on_SM_CONAME(const uint8_t *buf, size_t bufSize)
{
    auto sdCON = cerealf::deserialize<SDCOName>(buf, bufSize);
    if(auto coPtr = findUID(sdCON.uid, false)){
        if(auto heroPtr = dynamic_cast<Hero *>(coPtr)){
            fflassert(sdCON.nameColor.has_value(), uidf::getUIDString(sdCON.uid));
            heroPtr->setName(sdCON.name.c_str(), sdCON.nameColor.value());
        }
        else if(auto npcPtr = dynamic_cast<ClientNPC *>(coPtr)){
            npcPtr->setName(std::move(sdCON.name));
        }
        else if(auto monPtr = dynamic_cast<ClientMonster *>(coPtr)){
            monPtr->setAltName(std::move(sdCON.name));
        }
    }
}

void ProcessRun::on_SM_STRIKEGRID(const uint8_t *buf, size_t)
{
    const auto smSG = ServerMsg::conv<SMStrikeGrid>(buf);
    m_strikeGridList[{smSG.x, smSG.y}] = hres_tstamp().to_msec();
}

void ProcessRun::on_SM_UPDATEITEM(const uint8_t *buf, size_t bufSize)
{
    const auto sdUI = cerealf::deserialize<SDUpdateItem>(buf, bufSize);
    const auto &ir = DBCOM_ITEMRECORD(sdUI.item.itemID);
    if(!ir){
        throw fflpanic("bad item: itemID = {}", sdUI.item.itemID);
    }

    const auto changed = getMyHero()->getInvPack().update(sdUI.item);
    dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"))->reloadItemText(sdUI.item.itemID, sdUI.item.seqID);

    if(changed != 0){
        if(ir.canStack()){
            addCBLog(CBLOG_SYS, u8"你%s了%d个%s", to_cstr((changed > 0) ? u8"获得" : u8"失去"), std::abs(changed), to_cstr(ir.name));
        }
        else{
            addCBLog(CBLOG_SYS, u8"你%s了%s", to_cstr((changed > 0) ? u8"获得" : u8"失去"), to_cstr(ir.name));
        }
    }

    if(changed > 0){
        dynamic_cast<ControlBoard *>(getWidget("ControlBoard"))->getButton("Inventory")->setBlinkTime(100, 100, 5000);
    }
}

void ProcessRun::on_SM_REMOVEITEM(const uint8_t *buf, size_t)
{
    const auto smRI = ServerMsg::conv<SMRemoveItem>(buf);
    dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"))->removeItem(smRI.itemID, smRI.seqID, smRI.count);
}

void ProcessRun::on_SM_REMOVESECUREDITEM(const uint8_t *buf, size_t)
{
    const auto smRI = ServerMsg::conv<SMRemoveSecuredItem>(buf);
    dynamic_cast<SecuredItemListBoard *>(getWidget("SecuredItemListBoard"))->removeItem(smRI.itemID, smRI.seqID);
}

void ProcessRun::on_SM_INVENTORY(const uint8_t *buf, size_t bufSize)
{
    getMyHero()->getInvPack().setInventory(cerealf::deserialize<SDInventory>(buf, bufSize));
}

void ProcessRun::on_SM_BELT(const uint8_t *buf, size_t bufSize)
{
    getMyHero()->setBelt(cerealf::deserialize<SDBelt>(buf, bufSize));
}

void ProcessRun::on_SM_EQUIPWEAR(const uint8_t *buf, size_t bufSize)
{
    auto sdEW = cerealf::deserialize<SDEquipWear>(buf, bufSize);
    if(uidf::getUIDType(sdEW.uid) != UID_PLY){
        throw fflpanic("invalid uid type to equip wear item: {}", uidf::getUIDTypeCStr(sdEW.uid));
    }

    if(auto coPtr = dynamic_cast<Hero *>(findUID(sdEW.uid))){
        coPtr->setWLItem(sdEW.wltype, std::move(sdEW.item), sdEW.uid == m_myHeroUID);
    }
}

void ProcessRun::on_SM_WEARITEMDURATION(const uint8_t *buf, size_t)
{
    const auto smWID = ServerMsg::conv<SMWearItemDuration>(buf);
    if(auto item = getMyHero()->getWLItem(smWID.wltype)){
        if(smWID.duration[0] < item.duration[0]){
            const auto &ir = DBCOM_ITEMRECORD(item.itemID);
            if(smWID.duration[0] == 0){
                addCBLog(CBLOG_ERR, u8"%s的持久已经耗尽，请立即修复！", to_cstr(ir.name));
            }
            else{
                addCBLog(CBLOG_ERR, u8"%s的持久下降到%d/%d", to_cstr(ir.name), to_d(smWID.duration[0]), to_d(smWID.duration[1]));
            }
        }

        item.duration[0] = smWID.duration[0];
        item.duration[1] = smWID.duration[1];
        getMyHero()->setWLItem(smWID.wltype, std::move(item), false);
    }
}

void ProcessRun::on_SM_EQUIPWEARERROR(const uint8_t *buf, size_t)
{
    const auto smEWE = ServerMsg::conv<SMEquipWearError>(buf);
    switch(smEWE.error){
        case EQWERR_NOITEM:
        case EQWERR_BADITEM:
            {
                addCBLog(CBLOG_ERR, u8"无效的物品");
                return;
            }
        case EQWERR_BADWLTYPE:
            {
                addCBLog(CBLOG_ERR, u8"无法放置：%s", to_cstr(DBCOM_ITEMRECORD(smEWE.itemID).name));
                return;
            }
        case EQWERR_JOB:
            {
                addCBLog(CBLOG_ERR, u8"职业不符");
                return;
            }
        case EQWERR_LEVEL:
            {
                addCBLog(CBLOG_ERR, u8"等级不足");
                return;
            }
        case EQWERR_DC:
            {
                addCBLog(CBLOG_ERR, u8"攻击力不足");
                return;
            }
        case EQWERR_MC:
            {
                addCBLog(CBLOG_ERR, u8"魔法力不足");
                return;
            }
        case EQWERR_SC:
            {
                addCBLog(CBLOG_ERR, u8"精神力不足");
                return;
            }
        case EQWERR_STALLSELLING:
            {
                addCBLog(CBLOG_ERR, u8"无法在摆摊时更换装备");
                return;
            }
        default:
            {
                return;
            }
    }
}

void ProcessRun::on_SM_GRABWEAR(const uint8_t *buf, size_t bufSize)
{
    auto sdGW = cerealf::deserialize<SDGrabWear>(buf, bufSize);
    if(!sdGW.item){
        throw fflpanic("invalid wear item: {}", to_cstr(sdGW.item.str()));
    }

    const auto wltype = to_d(sdGW.wltype);
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        throw fflpanic("invalid wear grid type: {}", wltype);
    }

    auto myHeroPtr = getMyHero();
    auto &invPackRef = myHeroPtr->getInvPack();

    myHeroPtr->setWLItem(wltype, {});
    if(auto currItem = invPackRef.getGrabbedItem()){
        invPackRef.add(std::move(currItem));
    }
    invPackRef.setGrabbedItem(std::move(sdGW.item));
    floatTouchItemAtPointer();
}

void ProcessRun::on_SM_GRABWEARERROR(const uint8_t *buf, size_t)
{
    const auto smGWE = ServerMsg::conv<SMGrabWearError>(buf);
    switch(smGWE.error){
        case GWERR_BIND:
            {
                addCBLog(CBLOG_ERR, u8"无法取下装备");
                return;
            }
        case GWERR_STALLSELLING:
            {
                addCBLog(CBLOG_ERR, u8"无法在摆摊时取下装备");
                return;
            }
        case GWERR_NOITEM:
        default:
            {
                break;
            }
    }
}

void ProcessRun::on_SM_EQUIPBELT(const uint8_t *buf, size_t bufSize)
{
    auto sdEB = cerealf::deserialize<SDEquipBelt>(buf, bufSize);
    const auto &ir = DBCOM_ITEMRECORD(sdEB.item.itemID);
    if(!ir.canBelt()){
        throw fflpanic("invalid item to equip belt: {}", to_cstr(sdEB.item.str()));
    }
    getMyHero()->setBelt(sdEB.slot, std::move(sdEB.item));
}

void ProcessRun::on_SM_EQUIPBELTERROR(const uint8_t *buf, size_t)
{
    const auto smEBE = ServerMsg::conv<SMEquipBeltError>(buf);
    switch(smEBE.error){
        case EQBERR_NOITEM:
        case EQBERR_BADITEM:
            {
                addCBLog(CBLOG_ERR, u8"无效的物品");
                return;
            }
        case EQBERR_BADITEMTYPE:
            {
                addCBLog(CBLOG_ERR, u8"无法装备：%s", to_cstr(DBCOM_ITEMRECORD(smEBE.itemID).name));
                return;
            }
        case EQBERR_STALLSELLING:
            {
                addCBLog(CBLOG_ERR, u8"无法在摆摊时放入腰带");
                return;
            }
        default:
            {
                return;
            }
    }
}

void ProcessRun::on_SM_GRABBELT(const uint8_t *buf, size_t bufSize)
{
    auto sdGB = cerealf::deserialize<SDGrabBelt>(buf, bufSize);
    if(!sdGB.item){
        throw fflpanic("invalid belt item: {}", to_cstr(sdGB.item.str()));
    }

    const auto slot = to_d(sdGB.slot);
    if(!(slot >= 0 && slot < 6)){
        throw fflpanic("invalid belt slot: {}", slot);
    }

    auto myHeroPtr = getMyHero();
    auto &invPackRef = myHeroPtr->getInvPack();

    myHeroPtr->setBelt(sdGB.slot, {});
    if(std::exchange(m_grabBeltToBag.at(slot), false)){
        invPackRef.add(std::move(sdGB.item));
        return;
    }

    if(auto currItem = invPackRef.getGrabbedItem()){
        invPackRef.add(std::move(currItem));
    }
    invPackRef.setGrabbedItem(std::move(sdGB.item));
    floatTouchItemAtPointer();
}

void ProcessRun::on_SM_GRABBELTERROR(const uint8_t *buf, size_t)
{
    const auto smGBE = ServerMsg::conv<SMGrabBeltError>(buf);
    m_grabBeltToBag.fill(false); // error has no slot

    switch(smGBE.error){
        case GBERR_STALLSELLING:
            {
                addCBLog(CBLOG_ERR, u8"无法在摆摊时取下腰带物品");
                return;
            }
        default:
            {
                break;
            }
    }
}

void ProcessRun::on_SM_CREATECHATGROUP(const uint8_t *buf, size_t size)
{
    const auto sdCP = cerealf::deserialize<SDChatPeer>(buf, size);
    dynamic_cast<FriendChatBoard *>(getWidget("FriendChatBoard"))->addGroup(sdCP);
}

void ProcessRun::on_SM_STARTINPUT(const uint8_t *buf, size_t bufSize)
{
    const auto sdSI = cerealf::deserialize<SDStartInput>(buf, bufSize);
    auto inputBoardPtr = dynamic_cast<InputStringBoard *>(getWidget("InputStringBoard"));

    inputBoardPtr->waitInput(
    {
        .layoutString = to_u8rawstr(sdSI.title),
        .security = sdSI.security,
        .ime = getRuntimeConfig<RTCFG_IME>(),
        .onAccept = [uid = sdSI.uid, commitTag = sdSI.commitTag, this](std::u8string input)
        {
            sendNPCEvent(uid, {}, commitTag, to_cstr(input));
        },
    });
}

void ProcessRun::on_SM_SHOWSECUREDITEMLIST(const uint8_t *buf, size_t bufSize)
{
    auto chatBoardPtr = dynamic_cast<NPCChatBoard *>(getWidget("NPCChatBoard"));
    auto itemBoardPtr = dynamic_cast<SecuredItemListBoard *>(getWidget("SecuredItemListBoard"));

    if(chatBoardPtr->show()){
        // itemBoardPtr->moveTo(chatBoardPtr->x(), chatBoardPtr->y() + chatBoardPtr->h());
        itemBoardPtr->moveTo(0, 0 + chatBoardPtr->h());
    }
    else{
        itemBoardPtr->moveTo(0, 0);
    }

    itemBoardPtr->setItemList(std::move(cerealf::deserialize<SDShowSecuredItemList>(buf, bufSize).itemList));
    itemBoardPtr->setShow(true);

    auto invBoardPtr = dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"));
    invBoardPtr->setShow(true);
    invBoardPtr->moveAt(DIR_UPRIGHT, g_sdlDevice->getWindowLogicalWidth() - 1, 0);
}

void ProcessRun::on_SM_TEAMCANDIDATE(const uint8_t *buf, size_t bufSize)
{
    auto sdTC = cerealf::deserialize<SDTeamCandidate>(buf, bufSize);
    addCBLog(CBLOG_SYS, u8"%s申请加入队伍", sdTC.player.name.c_str());
    dynamic_cast<TeamStateBoard *>(getWidget("TeamStateBoard"))->addTeamCandidate(std::move(sdTC));
}

void ProcessRun::on_SM_TEAMINFO(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<TeamStateBoard *>(getWidget("TeamStateBoard"))->setNearbyTeamInfo(cerealf::deserialize<SDTeamInfo>(buf, bufSize));
}

void ProcessRun::on_SM_TEAMMEMBERLIST(const uint8_t *buf, size_t bufSize)
{
    auto sdTML = cerealf::deserialize<SDTeamMemberList>(buf, bufSize);
    bool inTeam = std::ranges::any_of(sdTML.memberList, [this](const auto &member)
    {
        return member.uid == getMyHeroUID();
    });

    if(inTeam && m_cursorState == CURSOR_TEAMFLAG){
        setCursor(CURSOR_DEFAULT);
    }

    dynamic_cast<TeamStateBoard *>(getWidget("TeamStateBoard"))->setTeamMemberList(std::move(sdTML));
}

void ProcessRun::on_SM_TEAMERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smTE = ServerMsg::conv<SMTeamError>(buf, bufSize);
    switch(smTE.error){
        case TEAMERR_INTEAM:
            {
                addCBLog(CBLOG_ERR, u8"你已经在队伍中");
                break;
            }
        case TEAMERR_NOTLEADER:
            {
                addCBLog(CBLOG_ERR, u8"你不是队长");
                break;
            }
        case TEAMERR_BADREQUIREMENT:
            {
                addCBLog(CBLOG_ERR, u8"队伍要求设置无效");
                break;
            }
        case TEAMERR_NOTEAM:
            {
                addCBLog(CBLOG_ERR, u8"对方没有队伍");
                break;
            }
        case TEAMERR_FULL:
            {
                addCBLog(CBLOG_ERR, u8"队伍已满");
                break;
            }
        case TEAMERR_REQUIREMENT:
            {
                addCBLog(CBLOG_ERR, u8"不满足队伍要求");
                break;
            }
        case TEAMERR_BADCANDIDATE:
            {
                addCBLog(CBLOG_ERR, u8"对方无法加入队伍");
                break;
            }
        case TEAMERR_TRANSFERLEADER:
            {
                addCBLog(CBLOG_ERR, u8"转让队长失败");
                break;
            }
        case TEAMERR_KICKED:
            {
                addCBLog(CBLOG_SYS, u8"你已被移出队伍");
                break;
            }
        case TEAMERR_DISBANDED:
            {
                addCBLog(CBLOG_SYS, u8"队伍已解散");
                break;
            }
        default:
            {
                addCBLog(CBLOG_ERR, u8"组队失败");
                break;
            }
    }
}

void ProcessRun::on_SM_QUESTDESPUPDATE(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<QuestStateBoard *>(getWidget("QuestStateBoard"))->updateQuestDesp(cerealf::deserialize<SDQuestDespUpdate>(buf, bufSize));
}

void ProcessRun::on_SM_QUESTDESPLIST(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<QuestStateBoard *>(getWidget("QuestStateBoard"))->setQuestDesp(cerealf::deserialize<SDQuestDespList>(buf, bufSize));
}

void ProcessRun::on_SM_ADDFRIENDACCEPTED(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<FriendChatBoard *>(getWidget("FriendChatBoard"))->onAddFriendAccepted(cerealf::deserialize<SDChatPeer>(buf, bufSize));
}

void ProcessRun::on_SM_ADDFRIENDREJECTED(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<FriendChatBoard *>(getWidget("FriendChatBoard"))->onAddFriendRejected(cerealf::deserialize<SDChatPeer>(buf, bufSize));
}

void ProcessRun::on_SM_RANKINGLIST(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"))->setRankingList(cerealf::deserialize<SDRankingList>(buf, bufSize));
}

void ProcessRun::on_SM_REQUESTDIRECTTRADE(const uint8_t *buf, size_t)
{
    const auto smDTR = ServerMsg::conv<SMRequestDirectTrade>(buf);
    dynamic_cast<InputStringBoard *>(getWidget("InputStringBoard"))->waitChoice(
    {
        .layoutString = to_u8rawstr(str_printf("<layout><par><t color='red'>%s</t>请求与你交易，是否接受？</par></layout>", smDTR.name.as_rawcstr())),

        .onAccept = [uid = smDTR.uid, this](size_t)
        {
            respondDirectTrade(uid, true);
        },

        .onReject = [uid = smDTR.uid, this]
        {
            respondDirectTrade(uid, false);
        },

        // always answer, the server has no timeout
        // otherwise the requester stays busy and can't trade with anyone
        .onCancel = [uid = smDTR.uid, this]
        {
            respondDirectTrade(uid, false);
        },
    });
}

void ProcessRun::on_SM_STARTDIRECTTRADE(const uint8_t *buf, size_t)
{
    const auto smSDT = ServerMsg::conv<SMStartDirectTrade>(buf);

    dynamic_cast<HeroStateBoard *>(getWidget("HeroStateBoard"))->close();
    dynamic_cast<DirectTradeBoard *>(getWidget("DirectTradeBoard"))->beginTrade(smSDT.uid, smSDT.name.as_rawcstr());
}

// SM_UPDATEDIRECTTRADE is used both as the acknowledgement for this client's
// offer and as the live broadcast of the peer offer. The embedded owner UID
// routes the canonical snapshot to the correct side of the board.
void ProcessRun::on_SM_UPDATEDIRECTTRADE(const uint8_t *buf, size_t bufSize)
{
    const auto offer = cerealf::deserialize<SDDirectTradeOffer>(buf, bufSize);
    auto tradeBoard = dynamic_cast<DirectTradeBoard *>(getWidget("DirectTradeBoard"));

    if(offer.uid == tradeBoard->peerUID()){
        tradeBoard->setPeerOffer(offer);
    }
    else if(const auto hero = getMyHero(); hero && offer.uid == hero->UID()){
        tradeBoard->applyLocalOfferAck(offer);
    }
}

void ProcessRun::on_SM_COMPLETEDIRECTTRADE(const uint8_t *buf, size_t)
{
    const auto smCDT = ServerMsg::conv<SMCompleteDirectTrade>(buf);
    auto tradeBoard = dynamic_cast<DirectTradeBoard *>(getWidget("DirectTradeBoard"));
    if(tradeBoard->peerUID() == smCDT.uid){
        tradeBoard->completeTrade();
    }
}

void ProcessRun::on_SM_CLOSEDIRECTTRADE(const uint8_t *buf, size_t)
{
    const auto smCDT = ServerMsg::conv<SMCloseDirectTrade>(buf);
    auto tradeBoard = dynamic_cast<DirectTradeBoard *>(getWidget("DirectTradeBoard"));
    if(tradeBoard->peerUID() == smCDT.uid){
        tradeBoard->closeTrade(false);
    }
}

void ProcessRun::on_SM_DIRECTTRADEERROR(const uint8_t *buf, size_t)
{
    const auto error = ServerMsg::conv<SMDirectTradeError>(buf).error;
    const char8_t *message = nullptr;

    switch(error){
        case DTRADEERR_BADTARGET       : message = u8"无效的交易目标"; break;
        case DTRADEERR_NOTALLOWED      : message = u8"请先在系统设置中勾选允许交易"; break;
        case DTRADEERR_TARGETNOTALLOWED: message = u8"对方没有开启允许交易"; break;
        case DTRADEERR_BUSY            : message = u8"你正在处理其它交易"; break;
        case DTRADEERR_TARGETBUSY      : message = u8"对方正在处理其它交易"; break;
        case DTRADEERR_DEAD            : message = u8"死亡状态下无法交易"; break;
        case DTRADEERR_TARGETDEAD      : message = u8"无法与死亡的玩家交易"; break;
        case DTRADEERR_TOOFAR          : message = u8"距离过远，无法交易"; break;
        case DTRADEERR_REJECTED        : message = u8"对方拒绝了交易申请"; break;
        case DTRADEERR_OFFLINE         : message = u8"交易目标已经离线"; break;
        case DTRADEERR_BADOFFER        : message = u8"交易物品已经失效"; break;
        case DTRADEERR_BADGOLD         : message = u8"交易金币数量无效"; break;
        case DTRADEERR_LOCKED          : message = u8"交易内容已经锁定"; break;
        case DTRADEERR_NOTREADY        : message = u8"双方尚未完成锁定和确认"; break;
        case DTRADEERR_COMMITFAILED    : message = u8"交易内容已失效，交易取消"; break;
        case DTRADEERR_STALLSELLING    : message = u8"无法在摆摊时交易"; break;
        default                        : message = u8"交易申请失败"; break;
    }

    if(error == DTRADEERR_BADOFFER
            || error == DTRADEERR_BADGOLD
            || error == DTRADEERR_NOTREADY
            || error == DTRADEERR_COMMITFAILED){
        dynamic_cast<DirectTradeBoard *>(getWidget("DirectTradeBoard"))->rejectLocalOffer();
    }
    addCBLog(CBLOG_ERR, u8"%s", to_cstr(message));
}

void ProcessRun::on_SM_NPCERROR(const uint8_t *buf, size_t)
{
    const auto error = ServerMsg::conv<SMNPCError>(buf).error;
    const char8_t *message = nullptr;

    switch(error){
        case NPCE_TOOFAR    : message = u8"距离过远，无法继续对话"; break;
        case NPCE_BADEVENTID  : message = u8"该对话选项已失效"; break;
        case NPCE_STALLSELLING: message = u8"无法在摆摊时与NPC对话"; break;
        default               : message = u8"NPC对话出错"; break;
    }
    addCBLog(CBLOG_ERR, u8"%s", to_cstr(message));
}

void ProcessRun::on_SM_STALL(const uint8_t *buf, size_t bufSize)
{
    auto sdS = cerealf::deserialize<SDStall>(buf, bufSize);
    sdS.dbid = to_u32(getMyHeroDBID());

    getMyHero()->setStall(std::move(sdS));
    const auto &myStall = getMyHero()->getStall();

    if(auto stallBoard = dynamic_cast<StallBoard *>(getWidget("StallBoard")); stallBoard->stallDBID() == myStall.dbid){
        stallBoard->loadStall(myStall);
    }

    if(myStall.selling){
        if(auto invBoard = dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard")); invBoard->getInvOp() == INVOP_STALL){
            invBoard->clearInvOp();
        }
    }
}

void ProcessRun::on_SM_STALLERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smSE = ServerMsg::conv<SMStallError>(buf, bufSize);
    const char8_t *errStr = [&smSE]() -> const char8_t *
    {
        switch(smSE.error){
            case STALLERR_NOTALLOWED: return u8"当前无法摆摊";
            case STALLERR_BUSY      : return u8"交易中，无法进行摆摊操作";
            case STALLERR_DEAD      : return u8"死亡状态无法摆摊";
            case STALLERR_SELLING   : return u8"摊位已开张";
            case STALLERR_NOTSELLING: return u8"摊位未开张";
            case STALLERR_FULL      : return u8"摊位已满";
            case STALLERR_EMPTY     : return u8"摊位没有物品";
            case STALLERR_BADITEM   : return u8"无效的物品";
            case STALLERR_BADPRICE  : return u8"无效的价格";
            case STALLERR_BADNAME   : return u8"无效的摊位名称";
            case STALLERR_BADCOUNT  : return u8"无效的数量";
            case STALLERR_NOGOLD    : return u8"金币不足";
            case STALLERR_SELFBUY   : return u8"不能购买自己的物品";
            case STALLERR_STALE     : return u8"摊位物品已变化，请重新选择";
            case STALLERR_DBFAILED  : return u8"摆摊操作失败";
            default                 : return nullptr;
        }
    }();

    if(errStr){
        addCBLog(CBLOG_ERR, u8"%s", to_cstr(errStr));
    }
    else{
        addCBLog(CBLOG_ERR, u8"摆摊错误：%d", to_d(smSE.error));
    }
}

void ProcessRun::on_SM_PLAYERSTALL(const uint8_t *buf, size_t bufSize)
{
    const auto smPS = ServerMsg::conv<SMPlayerStall>(buf, bufSize);
    const auto dbid = uidf::getPlayerDBID(smPS.uid);
    if(dbid == getMyHeroDBID()){
        return; // handled by SM_STALL
    }

    if(auto heroPtr = dynamic_cast<Hero *>(findUID(smPS.uid, false))){
        heroPtr->setStallSelling(smPS.selling);
    }

    if(!smPS.selling){
        if(auto stallBoard = dynamic_cast<StallBoard *>(getWidget("StallBoard")); stallBoard->stallDBID() == dbid){
            stallBoard->loadStall(SDStall{.dbid = dbid});
        }
    }
}

void ProcessRun::on_SM_PLAYERHORSE(const uint8_t *buf, size_t bufSize)
{
    const auto smPH = ServerMsg::conv<SMPlayerHorse>(buf, bufSize);
    if(auto heroPtr = dynamic_cast<Hero *>(findUID(smPH.uid, false))){
        heroPtr->setHorse(smPH.horse);
    }
}

void ProcessRun::on_SM_MOUNTERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smME = ServerMsg::conv<SMMountError>(buf, bufSize);
    const char8_t *errStr = [&smME]() -> const char8_t *
    {
        switch(smME.error){
            case MNTERR_NOHORSE     : return u8"你没有坐骑";
            case MNTERR_DEAD        : return u8"死亡状态无法骑马";
            case MNTERR_BUSY        : return u8"请先停下再上马";
            case MNTERR_STALLSELLING: return u8"摆摊时不能骑马";
            default                 : return nullptr;
        }
    }();

    if(errStr){
        addCBLog(CBLOG_ERR, u8"%s", to_cstr(errStr));
    }
    else{
        addCBLog(CBLOG_ERR, u8"骑马错误：%d", to_d(smME.error));
    }
}

void ProcessRun::on_SM_STOPSERVERERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smSSE = ServerMsg::conv<SMStopServerError>(buf, bufSize);
    const char8_t *errStr = [&smSSE]() -> const char8_t *
    {
        switch(smSSE.error){
            case STOPERR_NOTGM   : return u8"你没有权限关闭服务器";
            case STOPERR_STOPPING: return u8"服务器正在关闭";
            case STOPERR_FAILED  : return u8"关闭服务器失败";
            default              : return nullptr;
        }
    }();

    if(errStr){
        addCBLog(CBLOG_ERR, u8"%s", to_cstr(errStr));
    }
    else{
        addCBLog(CBLOG_ERR, u8"关闭服务器错误：%d", to_d(smSSE.error));
    }
}

void ProcessRun::on_SM_SERVERSTATUS(const uint8_t *buf, size_t bufSize)
{
    auto sdSS = cerealf::deserialize<SDServerStatus>(buf, bufSize);
    auto rb = dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"));

    if(rb){
        rb->setServerStatus(std::move(sdSS));
    }
}

void ProcessRun::on_SM_SETLANDISCOVERERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smE = ServerMsg::conv<SMSetLanDiscoverError>(buf, bufSize);
    switch(smE.error){
        case LANDISCERR_UNAUTHORIZED:
            {
                addCBLog(CBLOG_ERR, u8"没有权限设置局域网可见性");
                break;
            }
        case LANDISCERR_FAILED:
            {
                addCBLog(CBLOG_ERR, u8"设置局域网可见性失败");
                break;
            }
        default:
            {
                addCBLog(CBLOG_ERR, u8"未知的局域网可见性错误: %d", to_d(smE.error));
                break;
            }
    }
}

void ProcessRun::on_SM_SERVERSTATUSERROR(const uint8_t *buf, size_t bufSize)
{
    auto smSSE = ServerMsg::conv<SMServerStatusError>(buf, bufSize);
    auto rb = dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"));

    switch(smSSE.error){
        case SVRSTSERR_UNAUTHORIZED:
            {
                addCBLog(CBLOG_ERR, u8"没有权限获取服务器状态");
                break;
            }
        case SVRSTSERR_FAILED:
            {
                addCBLog(CBLOG_ERR, u8"获取服务器状态失败");
                break;
            }
        default:
            {
                addCBLog(CBLOG_ERR, u8"未知的服务器状态: %d", to_d(smSSE.error));
                return;
            }
    }

    rb->setServerStatus(std::unexpected(smSSE.error)); // we still setup the error code for GUI text display
}

void ProcessRun::on_SM_QUERYSTALLOK(const uint8_t *buf, size_t bufSize)
{
    auto sdS = cerealf::deserialize<SDStall>(buf, bufSize);
    if(sdS.dbid == getMyHeroDBID()){
        return;
    }

    if(auto heroPtr = dynamic_cast<Hero *>(findUID(uidf::getPlayerUID(sdS.dbid), false))){
        heroPtr->setStallSelling(sdS.selling);
        heroPtr->setStallName(sdS.selling ? sdS.name : std::string{});
    }

    if(auto stallBoard = dynamic_cast<StallBoard *>(getWidget("StallBoard")); stallBoard->stallDBID() == sdS.dbid){
        stallBoard->loadStall(std::move(sdS));
    }
}

void ProcessRun::on_SM_PLAYERGUILD(const uint8_t *buf, size_t bufSize)
{
    auto sdPG = cerealf::deserialize<SDPlayerGuild>(buf, bufSize);
    if(auto heroPtr = dynamic_cast<Hero *>(findUID(uidf::getPlayerUID(sdPG.dbid), false))){
        heroPtr->setGuild(sdPG.guildID, std::move(sdPG.guildName), std::move(sdPG.title));
    }
}

void ProcessRun::on_SM_GUILDWARLIST(const uint8_t *buf, size_t bufSize)
{
    m_guildWarList = cerealf::deserialize<SDGuildWarList>(buf, bufSize);
}

void ProcessRun::on_SM_GUILDINFO(const uint8_t *buf, size_t bufSize)
{
    dynamic_cast<GuildBoard *>(getWidget("GuildBoard"))->setGuildInfo(cerealf::deserialize<SDGuildInfo>(buf, bufSize));
}

void ProcessRun::on_SM_GUILDCHAT(const uint8_t *buf, size_t bufSize)
{
    const auto smGC = ServerMsg::conv<SMGuildChat>(buf, bufSize);
    const std::string content(smGC.content, strnlen(smGC.content, sizeof(smGC.content)));

    addCBLog(CBLOG_SYS, u8"[行会] %s: %s", smGC.name.as_rawcstr(), content.c_str());
    dynamic_cast<GuildBoard *>(getWidget("GuildBoard"))->addChatMessage(smGC.name.to_str(), content);
}

void ProcessRun::on_SM_GUILDERROR(const uint8_t *buf, size_t bufSize)
{
    const auto smGE = ServerMsg::conv<SMGuildError>(buf, bufSize);
    const char8_t *errStr = [&smGE]() -> const char8_t *
    {
        switch(smGE.error){
            case GUILDERR_INGUILD         : return u8"你已经加入了行会";
            case GUILDERR_NOGUILD         : return u8"你没有加入行会";
            case GUILDERR_NOTLEADER       : return u8"只有掌门人才可以这样做";
            case GUILDERR_BADNAME         : return u8"无效的行会名字";
            case GUILDERR_NAMETAKEN       : return u8"行会名字已经被使用";
            case GUILDERR_NOGOLD          : return u8"金币不足";
            case GUILDERR_NOITEM          : return u8"缺少成立行会所需的物品";
            case GUILDERR_BADTARGET       : return u8"无效的目标";
            case GUILDERR_TARGETINGUILD   : return u8"对方已经加入了行会";
            case GUILDERR_NOTMEMBER       : return u8"对方不是本行会成员";
            case GUILDERR_LEADERLEAVE     : return u8"掌门人不能退出行会，请先转让掌门人或解散行会";
            case GUILDERR_NOINVITE        : return u8"行会邀请已经失效";
            case GUILDERR_REJECTED        : return u8"对方拒绝了你的行会邀请";
            case GUILDERR_NOPLAYER        : return u8"没有这个角色";
            case GUILDERR_TARGETNOTALLOWED: return u8"对方不允许加入行会";
            case GUILDERR_BADTITLE        : return u8"无效的职位名称";
            case GUILDERR_BADNOTICE       : return u8"无效的行会公告";
            default                       : return nullptr;
        }
    }();

    if(errStr){
        addCBLog(CBLOG_ERR, u8"%s", to_cstr(errStr));
    }
    else{
        addCBLog(CBLOG_ERR, u8"行会错误：%d", to_d(smGE.error));
    }
}
