#include <SDL3/SDL.h>
#include <algorithm>
#include "log.hpp"
#include "pathf.hpp"
#include "totype.hpp"
#include "dbcomid.hpp"
#include "sdlcolorf.hpp"
#include "clientmonster.hpp"
#include "uidf.hpp"
#include "mathf.hpp"
#include "fflerror.hpp"
#include "progusedb.hpp"
#include "client.hpp"
#include "processrun.hpp"
#include "protocoldef.hpp"
#include "pngtexoffdb.hpp"
#include "clientargparser.hpp"
#include "clientpathfinder.hpp"
#include "creaturemovable.hpp"
#include "clienttaodog.hpp"
#include "clientsandcactus.hpp"
#include "clienttaoskeleton.hpp"
#include "clienttaoskeletonext.hpp"
#include "clientbugbatmaggot.hpp"
#include "clientcannibalplant.hpp"
#include "clientdualaxeskeleton.hpp"
#include "clientguard.hpp"
#include "clientsandghost.hpp"
#include "clientsandstoneman.hpp"
#include "clientwedgemoth.hpp"
#include "clientlightboltzombie.hpp"
#include "clientmonkzombie.hpp"
#include "clientrebornzombie.hpp"
#include "clientanthealer.hpp"
#include "clientnumawizard.hpp"
#include "clientredclothwizard.hpp"
#include "clientcavemaggot.hpp"
#include "clientwoomaflamingwarrior.hpp"
#include "clientwoomataurus.hpp"
#include "clientdarkwarrior.hpp"
#include "clientdung.hpp"
#include "clientevilcentipede.hpp"
#include "clientzumaarcher.hpp"
#include "clientzumamonster.hpp"
#include "clientzumataurus.hpp"
#include "clientgasant.hpp"
#include "clientsandevilfan.hpp"
#include "clientbombspider.hpp"
#include "clientshipwrecklord.hpp"
#include "clientminotaurguardian.hpp"
#include "clienttree.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;
extern PNGTexOffDB *g_monsterDB;
extern ClientArgParser *g_clientArgParser;

std::optional<std::tuple<uint32_t, int>> MonsterFrameGfxSeq::gfxID(const ClientMonster *monPtr, std::optional<int> frameOpt, bool shadow) const
{
    fflassert(monPtr);
    if(*this){
        const auto frame = frameOpt.value_or(monPtr->currMotion()->frame);
        fflassert(frame >= 0);
        fflassert(frame < count);

        const auto          gfxFrame = begin + frame * (reverse ? -1 : 1);
        const auto      lookGfxIndex = to_u32(gfxLookID.value_or(monPtr->getMR().lookID) - LID_BEGIN);
        const auto    motionGfxIndex = to_u32(gfxMotionID.value_or(monPtr->currMotion()->type) - MOTION_MON_BEGIN);
        const auto directionGfxIndex = to_u32(gfxDirectionID.value_or(monPtr->currMotion()->direction) - DIR_BEGIN);

        return std::make_tuple(PNGTexOffDB::creatureKey(lookGfxIndex, motionGfxIndex, directionGfxIndex, shadow), gfxFrame);
    }
    return {};
}

ClientMonster::ClientMonster(uint64_t uid, uint64_t masterUID, ProcessRun *proc)
    : CreatureMovable(uid, proc)
    , m_masterUID(masterUID)
{
    fflassert(uidf::isMonster(uid), uidf::getUIDString(uid));
    fflassert(getMR());
}

std::string ClientMonster::getName() const
{
    return m_altName.value_or([this]
    {
        std::string recordName{to_cstr(monsterName())};
        while(!recordName.empty() && std::isdigit(static_cast<unsigned char>(recordName.back()))){
            recordName.pop_back();
        }
        return recordName;
    }());
}

void ClientMonster::markAltName()
{
    if(m_altName.has_value()){
        return;
    }

    m_altName.emplace();
    g_client->send({CM_QUERYCONAME, CMQueryCOName{.uid = UID()}});
}

void ClientMonster::setAltName(std::string name)
{
    if(name.empty()){
        m_altName.reset();
    }
    else{
        m_altName = std::move(name);
    }
}

bool ClientMonster::update(double fUpdateTime)
{
    updateAttachGUI(fUpdateTime);
    updateAttachMagic(fUpdateTime);

    const CallOnExitHelper motionOnUpdate([lastSeqFrameID = m_currMotion->getSeqFrameID(), this]()
    {
        m_currMotion->runTrigger();
        if(lastSeqFrameID == m_currMotion->getSeqFrameID()){
            return;
        }

        switch(m_currMotion->type){
            case MOTION_MON_SPAWN:
                {
                    if(m_currMotion->frame == 0){
                        playSoundEffect(getSeffID(MONSEFF_SPAWN));
                    }
                    break;
                }
            case MOTION_MON_STAND: // shall only play when show up
                {
                    break;
                }
            case MOTION_MON_ATTACK0:
            case MOTION_MON_ATTACK1:
                {
                    if(m_currMotion->frame == 0){
                        playSoundEffect(getSeffID(MONSEFF_ATTACK));
                    }
                    break;
                }
            case MOTION_MON_HITTED:
                {
                    if(m_currMotion->frame == 0){
                        playSoundEffect(getSeffID(MONSEFF_HITTED));
                        switch(const auto fromUID = m_currMotion->extParam.hitted.fromUID; uidf::getUIDType(fromUID)){
                            case UID_MON:
                                {
                                    playSoundEffect(0X01010000 + 61);
                                    break;
                                }
                            case UID_PLY:
                                {
                                    playSoundEffect([fromUID, this]() -> uint32_t
                                    {
                                        if(const auto plyPtr = m_processRun->findUID(fromUID)){
                                            if(const auto itemID = dynamic_cast<const Hero *>(plyPtr)->getWLItem(WLG_WEAPON).itemID){
                                                const auto &ir = DBCOM_ITEMRECORD(itemID);
                                                fflassert(ir);

                                                if     (ir.equip.weapon.category == u8"匕首") return 0X01010000 + 60;
                                                else if(ir.equip.weapon.category == u8"木剑") return 0X01010000 + 61;
                                                else if(ir.equip.weapon.category == u8"剑"  ) return 0X01010000 + 62;
                                                else if(ir.equip.weapon.category == u8"刀"  ) return 0X01010000 + 63;
                                                else if(ir.equip.weapon.category == u8"斧"  ) return 0X01010000 + 64;
                                                else if(ir.equip.weapon.category == u8"锏"  ) return 0X01010000 + 65;
                                            }
                                        }
                                        return 0X01010000 + 61; // use 木剑 sound effect as default
                                    }());
                                    break;
                                }
                            default:
                                {
                                    break;
                                }
                        }
                    }
                    break;
                }
            case MOTION_MON_DIE:
                {
                    if(m_currMotion->frame == 0){
                        playSoundEffect(getSeffID(MONSEFF_DIE));
                    }
                    break;
                }
            default:
                {
                    break;
                }
        }
    });

    if(m_currMotion->effect && !m_currMotion->effect->done()){
        m_currMotion->effect->update(fUpdateTime);
        return true;
    }

    if(!checkUpdate(fUpdateTime)){
        return true;
    }

    switch(m_currMotion->type){
        case MOTION_MON_STAND:
            {
                if(stayIdle()){
                    return advanceMotionFrame();
                }

                // move to next motion will reset frame as 0
                // if current there is no more motion pending
                // it will add a MOTION_MON_STAND
                //
                // we don't want to reset the frame here
                return moveNextMotion();
            }
        case MOTION_MON_DIE:
            {
                const auto frameCount = getFrameCount(m_currMotion.get());
                if(frameCount <= 0){
                    return false;
                }

                if(m_currMotion->frame + 1 < frameCount){
                    return advanceMotionFrame();
                }

                switch(m_currMotion->extParam.die.fadeOut){
                    case 0:
                        {
                            break;
                        }
                    case 255:
                        {
                            // deactivated if fadeOut reach 255
                            // next update will auotmatically delete it
                            break;
                        }
                    default:
                        {
                            int nextFadeOut = 0;
                            nextFadeOut = std::max<int>(1, m_currMotion->extParam.die.fadeOut + 10);
                            nextFadeOut = std::min<int>(nextFadeOut, 255);

                            m_currMotion->extParam.die.fadeOut = nextFadeOut;
                            break;
                        }
                }
                return true;
            }
        default:
            {
                return updateMotion(true);
            }
    }
}

void ClientMonster::drawFrame(int viewX, int viewY, int focusMask, int frame, bool frameOnly)
{
    const auto gfxSeq = getFrameGfxSeq(m_currMotion->type, m_currMotion->direction);
    const auto   bodyIDOpt = gfxSeq.gfxID(this, frame, false);
    const auto shadowIDOpt = gfxSeq.gfxID(this, frame, true );

    if(!bodyIDOpt.has_value()){
        return;
    }

    const auto [  bodyKey,   bodyGfxFrame] =   bodyIDOpt.value();
    const auto [shadowKey, shadowGfxFrame] = shadowIDOpt.value();

    const auto [  bodyFrame,   bodyDX,   bodyDY] = g_monsterDB->retrieve(  bodyKey,   bodyGfxFrame);
    const auto [shadowFrame, shadowDX, shadowDY] = g_monsterDB->retrieve(shadowKey, shadowGfxFrame);
    const auto [shiftX, shiftY] = getShift(frame);

    // fadeOut :     0: normal
    //         : 1-255: fading out (body and shadow both decay)
    const auto [bodyAlpha, shadowAlpha] = [this]() -> std::tuple<uint8_t, uint8_t>
    {
        if((m_currMotion->type == MOTION_MON_DIE) && (m_currMotion->extParam.die.fadeOut > 0)){
            const auto fadeOut = m_currMotion->extParam.die.fadeOut;
            const auto alpha   = to_u8(255 - fadeOut);

            return {alpha, alpha / 2};
        }
        return {255, 128};
    }();

    const auto fnBlendFrame = [](SDL_Texture *pTexture, int nFocusChan, uint8_t alpha, int nX, int nY)
    {
        if(true
                && pTexture
                && nFocusChan >= 0
                && nFocusChan <  FOCUS_END){

            // if provided channel as 0
            // just blend it using the original color

            const SDLDeviceHelper::EnableTextureModColor modColor(pTexture, colorf::SDLColor2RGBA(focusColor(nFocusChan, alpha)));
            g_sdlDevice->drawTexture(pTexture, nX, nY);
        }
    };

    const int startX = currMotion()->x * SYS_MAPGRIDXP + shiftX - viewX;
    const int startY = currMotion()->y * SYS_MAPGRIDYP + shiftY - viewY;

    if(getMR().shadow){
        fnBlendFrame(shadowFrame, 0, shadowAlpha, startX + shadowDX, startY + shadowDY);
    }
    fnBlendFrame(bodyFrame, 0, bodyAlpha, startX + bodyDX, startY + bodyDY);

    if(!frameOnly){
        if(g_clientArgParser->drawTextureAlignLine){
            g_sdlDevice->drawLine (colorf::RED  + colorf::A_SHF(128), startX, startY, startX + bodyDX, startY + bodyDY);
            g_sdlDevice->drawCross(colorf::BLUE + colorf::A_SHF(128), startX, startY, 5);

            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(bodyFrame);
            g_sdlDevice->drawRectangle(colorf::RED + colorf::A_SHF(128), startX + bodyDX, startY + bodyDY, texW, texH);
        }

        if(g_clientArgParser->drawTargetBox){
            if(const auto box = getTargetBox()){
                g_sdlDevice->drawRectangle(colorf::BLUE + colorf::A_SHF(128), box.x - viewX, box.y - viewY, box.w, box.h);
            }
        }
    }

    for(int nFocusChan = 1; nFocusChan < FOCUS_END; ++nFocusChan){
        if(focusMask & (1 << nFocusChan)){
            fnBlendFrame(bodyFrame, nFocusChan, bodyAlpha, startX + bodyDX, startY + bodyDY);
        }
    }

    if(!frameOnly){
        for(auto &p: m_attachMagicList){
            p->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XFF));
        }

        if(m_currMotion->effect && !m_currMotion->effect->done()){
            m_currMotion->effect->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XF0));
        }

        if(m_currMotion->type != MOTION_MON_DIE){
            const int monsterHeadX = startX + 23;
            const int monsterHeadY = startY - 50;
            m_overHeadBoard.draw({.dir = DIR_DOWN, .x = monsterHeadX, .y = monsterHeadY});
        }

        if(showName(focusMask)){
            drawName(startX + SYS_MAPGRIDXP / 2, startY + SYS_MAPGRIDYP / 2 + 8);
        }
    }
}

static uint32_t monsterSeffBaseIDHelper(std::u8string_view monName, int offset)
{
    fflassert(!monName.empty());
    fflassert(offset >= 0, offset);
    fflassert(offset < to_d(SYS_SEFFSIZE), offset, SYS_SEFFSIZE);

    const auto &mr = DBCOM_MONSTERRECORD(monName.data());
    fflassert(mr);

    if(mr.seff.ref.empty()){
        if(mr.seff.list.at(offset).has_value()){
            if(const auto &[subname, suboff] = mr.seff.list.at(offset).value(); subname.empty()){
                return suboff;
            }
            else{
                return monsterSeffBaseIDHelper(subname, offset);
            }
        }
        else{
            return SYS_MONSEFFBASE(mr.lookID) + offset;
        }
    }
    else{
        return monsterSeffBaseIDHelper(mr.seff.ref, offset);
    }
}

uint32_t ClientMonster::getSeffID(int offset) const
{
    return monsterSeffBaseIDHelper(getMR().name, offset);
}

bool ClientMonster::parseAction(const ActionNode &action)
{
    m_lastActive = SDL_GetTicks();
    for(const auto &m: m_forcedMotionQueue){
        if(m->type == MOTION_MON_DIE){
            return true;
        }
    }

    for(const auto &m: m_motionQueue){
        if(m->type == MOTION_MON_DIE){
            throw fflpanic("Found MOTION_MON_DIE in pending motion queue");
        }
    }

    m_motionQueue.clear();
    switch(action.type){
        case ACTION_DIE      : return onActionDie      (action) && motionQueueValid();
        case ACTION_STAND    : return onActionStand    (action) && motionQueueValid();
        case ACTION_HITTED   : return onActionHitted   (action) && motionQueueValid();
        case ACTION_JUMP     : return onActionJump     (action) && motionQueueValid();
        case ACTION_MOVE     : return onActionMove     (action) && motionQueueValid();
        case ACTION_ATTACK   : return onActionAttack   (action) && motionQueueValid();
        case ACTION_SPAWN    : return onActionSpawn    (action) && motionQueueValid();
        case ACTION_TRANSF   : return onActionTransf   (action) && motionQueueValid();
        case ACTION_SPACEMOVE: return onActionSpaceMove(action) && motionQueueValid();
        default              : return false;
    }
}

bool ClientMonster::onActionDie(const ActionNode &action)
{
    const auto [endX, endY, endDir] = motionEndGLoc().at(1);
    for(auto &node: makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED, 0)){
        if(!(node && motionValid(node))){
            throw fflpanic("current motion node is invalid");
        }
        m_forcedMotionQueue.push_back(std::move(node));
    }

    const auto [dieX, dieY, dieDir] = motionEndGLoc().at(1);
    m_forcedMotionQueue.emplace_back(std::unique_ptr<MotionNode>(new MotionNode
    {
        .type = MOTION_MON_DIE,
        .direction = pathf::dirValid(dieDir) ? to_d(dieDir) : DIR_UP,
        .x = dieX,
        .y = dieY,
    }));

    if(const auto deathEffectName = str_printf(u8"%s_死亡特效", to_cstr(monsterName())); DBCOM_MAGICID(to_u8cstr(deathEffectName))){
        m_forcedMotionQueue.back()->addTrigger(true, [deathEffectName, this](MotionNode *) -> bool
        {
            addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(to_u8cstr(deathEffectName), u8"运行")));
            return true;
        });
    }

    // set motion fadeOut as 0
    // server later will issue fadeOut on dead body
    return true;
}

bool ClientMonster::onActionStand(const ActionNode &action)
{
    const auto [endX, endY, endDir] = motionEndGLoc().at(1);
    m_motionQueue = makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED);
    m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
    {
        .type = MOTION_MON_STAND,
        .direction = action.direction,
        .x = action.x,
        .y = action.y,
    }));
    return true;
}

bool ClientMonster::onActionHitted(const ActionNode &action)
{
    const auto [endX, endY, endDir] = motionEndGLoc().at(1);
    m_motionQueue = makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED);
    m_motionQueue.emplace_back(std::unique_ptr<MotionNode>(new MotionNode
    {
        .type = MOTION_MON_HITTED,
        .direction = action.direction,
        .x = action.x,
        .y = action.y,
        .extParam
        {
            .hitted
            {
                .fromUID = action.fromUID,
            },
        },
    }));
    return true;
}

bool ClientMonster::onActionTransf(const ActionNode &)
{
    throw fflpanic("unexpected ACTION_TRANSF to uid: {}", uidf::getUIDString(UID()));
}

bool ClientMonster::onActionSpaceMove(const ActionNode &action)
{
    flushForcedMotion();
    m_currMotion.reset(new MotionNode
    {
        .type = MOTION_MON_STAND,
        .direction = m_currMotion->direction,
        .x = action.aimX,
        .y = action.aimY,
    });

    m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic(u8"瞬息移动", u8"运行", action.x, action.y)));
    addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"瞬息移动", u8"裂解")));
    return true;
}

bool ClientMonster::onActionJump(const ActionNode &action)
{
    flushForcedMotion();
    m_currMotion.reset(new MotionNode
    {
        .type = MOTION_MON_STAND,
        .direction = action.direction,
        .x = action.x,
        .y = action.y,
    });
    return true;
}

bool ClientMonster::onActionMove(const ActionNode &action)
{
    const auto [endX, endY, endDir] = motionEndGLoc().at(1);
    m_motionQueue = makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED);
    if(auto moveNode = makeWalkMotion(action.x, action.y, action.aimX, action.aimY, action.speed); motionValid(moveNode)){
        m_motionQueue.push_back(std::move(moveNode));
        return true;
    }
    return false;
}

bool ClientMonster::onActionSpawn(const ActionNode &action)
{
    if(!m_forcedMotionQueue.empty()){
        throw fflpanic("found motion before spawn: {}", uidf::getUIDString(UID()));
    }

    m_currMotion = std::unique_ptr<MotionNode>(new MotionNode
    {
        .type = MOTION_MON_STAND,
        .direction = [&action]() -> int
        {
            if(pathf::dirValid(action.direction)){
                return action.direction;
            }
            return DIR_UP;
        }(),

        .x = action.x,
        .y = action.y,
    });
    return true;
}

bool ClientMonster::onActionAttack(const ActionNode &action)
{
    const auto [endX, endY, endDir] = motionEndGLoc().at(1);
    m_motionQueue = makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED);
    if(auto coPtr = m_processRun->findUID(action.aimUID)){
        m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
        {
            .type = MOTION_MON_ATTACK0,
            .direction = [&action, endDir, coPtr]() -> int
            {
                const auto nX = coPtr->x();
                const auto nY = coPtr->y();
                if(mathf::LDistance2<int>(nX, nY, action.x, action.y) == 0){
                    return endDir;
                }
                return pathf::getOffDir(action.x, action.y, nX, nY);
            }(),
            .x = action.x,
            .y = action.y,
        }));
        return true;
    }
    return false;
}

bool ClientMonster::motionValid(const std::unique_ptr<MotionNode> &motionPtr) const
{
    if(true
            && motionPtr
            && motionPtr->type >= MOTION_MON_BEGIN
            && motionPtr->type <  MOTION_MON_END

            && motionPtr->direction >= DIR_BEGIN
            && motionPtr->direction <  DIR_END

            && m_processRun
            && m_processRun->onMap(m_processRun->mapUID(), motionPtr->x,    motionPtr->y)
            && m_processRun->onMap(m_processRun->mapUID(), motionPtr->endX, motionPtr->endY)

            && motionPtr->speed >= SYS_MINSPEED
            && motionPtr->speed <= SYS_MAXSPEED

            && motionPtr->frame >= 0
            && motionPtr->frame <  getFrameCount(motionPtr.get())){

        const auto nLDistance2 = mathf::LDistance2(motionPtr->x, motionPtr->y, motionPtr->endX, motionPtr->endY);
        switch(motionPtr->type){
            case MOTION_MON_STAND:
                {
                    return nLDistance2 == 0;
                }
            case MOTION_MON_WALK:
                {
                    return false
                        || nLDistance2 == 1
                        || nLDistance2 == 2
                        || nLDistance2 == 1 * maxStep() * maxStep()
                        || nLDistance2 == 2 * maxStep() * maxStep();
                }
            case MOTION_MON_ATTACK0:
            case MOTION_MON_ATTACK1:
            case MOTION_MON_SPELL0:
            case MOTION_MON_SPELL1:
            case MOTION_MON_HITTED:
            case MOTION_MON_DIE:
            case MOTION_MON_SPAWN:
                {
                    return nLDistance2 == 0;
                }
            case MOTION_MON_SPECIAL:
                {
                    return true;
                }
            default:
                {
                    break;
                }
        }
    }
    return false;
}

MonsterFrameGfxSeq ClientMonster::getFrameGfxSeq(int motion, int) const
{
    switch(motion){
        case MOTION_MON_STAND  : return {.count =  4};
        case MOTION_MON_WALK   : return {.count =  6};
        case MOTION_MON_ATTACK0: return {.count =  6};
        case MOTION_MON_HITTED : return {.count =  2};
        case MOTION_MON_DIE    : return {.count = 10};
        case MOTION_MON_ATTACK1: return {.count =  6};
        case MOTION_MON_SPELL0 :
        case MOTION_MON_SPELL1 : return {.count = 10};
        case MOTION_MON_SPAWN  : return {.count = 10};
        case MOTION_MON_SPECIAL: return {.count =  6};
        default                : return {};
    }
}

std::unique_ptr<MotionNode> ClientMonster::makeWalkMotion(int nX0, int nY0, int nX1, int nY1, int nSpeed) const
{
    if(true
            && m_processRun
            && m_processRun->canMove(true, 0, nX0, nY0)
            && m_processRun->canMove(true, 0, nX1, nY1)

            && nSpeed >= SYS_MINSPEED
            && nSpeed <= SYS_MAXSPEED){

        static const int nDirV[][3] = {
            {DIR_UPLEFT,   DIR_UP,   DIR_UPRIGHT  },
            {DIR_LEFT,     DIR_NONE, DIR_RIGHT    },
            {DIR_DOWNLEFT, DIR_DOWN, DIR_DOWNRIGHT}};

        int nSDX = 1 + (nX1 > nX0) - (nX1 < nX0);
        int nSDY = 1 + (nY1 > nY0) - (nY1 < nY0);

        auto nLDistance2 = mathf::LDistance2(nX0, nY0, nX1, nY1);
        if(false
                || nLDistance2 == 1
                || nLDistance2 == 2
                || nLDistance2 == 1 * maxStep() * maxStep()
                || nLDistance2 == 2 * maxStep() * maxStep()){

            return std::unique_ptr<MotionNode>(new MotionNode
            {
                .type = MOTION_MON_WALK,
                .direction = nDirV[nSDY][nSDX],
                .speed = nSpeed,
                .x = nX0,
                .y = nY0,
                .endX = nX1,
                .endY = nY1,
            });
        }
    }
    return {};
}

ClientCreature::TargetBox ClientMonster::getTargetBox() const
{
    switch(m_currMotion->type){
        case MOTION_MON_DIE:
            {
                return {};
            }
        default:
            {
                break;
            }
    }

    const auto texBodyID = getFrameGfxSeq(m_currMotion->type, m_currMotion->direction).gfxID(this);
    if(!texBodyID.has_value()){
        return {};
    }

    const auto [bodyKey, bodyGfxFrame] = texBodyID.value();
    const auto [bodyFrameTexPtr, dx, dy] = g_monsterDB->retrieve(bodyKey, bodyGfxFrame);

    if(!bodyFrameTexPtr){
        return {};
    }

    const auto [bodyFrameW, bodyFrameH] = SDLDeviceHelper::getTextureSize(bodyFrameTexPtr);
    return getTargetBoxHelper(dy, bodyFrameW, bodyFrameH);
}

bool ClientMonster::deadFadeOut()
{
    switch(m_currMotion->type){
        case MOTION_MON_DIE:
            {
                if(getMR().deadFadeOut){
                    if(!m_currMotion->extParam.die.fadeOut){
                        m_currMotion->extParam.die.fadeOut = 1;
                    }
                }
                return true;
            }
        default:
            {
                return false; // TODO push an ActionDie here
            }
    }
}

int ClientMonster::maxStep() const
{
    return 1;
}

int ClientMonster::currStep() const
{
    fflassert(motionValid(m_currMotion));
    switch(m_currMotion->type){
        case MOTION_MON_WALK:
            {
                return 1;
            }
        default:
            {
                return 0;
            }
    }
}

ClientMonster *ClientMonster::create(uint64_t uid, uint64_t masterUID, ProcessRun *proc, const ActionNode &action)
{
    switch(const auto monID = uidf::getMonsterID(uid)){
        case DBCOM_MONSTERID(u8"蚂蚁道士"):
            {
                return new ClientAntHealer(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"诺玛法老"):
        case DBCOM_MONSTERID(u8"诺玛大法老"):
            {
                return new ClientNumaWizard(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"红衣法师"):
            {
                return new ClientRedClothWizard(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"洞蛆"):
            {
                return new ClientCaveMaggot(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"火焰沃玛"):
            {
                return new ClientWoomaFlamingWarrior(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"沃玛教主"):
            {
                return new ClientWoomaTaurus(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"暗黑战士"):
            {
                return new ClientDarkWarrior(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"粪虫"):
            {
                return new ClientDung(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"触龙神"):
            {
                return new ClientEvilCentipede(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"祖玛弓箭手"):
            {
                return new ClientZumaArcher(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"祖玛雕像"):
        case DBCOM_MONSTERID(u8"祖玛卫士"):
            {
                return new ClientZumaMonster(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"祖玛教主"):
            {
                return new ClientZumaTaurus(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"爆毒蚂蚁"):
            {
                return new ClientGasAnt(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"沙漠风魔"):
            {
                return new ClientSandEvilFan(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"爆裂蜘蛛"):
            {
                return new ClientBombSpider(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"霸王教主"):
            {
                return new ClientShipwreckLord(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"潘夜左护卫"):
        case DBCOM_MONSTERID(u8"潘夜右护卫"):
            {
                return new ClientMinotaurGuardian(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"变异骷髅"):
            {
                return new ClientTaoSkeleton(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"超强骷髅"):
            {
                return new ClientTaoSkeletonExt(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"神兽"):
            {
                return new ClientTaoDog(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"食人花"):
            {
                return new ClientCannibalPlant(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"角蝇"):
            {
                return new ClientBugbatMaggot(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"沙漠树魔"):
            {
                return new ClientSandCactus(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"掷斧骷髅"):
            {
                return new ClientDualAxeSkeleton(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"楔蛾"):
            {
                return new ClientWedgeMoth(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"沙鬼"):
            {
                return new ClientSandGhost(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"沙漠石人"):
            {
                return new ClientSandStoneMan(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"雷电僵尸"):
            {
                return new ClientLightBoltZombie(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"僧侣僵尸"):
            {
                return new ClientMonkZombie(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"僵尸_1"):
        case DBCOM_MONSTERID(u8"僵尸_2"):
        case DBCOM_MONSTERID(u8"腐僵"):
            {
                return new ClientRebornZombie(uid, masterUID, proc, action);
            }
        case DBCOM_MONSTERID(u8"栗子树"):
        case DBCOM_MONSTERID(u8"圣诞树"):
        case DBCOM_MONSTERID(u8"圣诞树1"):
            {
                return new ClientTree(uid, masterUID, proc, action);
            }
        default:
            {
                if(DBCOM_MONSTERRECORD(monID).isGuardMode()){
                    return new ClientGuard(uid, masterUID, proc, action);
                }
                else{
                    return new ClientMonster(uid, masterUID, proc, action);
                }
            }
    }
}
