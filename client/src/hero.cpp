#include <cmath>
#include "log.hpp"
#include "hero.hpp"
#include "pathf.hpp"
#include "client.hpp"
#include "dbcomid.hpp"
#include "mathf.hpp"
#include "sysconst.hpp"
#include "soundeffectdb.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "processrun.hpp"
#include "motionnode.hpp"
#include "attachmagic.hpp"
#include "pngtexoffdb.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ProgUseDB *g_progUseDB;
extern PNGTexOffDB *g_heroDB;
extern PNGTexOffDB *g_hairDB;
extern PNGTexOffDB *g_weaponDB;
extern PNGTexOffDB *g_helmetDB;
extern PNGTexOffDB *g_monsterDB;
extern SoundEffectDB *g_seffDB;
extern ClientArgParser *g_clientArgParser;

Hero::Hero(uint64_t uid, bool argGender, int argJob, ProcessRun *proc, const ActionNode &action, uint8_t argHorse)
    : CreatureMovable(uid, proc)
    , m_horse((argHorse >= HORSE_BEGIN && argHorse < HORSE_END) ? argHorse : to_u8(HORSE_NONE))
    , m_onHorse(m_horse != HORSE_NONE)
    , m_gender(argGender)
    , m_job(argJob)
    , m_underBodyBoard{{.hero = this}}
{
    m_currMotion.reset(new MotionNode
    {
        .type = onHorse() ? MOTION_ONHORSESTAND : MOTION_STAND,
        .direction = DIR_DOWN,
        .x = action.x,
        .y = action.y,
    });

    if(!parseAction(action)){
        throw fflpanic("failed to parse action");
    }
}

void Hero::setHorse(uint8_t horse)
{
    if(horse >= HORSE_BEGIN && horse < HORSE_END){
        m_horse = horse;
        m_onHorse = true;
    }
    else{
        m_onHorse = false;
    }

    // stand and on-horse stand have the same frame count, switched keeping the frame
    // other motions, like a hop or hitted, finish as they are
    const auto fnSwitchStand = [this](std::unique_ptr<MotionNode> &motion)
    {
        if(motion->type == MOTION_STAND || motion->type == MOTION_ONHORSESTAND){
            std::unique_ptr<MotionNode> stand(new MotionNode
            {
                .type = onHorse() ? MOTION_ONHORSESTAND : MOTION_STAND,
                .direction = motion->direction,
                .speed = motion->speed,
                .x = motion->x,
                .y = motion->y,
            });

            stand->frame = motion->frame;
            motion = std::move(stand);
        }
    };

    fnSwitchStand(m_currMotion);
    for(auto &motion: m_motionQueue){
        fnSwitchStand(motion);
    }
}

std::optional<uint32_t> Hero::gfxHorseKey(int motion, int direction, bool shadow) const
{
    // horse frames are monster frames
    // drawn at the rider's anchor with the rider's frame index

    const auto monMotion = [motion]() -> int
    {
        switch(motion){
            case MOTION_ONHORSESTAND : return MOTION_MON_STAND;
            case MOTION_ONHORSEWALK  : return MOTION_MON_WALK;
            case MOTION_ONHORSERUN   : return MOTION_MON_SPECIAL;
            case MOTION_ONHORSEHITTED: return MOTION_MON_HITTED;
            default                  : return MOTION_MON_NONE;
        }
    }();

    if(monMotion == MOTION_MON_NONE){
        return {};
    }

    if(!(m_horse >= HORSE_BEGIN && m_horse < HORSE_END)){
        return {};
    }

    if(!(direction >= DIR_BEGIN && direction < DIR_END)){
        return {};
    }

    const auto &mr = DBCOM_MONSTERRECORD(SYS_HORSENAME(m_horse));
    if(!mr){
        return {};
    }
    return PNGTexOffDB::creatureKey(mr.lookID - LID_BEGIN, monMotion - MOTION_MON_BEGIN, direction - DIR_BEGIN, shadow);
}

void Hero::drawFrame(int viewX, int viewY, int focusMask, int frame, bool)
{
    const auto [shiftX, shiftY] = getShift(frame);
    const auto startX = m_currMotion->x * SYS_MAPGRIDXP + shiftX - viewX;
    const auto startY = m_currMotion->y * SYS_MAPGRIDYP + shiftY - viewY;

    const auto horseKey = gfxHorseKey(m_currMotion->gfxType(frame), m_currMotion->direction, false);
    const auto drawWeapon = !horseKey.has_value();

    const auto fnDrawWeapon = [startX, startY, frame, this](bool shadow)
    {
        const auto nGfxWeaponID = gfxWeaponID(DBCOM_ITEMRECORD(getWLItem(WLG_WEAPON).itemID).shape, m_currMotion->gfxType(frame), m_currMotion->direction);
        if(!nGfxWeaponID.has_value()){
            return;
        }

        const auto [weaponFrame, weaponDX, weaponDY] = g_weaponDB->retrieve(PNGTexOffDB::humanKey(nGfxWeaponID.value(), gender(), shadow), m_currMotion->gfxFrame(frame));

        const SDLDeviceHelper::EnableTextureModColor modColor(weaponFrame, colorf::WHITE | colorf::A_SHF((weaponFrame && shadow) ? 128 : 255));
        g_sdlDevice->drawTexture(weaponFrame, startX + weaponDX, startY + weaponDY);

        // weapon glow, layer 1, drawn right after the weapon to follow the weapon/body order
        if(!shadow){
            if(const auto [glowFrame, glowDX, glowDY] = g_weaponDB->retrieve(PNGTexOffDB::humanKey(nGfxWeaponID.value(), gender(), false, 1), m_currMotion->gfxFrame(frame)); glowFrame){
                g_sdlDevice->drawTexture(glowFrame, startX + glowDX, startY + glowDY);
            }
        }
    };

    if(drawWeapon){
        fnDrawWeapon(true);
    }

    if(horseKey.has_value()){
        if(const auto [horseShadow, horseShadowDX, horseShadowDY] = g_monsterDB->retrieve(gfxHorseKey(m_currMotion->gfxType(frame), m_currMotion->direction, true).value(), m_currMotion->gfxFrame(frame)); horseShadow){
            const SDLDeviceHelper::EnableTextureModColor modColor(horseShadow, colorf::WHITE | colorf::A_SHF(128));
            g_sdlDevice->drawTexture(horseShadow, startX + horseShadowDX, startY + horseShadowDY);
        }
    }

    const auto [dressGfxIndex, modDressColor] = [this]() -> std::tuple<int, uint32_t>
    {
        if(const auto &dressItem = getWLItem(WLG_DRESS)){
            return {DBCOM_ITEMRECORD(dressItem.itemID).shape, dressItem.getExtAttr<SDItem::EA_COLOR_t>().value_or(0XFFFFFFFF)};
        }
        return {DRESS_BEGIN, 0XFFFFFFFF}; // naked
    }();

    const auto nGfxDressID = gfxDressID(dressGfxIndex, m_currMotion->gfxType(frame), m_currMotion->direction);
    if(!nGfxDressID.has_value()){
        m_currMotion->print([](const std::string &s)
        {
            g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", s.c_str());
        });
        return;
    }

    const auto bodyGfxFrame = m_currMotion->gfxFrame(frame);
    const auto [ bodyLayer0,  body0DX,  body0DY] = g_heroDB->retrieve(PNGTexOffDB::humanKey(nGfxDressID.value(), gender(), false, 0), bodyGfxFrame);
    const auto [ bodyLayer1,  body1DX,  body1DY] = g_heroDB->retrieve(PNGTexOffDB::humanKey(nGfxDressID.value(), gender(), false, 1), bodyGfxFrame);
    const auto [shadowFrame, shadowDX, shadowDY] = g_heroDB->retrieve(PNGTexOffDB::humanKey(nGfxDressID.value(), gender(), true    ), bodyGfxFrame);

    const SDLDeviceHelper::EnableTextureModColor modColor(shadowFrame, colorf::WHITE | colorf::A_SHF(128));
    g_sdlDevice->drawTexture(shadowFrame, startX + shadowDX, startY + shadowDY);

    if(horseKey.has_value()){
        if(const auto [horseFrame, horseDX, horseDY] = g_monsterDB->retrieve(horseKey.value(), m_currMotion->gfxFrame(frame)); horseFrame){
            g_sdlDevice->drawTexture(horseFrame, startX + horseDX, startY + horseDY);
        }
    }

    if(true
            && drawWeapon
            && getWLItem(WLG_WEAPON)
            && weaponOrder(m_currMotion->gfxType(frame), m_currMotion->direction, m_currMotion->gfxFrame(frame)).value_or(-1) == 1){
        fnDrawWeapon(false);
    }

    for(auto &p: m_attachMagicList){
        switch(p->magicID()){
            case DBCOM_MAGICID(u8"魔法盾"):
                {
                    p->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XF0));
                    break;
                }
            default:
                {
                    p->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XFF));
                    break;
                }
        }
    }

    g_sdlDevice->drawTexture(bodyLayer0, startX + body0DX, startY + body0DY);
    if(bodyLayer1){
        SDLDeviceHelper::EnableTextureModColor modColor(bodyLayer1, modDressColor);
        g_sdlDevice->drawTexture(bodyLayer1, startX + body1DX, startY + body1DY);
    }

    if(getWLItem(WLG_HELMET)){
        if(const auto nHelmetGfxID = gfxHelmetID(DBCOM_ITEMRECORD(getWLItem(WLG_HELMET).itemID).shape, m_currMotion->gfxType(frame), m_currMotion->direction); nHelmetGfxID.has_value()){
            if(auto [texPtr, dx, dy] = g_helmetDB->retrieve(PNGTexOffDB::humanKey(nHelmetGfxID.value(), gender()), m_currMotion->gfxFrame(frame)); texPtr){
                g_sdlDevice->drawTexture(texPtr, startX + dx, startY + dy);
            }
        }
    }
    else{
        if(const auto nHairGfxID = gfxHairID(m_sdWLDesp.hair, m_currMotion->gfxType(frame), m_currMotion->direction); nHairGfxID.has_value()){
            if(auto [texPtr, dx, dy] = g_hairDB->retrieve(PNGTexOffDB::humanKey(nHairGfxID.value(), gender()), m_currMotion->gfxFrame(frame)); texPtr){
                SDLDeviceHelper::EnableTextureModColor enableColor(texPtr, m_sdWLDesp.hairColor);
                g_sdlDevice->drawTexture(texPtr, startX + dx, startY + dy);
            }
        }
    }

    if(true
            && drawWeapon
            && getWLItem(WLG_WEAPON)
            && weaponOrder(m_currMotion->gfxType(frame), m_currMotion->direction, m_currMotion->gfxFrame(frame)).value_or(-1) == 0){
        fnDrawWeapon(false);
    }

    if(g_clientArgParser->drawTextureAlignLine){
        g_sdlDevice->drawLine (colorf::RED  + colorf::A_SHF(128), startX, startY, startX + body0DX, startY + body0DY);
        g_sdlDevice->drawCross(colorf::BLUE + colorf::A_SHF(128), startX, startY, 5);

        const auto [texW, texH] = SDLDeviceHelper::getTextureSize(bodyLayer0);
        g_sdlDevice->drawRectangle(colorf::RED + colorf::A_SHF(128), startX + body0DX, startY + body0DY, texW, texH);
    }

    if(g_clientArgParser->drawTargetBox){
        if(const auto box = getTargetBox()){
            g_sdlDevice->drawRectangle(colorf::BLUE + colorf::A_SHF(128), box.x - viewX, box.y - viewY, box.w, box.h);
        }
    }

    // draw attached magic for the second time
    // for some direction magic should be on top of body

    for(auto &p: m_attachMagicList){
        switch(p->magicID()){
            case DBCOM_MAGICID(u8"灵魂火符"):
                {
                    switch(m_currMotion->direction){
                        case DIR_UP:
                        case DIR_UPRIGHT:
                        case DIR_RIGHT:
                        case DIR_DOWNRIGHT:
                            {
                                break;
                            }
                        default:
                            {
                                p->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XFF));
                                break;
                            }
                    }
                    break;
                }
            default:
                {
                    p->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XF0));
                    break;
                }
        }
    }

    if(m_currMotion->effect && !m_currMotion->effect->done()){
        m_currMotion->effect->drawShift(startX, startY, colorf::RGBA(0XFF, 0XFF, 0XFF, 0XFF));
    }

    // draw HP bar
    if(m_currMotion->gfxType(frame) != MOTION_DIE){
        const auto [headX, headY] = getOverHeadLoc(frame, viewX, viewY);
        m_overHeadBoard.draw({.dir = DIR_DOWN, .x = headX, .y = headY});
    }

    if(showName(focusMask)){
        m_underBodyBoard.draw(
        {
            .dir = DIR_UP,
            .x = startX + SYS_MAPGRIDXP / 2,
            .y = startY + SYS_MAPGRIDYP / 2 + 8,
        });
    }
}

std::tuple<int, int> Hero::getOverHeadLoc(int frame, int viewX, int viewY) const
{
    const auto [shiftX, shiftY] = getShift(frame);
    const auto startX = m_currMotion->x * SYS_MAPGRIDXP + shiftX - viewX;
    const auto startY = m_currMotion->y * SYS_MAPGRIDYP + shiftY - viewY;

    // a rider sits higher
    // how much depends on the direction, use the top of the body frame

    if(gfxHorseKey(m_currMotion->gfxType(frame), m_currMotion->direction, false).has_value()){
        const int dressGfxIndex = getWLItem(WLG_DRESS) ? to_d(DBCOM_ITEMRECORD(getWLItem(WLG_DRESS).itemID).shape) : to_d(DRESS_BEGIN);
        if(const auto nGfxDressID = gfxDressID(dressGfxIndex, m_currMotion->gfxType(frame), m_currMotion->direction); nGfxDressID.has_value()){
            if(const auto [texPtr, dx, dy] = g_heroDB->retrieve(PNGTexOffDB::humanKey(nGfxDressID.value(), gender()), m_currMotion->gfxFrame(frame)); texPtr){
                return {startX + 23, startY + std::min<int>(-50, dy - 3)};
            }
        }
    }
    return {startX + 23, startY - 50};
}

bool Hero::processOverHeadEvent(const SDL_Event &event, bool valid, int viewX, int viewY)
{
    if(m_currMotion->gfxType(m_currMotion->frame) == MOTION_DIE){
        return false;
    }

    const auto [headX, headY] = getOverHeadLoc(m_currMotion->frame, viewX, viewY);
    return m_overHeadBoard.processEvent(event, valid, {.dir = DIR_DOWN, .x = headX, .y = headY});
}

bool Hero::update(double fUpdateTime)
{
    updateAttachGUI(fUpdateTime);
    updateAttachMagic(fUpdateTime);

    const CallOnExitHelper motionOnUpdate([lastSeqFrameID = m_currMotion->getSeqFrameID(), this]()
    {
        m_currMotion->runTrigger();

        // check soundeffectdb.cpp for more detailed comments
        //
        // TODO: 1. need to check ground type
        //       2. need to add positional sound effect

        if(lastSeqFrameID == m_currMotion->getSeqFrameID()){
            return;
        }

        const auto fnPlayStepSound = [this](uint32_t seffBaseID)
        {
            if(m_currMotion->frame == 1){
                playSoundEffect(seffBaseID);
            }
            else if(m_currMotion->frame == 4){
                playSoundEffect(seffBaseID + 1);
            }
        };

        const auto fnPlayAttackSound = [this]()
        {
            if(m_currMotion->frame == 0){
                if(const auto weaponItemID = getWLItem(WLG_WEAPON).itemID){
                    const auto &ir = DBCOM_ITEMRECORD(weaponItemID);
                    fflassert(ir);

                    if     (ir.equip.weapon.category == u8"匕首") playSoundEffect(0X01010000 + 50);
                    else if(ir.equip.weapon.category == u8"木剑") playSoundEffect(0X01010000 + 51);
                    else if(ir.equip.weapon.category == u8"剑"  ) playSoundEffect(0X01010000 + 52);
                    else if(ir.equip.weapon.category == u8"刀"  ) playSoundEffect(0X01010000 + 53);
                    else if(ir.equip.weapon.category == u8"斧"  ) playSoundEffect(0X01010000 + 54);
                    else if(ir.equip.weapon.category == u8"锏"  ) playSoundEffect(0X01010000 + 55);
                    else if(ir.equip.weapon.category == u8"棍"  ) playSoundEffect(0X01010000 + 56);
                    else                                          playSoundEffect(0X01010000 + 57); // anything else, currently use bare-hand
                }
                else{
                    playSoundEffect(0X01010000 + 57); // bare-hand
                }
            }
        };

        const auto fnPlayHittedSound = [this]() // TODO: check attacker's weapon category
        {
            playSoundEffect(0X01030000 + (gender() ? 138 : 139));
            playSoundEffect([this]() -> uint32_t
            {
                const bool hasDress = DBCOM_ITEMRECORD(getWLItem(WLG_DRESS).itemID);
                switch(const auto fromUID = m_currMotion->extParam.hitted.fromUID; uidf::getUIDType(fromUID)){
                    case UID_MON:
                        {
                            return 0X01010000 + (hasDress ? 83 : 73);
                        }
                    case UID_PLY:
                        {
                            if(const auto plyPtr = m_processRun->findUID(fromUID)){
                                if(const auto itemID = dynamic_cast<const Hero *>(plyPtr)->getWLItem(WLG_WEAPON).itemID){
                                    const auto &ir = DBCOM_ITEMRECORD(itemID);
                                    fflassert(ir);

                                    if     (ir.equip.weapon.category == u8"匕首") return 0X01010000 + (hasDress ? 80 : 70);
                                    else if(ir.equip.weapon.category == u8"木剑") return 0X01010000 + (hasDress ? 82 : 72);
                                    else if(ir.equip.weapon.category == u8"剑"  ) return 0X01010000 + (hasDress ? 80 : 70);
                                    else if(ir.equip.weapon.category == u8"刀"  ) return 0X01010000 + (hasDress ? 80 : 70);
                                    else if(ir.equip.weapon.category == u8"斧"  ) return 0X01010000 + (hasDress ? 81 : 71);
                                    else if(ir.equip.weapon.category == u8"锏"  ) return 0X01010000 + (hasDress ? 80 : 70);
                                }
                            }
                            return 0X01010000 + (hasDress ? 83 : 73);
                        }
                    default:
                        {
                            return 0X01010000 + (hasDress ? 83 : 73);
                        }
                }
            }());
        };

        switch(m_currMotion->type){
            case MOTION_WALK         : fnPlayStepSound(0X01000000 +  1); break;
            case MOTION_RUN          : fnPlayStepSound(0X01000000 +  3); break;
            case MOTION_ONHORSEWALK  : fnPlayStepSound(0X01000000 + 33); break;
            case MOTION_ONHORSERUN   : fnPlayStepSound(0X01000000 + 35); break;
            case MOTION_ONEHSWING    :
            case MOTION_ONEVSWING    :
            case MOTION_TWOHSWING    :
            case MOTION_TWOVSWING    :
            case MOTION_RANDSWING    :
            case MOTION_SPEARHSWING  :
            case MOTION_SPEARVSWING  : fnPlayAttackSound(); break;
            case MOTION_HITTED       :
            case MOTION_ONHORSEHITTED: fnPlayHittedSound(); break;
            default: break;
        }
    });

    if(m_currMotion->effect && !m_currMotion->effect->done()){
        m_currMotion->effect->update(fUpdateTime);
        return true;
    }

    if(!checkUpdate(fUpdateTime)){
        return true;
    }

    if(queueInterrupt()){
        return moveNextMotion();
    }

    switch(m_currMotion->type){
        case MOTION_STAND:
        case MOTION_ONHORSESTAND:
            {
                if(stayIdle() && !queueActionOnIdle()){
                    return advanceMotionFrame();
                }

                // move to next motion will reset frame as 0
                // if current there is no more motion pending
                // it will add a MOTION_STAND
                //
                // we don't want to reset the frame here
                return moveNextMotion();
            }
        case MOTION_HITTED:
        case MOTION_ONHORSEHITTED:
            {
                if(stayIdle()){
                    return updateMotion(true);
                }

                // move to next motion will reset frame as 0
                // if current there is no more motion pending
                // it will add a MOTION_STAND
                //
                // we don't want to reset the frame here
                return moveNextMotion();
            }
        case MOTION_DIE:
            {
                if(stayIdle()){
                    return updateMotion(false);
                }
                return moveNextMotion();
            }
        default:
            {
                return updateMotion(true);
            }
    }
}

void Hero::addPlayerSay(const std::string &message)
{
    if(message.empty()){
        return;
    }

    m_overHeadBoard.addSay(to_u8rawstr(message));
}

bool Hero::motionValid(const std::unique_ptr<MotionNode> &motionPtr) const
{
    if(true
            && motionPtr

            && ((motionPtr->type >= MOTION_BEGIN && motionPtr->type <  MOTION_END) || (motionPtr->type == MOTION_EXT_COMBINED))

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
            case MOTION_STAND:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_SPELL0:
            case MOTION_SPELL1:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_ARROWATTACK:
            case MOTION_HOLD:
            case MOTION_PUSHBACK:
            case MOTION_PUSHBACKFLY:
                {
                    return false;
                }
            case MOTION_ATTACKMODE:
            case MOTION_CUT:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_ONEVSWING:
            case MOTION_TWOVSWING:
            case MOTION_ONEHSWING:
            case MOTION_TWOHSWING:
            case MOTION_SPEARVSWING:
            case MOTION_SPEARHSWING:
            case MOTION_HITTED:
            case MOTION_WHEELWIND:
            case MOTION_RANDSWING:
            case MOTION_SPINKICK:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_DIE:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_ONHORSEDIE:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_WALK:
                {
                    return (nLDistance2 == 1 || nLDistance2 == 2);
                }
            case MOTION_RUN:
                {
                    return (nLDistance2 == 4 || nLDistance2 == 8);
                }
            case MOTION_MOODEPO:
            case MOTION_ROLL:
            case MOTION_FISHSTAND:
            case MOTION_FISHHAND:
            case MOTION_FISHTHROW:
            case MOTION_FISHPULL:
                {
                    return false;
                }
            case MOTION_ONHORSESTAND:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_ONHORSEWALK:
                {
                    return (nLDistance2 == 1 || nLDistance2 == 2);
                }
            case MOTION_ONHORSERUN:
                {
                    return (nLDistance2 == 9 || nLDistance2 == 18);
                }
            case MOTION_ONHORSEHITTED:
                {
                    return (nLDistance2 == 0);
                }
            case MOTION_EXT_COMBINED:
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

bool Hero::parseAction(const ActionNode &action)
{
    m_lastActive = SDL_GetTicks();

    // rush current motion, but not when it's stand (including on horse) or on its last frame
    // rush is to catch up displacement, stand has none
    // rushing stand or the last frame ends it early, then frame 0 of next motion gets truncated and pulls the creature into the same phase as myhero
    // remote actions always arrive slightly after myhero's step, same phase means a visible gap every step
    //
    // example, frames switch on global grid of k * frameDelay, frameDelay = 100ms for SYS_DEFSPEED and 20ms for SYS_MAXSPEED:
    //
    //     1. a rushed motion ends early at some 20ms point, say 31520ms
    //     2. frame 0 of next motion (speed 100) starts there but switches to frame 1 at next 100ms point 31600ms
    //     3. frame 0 gets truncated, the creature is pulled into exactly the same phase as myhero, instead of staying one frame behind
    //
    // but action of a remote creature always arrives after myhero's step starts
    // if they are in same phase, at beginning of each step the remote creature hasn't received its action yet and can only show a stand frame
    // while myhero already moves one frame, this looks like jumping out and back
    //
    // the last frame is not rushed for the same reason, rushing it ends it early and truncates frame 0 of next motion
    // without rush the new motion is queued and starts after the last frame finishes normally, the creature stays one frame behind with constant offset
    //
    // Hero::update() switches stand to next motion at next frame, so not rushing stand delays at most one frame
    if(true
            && m_currMotion->type != MOTION_STAND
            && m_currMotion->type != MOTION_ONHORSESTAND
            && m_currMotion->frame + 1 < getFrameCountEx(m_currMotion.get())){
        m_currMotion->speed = SYS_MAXSPEED;
    }
    m_motionQueue.clear();

    const int endX   = m_forcedMotionQueue.empty() ? m_currMotion->endX      : m_forcedMotionQueue.back()->endX;
    const int endY   = m_forcedMotionQueue.empty() ? m_currMotion->endY      : m_forcedMotionQueue.back()->endY;
    const int endDir = m_forcedMotionQueue.empty() ? m_currMotion->direction : m_forcedMotionQueue.back()->direction;

    // 1. prepare before parsing action
    //    additional movement added if necessary but in rush
    switch(action.type){
        case ACTION_DIE:
            {
                // take this as cirtical
                // server use ReportStand() to do location sync
                for(auto &motion: makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED, 0)){
                    m_forcedMotionQueue.insert(m_forcedMotionQueue.end(), std::move(motion));
                }
                break;
            }
        case ACTION_MOVE:
        case ACTION_STAND:
        case ACTION_SPELL:
        case ACTION_ATTACK:
        case ACTION_PICKUP:
        case ACTION_SPINKICK:
            {
                // myhero's walk to the action's grid is forced, e.g. back to where the server has the player after a pullback
                // input doesn't drop it, an action queued meanwhile starts from its end, see MyHero::actionStartGLoc()
                // it ignores creatures, the server has the player there already

                if(UID() == m_processRun->getMyHeroUID()){
                    for(auto &motion: makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED, 0)){
                        m_forcedMotionQueue.push_back(std::move(motion));
                    }
                }
                else{
                    m_motionQueue = makeWalkMotionQueue(endX, endY, action.x, action.y, SYS_MAXSPEED);
                }
                break;
            }
        case ACTION_SPACEMOVE:
            {
                break;
            }
        default:
            {
                break;
            }
    }

    // 2. parse the action
    //    now motion list is at the right grid
    switch(action.type){
        case ACTION_STAND:
            {
                m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = [this]()
                    {
                        if(onHorse()){
                            return MOTION_ONHORSESTAND;
                        }
                        return MOTION_STAND;
                    }(),

                    .direction = action.direction,
                    .x = action.x,
                    .y = action.y,
                }));
                break;
            }
        case ACTION_SPINKICK:
            {
                m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = MOTION_SPINKICK,
                    .direction = [&action, this]() -> int
                    {
                        if(action.aimUID){
                            if(auto coPtr = m_processRun->findUID(action.aimUID)){
                                if(mathf::CDistance<int>(coPtr->x(), coPtr->y(), x(), y()) == 1){
                                    return pathf::getOffDir(coPtr->x(), coPtr->y(), x(), y());
                                }
                            }
                        }
                        return m_currMotion->direction;
                    }(),
                    .x = action.x,
                    .y = action.y,
                }));
                break;
            }
        case ACTION_MOVE:
            {
                if(auto moveNode = makeWalkMotion(action.x, action.y, action.aimX, action.aimY, action.speed)){
                    m_motionQueue.push_back(std::move(moveNode));
                }
                else{
                    return false;
                }
                break;
            }
        case ACTION_MINE:
            {
                const ActionMine mine = action;
                const auto standDir = pathf::getDir8(mine.x - endX, mine.y - endY) + DIR_BEGIN;

                m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = MOTION_TWOVSWING,
                    .direction = standDir,
                    .x = endX,
                    .y = endY,
                }));

                m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = MOTION_ATTACKMODE,
                    .direction = standDir,
                    .x = endX,
                    .y = endY,
                }));

                if(isMyHero()){
                    m_motionQueue.back()->addTrigger(false, [mine, this](MotionNode *)
                    {
                        m_processRun->getMyHero()->emplaceAction(mine);
                        return true;
                    });
                }
                break;
            }
        case ACTION_SPACEMOVE:
            {
                flushForcedMotion();
                jumpLoc(action.aimX, action.aimY, m_currMotion->direction);
                m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic(u8"瞬息移动", u8"运行", action.x, action.y)));
                addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"瞬息移动", u8"裂解")));
                break;
            }
        case ACTION_SPELL:
            {
                const auto magicID = action.extParam.spell.magicID;
                if(const auto gfxEntry = DBCOM_MAGICGFXENTRY(magicID, u8"启动").first){
                    const auto motionSpell = [gfxEntry]() -> int
                    {
                        switch(gfxEntry->motion){
                            case MOTION_SPELL0:
                            case MOTION_SPELL1:
                            case MOTION_ATTACKMODE: return gfxEntry->motion;
                            default: throw fflreach();
                        }
                    }();

                    const auto fnGetSpellDir = [this](int nX0, int nY0, int nX1, int nY1) -> int
                    {
                        switch(mathf::LDistance2(nX0, nY0, nX1, nY1)){
                            case 0:
                                {
                                    return m_currMotion->direction;
                                }
                            default:
                                {
                                    return pathf::getDir8(nX1 - nX0, nY1 - nY0) + DIR_BEGIN;
                                }
                        }
                    };

                    const auto standDir = [gfxEntry, &fnGetSpellDir, &action, this]() -> int
                    {
                        if(gfxEntry->motion == MOTION_ATTACKMODE){
                            return DIR_DOWN;
                        }

                        if(action.aimUID){
                            if(auto coPtr = m_processRun->findUID(action.aimUID); coPtr && coPtr->getTargetBox()){
                                if(const auto dir = m_processRun->getAimDirection(action, DIR_NONE); dir != DIR_NONE){
                                    return dir;
                                }
                            }
                            return m_currMotion->direction;
                        }
                        else{
                            return fnGetSpellDir(action.x, action.y, action.aimX, action.aimY);
                        }
                    }();

                    fflassert(pathf::dirValid(standDir));
                    m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                    {
                        .type = motionSpell,
                        .direction = standDir,
                        .x = action.x,
                        .y = action.y,
                    }));

                    m_motionQueue.back()->effect = std::unique_ptr<HeroSpellMagicEffect>(new HeroSpellMagicEffect
                    {
                        to_u8cstr(DBCOM_MAGICRECORD(magicID).name),
                        this,
                        m_motionQueue.back().get(),
                    });

                    if(UID() == m_processRun->getMyHeroUID()){
                        m_processRun->getMyHero()->setMagicCastTime(magicID);
                    }

                    switch(magicID){
                        case DBCOM_MAGICID(u8"冰沙掌"):
                        case DBCOM_MAGICID(u8"地狱火"):
                            {
                                m_motionQueue.back()->addTrigger(true, [standDir, magicID, this](MotionNode *motionPtr) -> bool
                                {
                                    // usually when reaches this cb the motionPtr is just currMotion()
                                    // but not true if in flushForcedMotion()

                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    const auto castX = motionPtr->endX;
                                    const auto castY = motionPtr->endY;

                                    for(const auto distance: {1, 2, 3, 4, 5, 6, 7, 8}){
                                        m_processRun->addDelay(distance * 100, [standDir, magicID, castX, castY, distance, castMapID = m_processRun->mapID(), this]()
                                        {
                                            if(m_processRun->mapID() != castMapID){
                                                return;
                                            }

                                            const auto [aimX, aimY] = pathf::getFrontGLoc(castX, castY, standDir, distance);
                                            if(!m_processRun->groundValid(aimX, aimY)){
                                                return;
                                            }

                                            if(magicID == DBCOM_MAGICID(u8"冰沙掌")){
                                                m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new IceThrust_RUN(aimX, aimY, standDir)));
                                            }
                                            else if(magicID == DBCOM_MAGICID(u8"地狱火")){
                                                m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new HellFire_RUN
                                                {
                                                    aimX,
                                                    aimY,
                                                    standDir,
                                                }))->addTrigger([aimX, aimY, this](BaseMagic *magicPtr)
                                                {
                                                    if(magicPtr->frame() < 10){
                                                        return false;
                                                    }

                                                    m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FireAshEffect_RUN
                                                    {
                                                        aimX,
                                                        aimY,
                                                        1000,
                                                    }));
                                                    return true;
                                                });
                                            }
                                            else{
                                                throw fflreach();
                                            }
                                        });
                                    }
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"风震天"):
                            {
                                m_motionQueue.back()->addTrigger(true, [standDir, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 4){
                                        return false;
                                    }

                                    const auto castX = motionPtr->endX;
                                    const auto castY = motionPtr->endY;
                                    const auto [aimX, aimY] = pathf::getFrontGLoc(castX, castY, standDir, 1);
                                    m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                                    {
                                        u8"风震天",
                                        u8"运行",

                                        aimX,
                                        aimY,
                                    }))->addOnDone([standDir, this](BaseMagic *magicPtr)
                                    {
                                        auto fnAddNextStep = +[](BaseMagic *magicPtr, int standDir, ProcessRun *proc, std::shared_ptr<int> magicRanPtr, void *selfFuncPtr)
                                        {
                                            const auto fixedLocMagicPtr = dynamic_cast<FixedLocMagic *>(magicPtr);
                                            const auto [nextX, nextY] = pathf::getFrontGLoc(fixedLocMagicPtr->x(), fixedLocMagicPtr->y(), standDir, 1);

                                            if(*magicRanPtr >= 5){
                                                proc->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                                                {
                                                    u8"风震天",
                                                    u8"裂解",

                                                    nextX,
                                                    nextY,
                                                }));
                                            }
                                            else{
                                                (*magicRanPtr)++;
                                                proc->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                                                {
                                                    u8"风震天",
                                                    u8"运行",

                                                    nextX,
                                                    nextY,
                                                }))->addOnDone([proc, magicRanPtr, standDir, selfFuncPtr](BaseMagic *magicPtr)
                                                {
                                                    ((void (*)(BaseMagic *, int, ProcessRun *, std::shared_ptr<int>, void *))(selfFuncPtr))(magicPtr, standDir, proc, magicRanPtr, selfFuncPtr);
                                                });
                                            }
                                        };
                                        fnAddNextStep(magicPtr, standDir, m_processRun, std::make_shared<int>(0), (void *)(fnAddNextStep));
                                    });
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"疾光电影"):
                            {
                                m_motionQueue.back()->addTrigger(true, [standDir, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                                    {
                                        u8"疾光电影",
                                        u8"运行",

                                        motionPtr->endX,
                                        motionPtr->endY,
                                        standDir - DIR_BEGIN,
                                    }));
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"乾坤大挪移"):
                            {
                                m_motionQueue.back()->addTrigger(true, [aimUID = action.aimUID, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    if(auto coPtr = m_processRun->findUID(aimUID)){
                                        coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"乾坤大挪移", u8"运行")));
                                    }
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"治愈术"):
                            {
                                m_motionQueue.back()->addTrigger(true, [magicID, action, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    const auto coPtr = [action, this]() -> ClientCreature *
                                    {
                                        if(auto coPtr = m_processRun->findUID(action.aimUID)){
                                            return coPtr;
                                        }
                                        else{
                                            return this;
                                        }
                                    }();

                                    coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(DBCOM_MAGICRECORD(magicID).name, u8"运行")));
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"圣言术"):
                        case DBCOM_MAGICID(u8"云寂术"):
                        case DBCOM_MAGICID(u8"回生术"):
                        case DBCOM_MAGICID(u8"施毒术"):
                        case DBCOM_MAGICID(u8"诱惑之光"):
                        case DBCOM_MAGICID(u8"移花接玉"):
                            {
                                m_motionQueue.back()->addTrigger(true, [magicID, action, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    if(auto coPtr = m_processRun->findUID(action.aimUID)){
                                        coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(DBCOM_MAGICRECORD(magicID).name, u8"运行")));
                                    }
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"击风"  ):
                        case DBCOM_MAGICID(u8"冰咆哮"):
                        case DBCOM_MAGICID(u8"龙卷风"):
                        case DBCOM_MAGICID(u8"爆裂火焰"):
                        case DBCOM_MAGICID(u8"地狱雷光"):
                        case DBCOM_MAGICID(u8"怒神霹雳"):
                        case DBCOM_MAGICID(u8"群体治愈术"):
                            {
                                m_motionQueue.back()->addTrigger(true, [magicID, action, this](MotionNode *motionPtr) -> bool
                                {
                                    if(motionPtr->frame < 3){
                                        return false;
                                    }

                                    const auto [aimX, aimY] = [action, this]() -> std::tuple<int, int>
                                    {
                                        if(auto coPtr = m_processRun->findUID(action.aimUID)){
                                            return coPtr->currMotion()->endLoc();
                                        }
                                        else{
                                            return action.aimLoc();
                                        }
                                    }();

                                    auto addedMagic = m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic(DBCOM_MAGICRECORD(magicID).name, u8"运行", aimX, aimY)));
                                    if(magicID == DBCOM_MAGICID(u8"击风")){
                                        addedMagic->addOnDone([aimX, aimY, magicID, this](BaseMagic *)
                                        {
                                            m_processRun->addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic(DBCOM_MAGICRECORD(magicID).name, u8"裂解", aimX, aimY)));
                                        });
                                    }
                                    return true;
                                });
                                break;
                            }
                        case DBCOM_MAGICID(u8"火球术"):
                        case DBCOM_MAGICID(u8"大火球"):
                        case DBCOM_MAGICID(u8"霹雳掌"):
                        case DBCOM_MAGICID(u8"风掌"  ):
                        case DBCOM_MAGICID(u8"月魂断玉"):
                        case DBCOM_MAGICID(u8"月魂灵波"):
                        case DBCOM_MAGICID(u8"灵魂火符"):
                        case DBCOM_MAGICID(u8"冰月神掌"):
                        case DBCOM_MAGICID(u8"冰月震天"):
                        case DBCOM_MAGICID(u8"幽灵盾"):
                        case DBCOM_MAGICID(u8"神圣战甲术"):
                        case DBCOM_MAGICID(u8"强魔震法"):
                        case DBCOM_MAGICID(u8"猛虎强势"):
                        case DBCOM_MAGICID(u8"集体隐身术"):
                            {
                                m_motionQueue.back()->addTrigger(true, [targetUID = action.aimUID, magicID, this](MotionNode *motionPtr) -> bool
                                {
                                    // usually when reaches this cb the current motion is motionPtr
                                    // but not true if in flushForcedMotion()

                                    if(motionPtr->frame < 4){
                                        return false;
                                    }

                                    const auto fromX = motionPtr->x * SYS_MAPGRIDXP;
                                    const auto fromY = motionPtr->y * SYS_MAPGRIDYP;
                                    const auto flyDir16Index = [fromX, fromY, targetUID, this]() -> int
                                    {
                                        if(const auto coPtr = m_processRun->findUID(targetUID)){
                                            if(const auto targetBox = coPtr->getTargetBox()){
                                                const auto [targetPX, targetPY] = targetBox.targetPLoc();
                                                return pathf::getDir16((targetPX - fromX) * SYS_MAPGRIDYP, (targetPY - fromY) * SYS_MAPGRIDXP);
                                            }
                                        }
                                        return (m_currMotion->direction - DIR_BEGIN) * 2;
                                    }();

                                    const auto gfxDirIndex = [magicID, flyDir16Index]()
                                    {
                                        switch(magicID){
                                            case DBCOM_MAGICID(u8"月魂断玉"): return 0;
                                            case DBCOM_MAGICID(u8"月魂灵波"): return 0;
                                            case DBCOM_MAGICID(u8"冰月震天"): return 0;
                                            default                         : return flyDir16Index;
                                        }
                                    }();

                                    m_processRun->addFollowUIDMagic(std::unique_ptr<FollowUIDMagic>(new FollowUIDMagic
                                    {
                                        DBCOM_MAGICRECORD(magicID).name,
                                        u8"运行",

                                        fromX,
                                        fromY,

                                        gfxDirIndex,
                                        flyDir16Index,

                                        targetUID,
                                        m_processRun,

                                    }))->addTrigger([uid = UID(), proc = m_processRun](BaseMagic *magic) -> bool
                                    {
                                        if(auto selfPtr = proc->findUID(uid)){
                                            if(const auto seffIDOpt = magic->getSeffID(); seffIDOpt.has_value()){
                                                selfPtr->playSoundEffect(seffIDOpt.value());
                                            }
                                        }
                                        return true;
                                    })->addOnDone([targetUID, magicID, proc = m_processRun](BaseMagic *)
                                    {
                                        if(auto coPtr = proc->findUID(targetUID)){
                                            coPtr->addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(DBCOM_MAGICRECORD(magicID).name, u8"裂解", coPtr)))->addTrigger([targetUID, proc](BaseMagic *magic)
                                            {
                                                if(auto targetPtr = proc->findUID(targetUID)){
                                                    if(const auto seffIDOpt = magic->getSeffID(); seffIDOpt.has_value()){
                                                        targetPtr->playSoundEffect(seffIDOpt.value());
                                                    }
                                                }
                                                return true;
                                            });
                                        }
                                    });
                                    return true;
                                });
                                break;
                            }
                        default:
                            {
                                break;
                            }
                    }

                    m_motionQueue.back()->addTrigger(false, [uid = UID(), magicID, proc = m_processRun](MotionNode *)
                    {
                        if(auto selfPtr = proc->findUID(uid)){
                            if(const auto seffIDOpt = DBCOM_MAGICGFXSEFFID(magicID, u8"启动"); seffIDOpt.has_value()){
                                selfPtr->playSoundEffect(seffIDOpt.value());
                            }
                        }
                        return true;
                    });

                    if(motionSpell == MOTION_SPELL0){
                        for(int i = 0; i < 2; ++i){
                            m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                            {
                                .type = MOTION_ATTACKMODE,
                                .direction = standDir,
                                .x = action.x,
                                .y = action.y,
                            }));
                        }
                    }
                }
                break;
            }
        case ACTION_ATTACK:
            {
                if(auto coPtr = m_processRun->findUID(action.aimUID)){
                    if(const auto attackDir = pathf::getOffDir(action.x, action.y, coPtr->x(), coPtr->y()); attackDir >= DIR_BEGIN && attackDir < DIR_END){
                        const auto magicID = action.extParam.attack.magicID;
                        const auto [swingMotion, motionSpeed, magicName, lagFrame] = [magicID, this]() -> std::tuple<int, int, const char8_t *, int>
                        {
                            const auto doubleHanded = [this]() -> bool
                            {
                                if(const auto &weaponItem = getWLItem(WLG_WEAPON); weaponItem){
                                    const auto &ir = DBCOM_ITEMRECORD(weaponItem.itemID);
                                    fflassert(ir);
                                    return ir.equip.weapon.doubleHand;
                                }
                                return false;
                            }();

                            switch(magicID){
                                case DBCOM_MAGICID(u8"烈火剑法"): return {doubleHanded ? MOTION_TWOVSWING : MOTION_ONEVSWING, 100, u8"烈火剑法", 0};
                                case DBCOM_MAGICID(u8"翔空剑法"): return {                                  MOTION_RANDSWING, 100, u8"翔空剑法", 0};
                                case DBCOM_MAGICID(u8"莲月剑法"): return {                                  MOTION_RANDSWING, 100, u8"莲月剑法", 0};
                                case DBCOM_MAGICID(u8"半月弯刀"): return {doubleHanded ? MOTION_TWOHSWING : MOTION_ONEHSWING, 100, u8"半月弯刀", 0};
                                case DBCOM_MAGICID(u8"十方斩"  ): return {                                  MOTION_WHEELWIND, 150, u8"十方斩"  , 3}; // 十方斩 has 6 frames while MOTION_WHEELWIND has 10
                                case DBCOM_MAGICID(u8"攻杀剑术"): return {doubleHanded ? MOTION_TWOVSWING : MOTION_ONEVSWING, 100, u8"攻杀剑术", 0};
                                case DBCOM_MAGICID(u8"刺杀剑术"): return {doubleHanded ? MOTION_TWOVSWING : MOTION_ONEVSWING, 100, u8"刺杀剑术", 0};
                                default                         : return {doubleHanded ? MOTION_TWOVSWING : MOTION_ONEVSWING, 100, u8"物理攻击", 0};
                            }
                        }();

                        m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                        {
                            .type = swingMotion,
                            .direction = attackDir,
                            .speed = motionSpeed,
                            .x = action.x,
                            .y = action.y,
                        }));

                        if(to_u8sv(magicName) != u8"物理攻击"){
                            m_motionQueue.back()->effect.reset(new MotionSyncEffect(magicName, u8"运行", this, m_motionQueue.back().get(), lagFrame));
                            if(UID() == m_processRun->getMyHeroUID()){
                                m_processRun->getMyHero()->setMagicCastTime(magicID);
                            }
                        }

                        m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                        {
                            .type = MOTION_ATTACKMODE,
                            .direction = attackDir,
                            .x = action.x,
                            .y = action.y,
                        }));

                        if(UID() == m_processRun->getMyHeroUID()){
                            m_motionQueue.back()->addTrigger(false, [aimUID = action.aimUID, this](MotionNode *)
                            {
                                if(m_processRun->repeatMagic()){
                                    return true;
                                }

                                if(auto p = m_processRun->findUID(aimUID); p && p->alive()){
                                    m_processRun->trackAttack(false, aimUID);
                                }
                                return true;
                            });
                        }
                    }
                }
                else{
                    return false;
                }

                break;
            }
        case ACTION_PICKUP:
            {
                m_motionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = MOTION_EXT_COMBINED,
                    .direction = [this]()
                    {
                        if(m_motionQueue.empty()){
                            return m_currMotion->direction;
                        }
                        else{
                            return m_motionQueue.back()->direction;
                        }
                    }(),

                    .x = action.x,
                    .y = action.y,
                    .extParam
                    {
                        .combined
                        {
                            .frames
                            {
                                {MOTION_CUT  , 0},
                                {MOTION_STAND, 3},
                            },
                        },
                    },
                }));

                if(isMyHero()){
                    m_motionQueue.back()->addTrigger(false, [this](MotionNode *) -> bool
                    {
                        m_processRun->requestPickUp();
                        return true;
                    });
                }
                break;
            }
        case ACTION_HITTED:
            {
                m_motionQueue.push_front(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = [this]() -> int
                    {
                        if(onHorse()){
                            return MOTION_ONHORSEHITTED;
                        }
                        return MOTION_HITTED;
                    }(),

                    .direction = endDir,
                    .x = endX,
                    .y = endY,
                    .extParam
                    {
                        .hitted
                        {
                            .fromUID = action.fromUID,
                        },
                    },
                }));

                m_motionQueue.front()->addTrigger(true, [this](MotionNode *) -> bool
                {
                    for(auto &p: m_attachMagicList){
                        if(p->magicID() == DBCOM_MAGICID(u8"魔法盾")){
                            // here we replace the old 魔法盾 with a new one
                            // it's possible the old one haven't trigger its onDone callback yet, but doesn't matter
                            p.reset(new AttachMagic(u8"魔法盾", u8"挨打"));
                            p->addOnDone([this](BaseMagic *)
                            {
                                // don't use p, the m_attachMagicList may re-allocate
                                // don't replace the ptr holding by p, just add a new magic, since the callback is by ptr holding by p
                                for(auto &p: m_attachMagicList){
                                    if(p->magicID() == DBCOM_MAGICID(u8"魔法盾")){
                                        addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(u8"魔法盾", u8"持续")));
                                        break;
                                    }
                                }
                            });
                            break;
                        }
                    }
                    return true;
                });
                break;
            }
        case ACTION_DIE:
            {
                // the server dismounts before the die
                // it may still arrive first
                m_onHorse = false;

                const auto [dieX, dieY, dieDir] = motionEndGLoc().at(1);
                m_forcedMotionQueue.push_back(std::unique_ptr<MotionNode>(new MotionNode
                {
                    .type = MOTION_DIE,
                    .direction = dieDir,
                    .x = dieX,
                    .y = dieY,
                }));
                break;
            }
        default:
            {
                return false;
            }
    }

    // 3. after action parse
    //    verify the whole motion queue
    return motionQueueValid();
}

HeroFrameGfxSeq Hero::getFrameGfxSeq(int motion, int direction) const
{
    if(!(motion >= MOTION_BEGIN && motion < MOTION_END)){
        return {};
    }

    if(!(direction >= DIR_BEGIN && direction < DIR_END)){
        return {};
    }

    switch(motion){
        case MOTION_STAND		    : return {.count =  4};
        case MOTION_ARROWATTACK		: return {.count =  6};
        case MOTION_SPELL0		    : return {.count =  5};
        case MOTION_SPELL1		    : return {.count =  5};
        case MOTION_HOLD		    : return {.count =  1};
        case MOTION_PUSHBACK		: return {.count =  1};
        case MOTION_PUSHBACKFLY		: return {.count =  1};
        case MOTION_ATTACKMODE		: return {.count =  3};
        case MOTION_CUT		        : return {.count =  2};
        case MOTION_ONEVSWING		: return {.count =  6};
        case MOTION_TWOVSWING		: return {.count =  6};
        case MOTION_ONEHSWING		: return {.count =  6};
        case MOTION_TWOHSWING		: return {.count =  6};
        case MOTION_SPEARVSWING     : return {.count =  6};
        case MOTION_SPEARHSWING     : return {.count =  6};
        case MOTION_HITTED          : return {.count = SYS_HITTEDFRAMES};
        case MOTION_WHEELWIND       : return {.count = 10};
        case MOTION_RANDSWING       : return {.count = 10};
        case MOTION_SPINKICK        : return {.count = 10};
        case MOTION_DIE             : return {.count = 10};
        case MOTION_ONHORSEDIE      : return {.count = 10};
        case MOTION_WALK            : return {.count = SYS_HOPFRAMES};
        case MOTION_RUN             : return {.count = SYS_HOPFRAMES};
        case MOTION_MOODEPO         : return {.count =  6};
        case MOTION_ROLL            : return {.count = 10};
        case MOTION_FISHSTAND       : return {.count =  4};
        case MOTION_FISHHAND        : return {.count =  3};
        case MOTION_FISHTHROW       : return {.count =  8};
        case MOTION_FISHPULL        : return {.count =  8};
        case MOTION_ONHORSESTAND    : return {.count =  4};
        case MOTION_ONHORSEWALK     : return {.count = SYS_HOPFRAMES};
        case MOTION_ONHORSERUN      : return {.count = SYS_HOPFRAMES};
        case MOTION_ONHORSEHITTED   : return {.count = SYS_HITTEDFRAMES};
        default                     : return {};
    }
}

std::optional<int> Hero::weaponOrder(int nMotion, int nDirection, int nFrame)
{
    // for player there are 33 motions, each motion has 8 directions
    // and each directions has 10 frames at most:
    //
    //      table_size = 33 * 8 * 10 = 2640
    //
    // each line of the table is for one motion at one frame
    // each eight lines stands for one motion
    //
    // and this table use gfx index rather than motion index
    // I need to convert nMotion -> nGfxMotionID before get the table item

    constexpr static int s_weaponOrder[2640]
    {
        #include "weaponorder.inc"
    };

    if(const auto nGfxMotionID = gfxMotionID(nMotion); nGfxMotionID.has_value()){
        return s_weaponOrder[nGfxMotionID.value() * 80 + (nDirection - DIR_BEGIN) * 10 + nFrame];
    }
    return {};
}

std::unique_ptr<MotionNode> Hero::makeWalkMotion(int nX0, int nY0, int nX1, int nY1, int nSpeed) const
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

        int nMotion = MOTION_NONE;
        switch(mathf::LDistance2(nX0, nY0, nX1, nY1)){
            case 1:
            case 2:
                {
                    nMotion = (onHorse() ? MOTION_ONHORSEWALK : MOTION_WALK);
                    break;
                }
            case 4:
            case 8:
                {
                    nMotion = MOTION_RUN;
                    break;
                }
            case  9:
            case 18:
                {
                    nMotion = MOTION_ONHORSERUN;
                    break;
                }
            default:
                {
                    return {};
                }
        }

        return std::unique_ptr<MotionNode>(new MotionNode
        {
            .type = nMotion,
            .direction = nDirV[nSDY][nSDX],
            .speed = nSpeed,
            .x = nX0,
            .y = nY0,
            .endX = nX1,
            .endY = nY1,
        });
    }

    return {};
}

std::optional<uint32_t> Hero::gfxWeaponID(int nWeapon, int nMotion, int nDirection) const
{
    if(true
            && (nWeapon    >= WEAPON_BEGIN && nWeapon    < WEAPON_END)
            && (nMotion    >= MOTION_BEGIN && nMotion    < MOTION_END)
            && (nDirection >=    DIR_BEGIN && nDirection <    DIR_END)){
        if(const auto nGfxMotionID = gfxMotionID(nMotion); nGfxMotionID.has_value()){
            return ((nWeapon - WEAPON_BEGIN) << 9) + (nGfxMotionID.value() << 3) + (nDirection - DIR_BEGIN);
        }
    }
    return {};
}

std::optional<uint32_t> Hero::gfxHairID(int nHair, int nMotion, int nDirection) const
{
    if(true
            && (nHair      >=   HAIR_BEGIN && nHair      <   HAIR_END)
            && (nMotion    >= MOTION_BEGIN && nMotion    < MOTION_END)
            && (nDirection >=    DIR_BEGIN && nDirection <    DIR_END)){
        if(const auto nGfxMotionID = gfxMotionID(nMotion); nGfxMotionID.has_value()){
            return ((nHair - HAIR_BEGIN /* hair gfx id start from 0 */) << 9) + (nGfxMotionID.value() << 3) + (nDirection - DIR_BEGIN);
        }
    }
    return {};
}

std::optional<uint32_t> Hero::gfxDressID(int nDress, int nMotion, int nDirection) const
{
    if(true
            && (nDress     >=  DRESS_BEGIN && nDress     <  DRESS_END)  // DRESS_BEGIN is naked
            && (nMotion    >= MOTION_BEGIN && nMotion    < MOTION_END)
            && (nDirection >=    DIR_BEGIN && nDirection <    DIR_END)){
        if(const auto nGfxMotionID = gfxMotionID(nMotion); nGfxMotionID.has_value()){
            return ((nDress - DRESS_BEGIN) << 9) + (nGfxMotionID.value() << 3) + (nDirection - DIR_BEGIN);
        }
    }
    return {};
}

std::optional<uint32_t> Hero::gfxHelmetID(int nHelmet, int nMotion, int nDirection) const
{
    if(true
            && (nHelmet    >= HELMET_BEGIN && nHelmet    < HELMET_END)
            && (nMotion    >= MOTION_BEGIN && nMotion    < MOTION_END)
            && (nDirection >=    DIR_BEGIN && nDirection <    DIR_END)){
        if(const auto nGfxMotionID = gfxMotionID(nMotion); nGfxMotionID.has_value()){
            return ((nHelmet - HELMET_BEGIN) << 9) + (nGfxMotionID.value() << 3) + (nDirection - DIR_BEGIN);
        }
    }
    return {};
}

int Hero::currStep() const
{
    fflassert(motionValid(m_currMotion));
    switch(m_currMotion->type){
        case MOTION_WALK:
        case MOTION_ONHORSEWALK:
            {
                return 1;
            }
        case MOTION_RUN:
            {
                return 2;
            }
        case MOTION_ONHORSERUN:
            {
                return 3;
            }
        default:
            {
                return 0;
            }
    }
}

ClientCreature::TargetBox Hero::getTargetBox() const
{
    switch(currMotion()->type){
        case MOTION_DIE:
            {
                return {};
            }
        default:
            {
                break;
            }
    }

    const auto dressGfxIndex = [this]() -> int
    {
        if(const auto &dressItem = getWLItem(WLG_DRESS)){
            return DBCOM_ITEMRECORD(dressItem.itemID).shape;
        }
        return DRESS_BEGIN; // naked
    }();

    const auto texBaseID = gfxDressID(dressGfxIndex, currMotion()->type, currMotion()->direction);
    if(!texBaseID.has_value()){
        return {};
    }

    auto [bodyFrameTexPtr, dx, dy] = g_heroDB->retrieve(PNGTexOffDB::humanKey(texBaseID.value(), gender()), currMotion()->frame);
    if(!bodyFrameTexPtr){
        return {};
    }

    auto [bodyFrameW, bodyFrameH] = SDLDeviceHelper::getTextureSize(bodyFrameTexPtr);
    if(const auto horseKey = gfxHorseKey(currMotion()->type, currMotion()->direction, false); horseKey.has_value()){
        if(const auto [horseFrameTexPtr, horseDX, horseDY] = g_monsterDB->retrieve(horseKey.value(), currMotion()->frame); horseFrameTexPtr){
            const auto [horseFrameW, horseFrameH] = SDLDeviceHelper::getTextureSize(horseFrameTexPtr);
            const auto y0 = std::min<int>(dy, horseDY);
            const auto y1 = std::max<int>(dy + bodyFrameH, horseDY + horseFrameH);

            dy = y0;
            bodyFrameW = std::max<int>(bodyFrameW, horseFrameW);
            bodyFrameH = y1 - y0;
        }
    }
    return getTargetBoxHelper(dy, bodyFrameW, bodyFrameH);
}

const SDItem &Hero::getWLItem(int wltype) const
{
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        throw fflpanic("invalid wltype: {}", wltype);
    }
    return m_sdWLDesp.wear.getWLItem(wltype);
}

bool Hero::setWLItem(int wltype, SDItem item, bool playSound)
{
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        throw fflpanic("invalid wear/look type: {}", wltype);
    }

    if(item.itemID == 0){
        m_sdWLDesp.wear.setWLItem(wltype, {});
        return true;
    }

    if(!item){
        throw fflpanic("invalid itemID: {}", item.itemID);
    }

    const auto &ir = DBCOM_ITEMRECORD(item.itemID);
    if(!ir){
        throw fflpanic("invalid itemID: {}", item.itemID);
    }

    switch(wltype){
        case WLG_DRESS:
            {
                if((to_u8sv(ir.type) != u8"衣服") || (ir.clothGender().value() != gender())){
                    return false;
                }
                break;
            }
        default:
            {
                if(!ir.wearable(wltype)){
                    return false;
                }
                break;
            }
    }

    m_sdWLDesp.wear.setWLItem(wltype, std::move(item));
    if(playSound){
        switch(wltype){
            case WLG_WEAPON  : playSoundEffect(0X01020000 + 111); break;
            case WLG_DRESS   : playSoundEffect(0X01020000 + 112); break;
            case WLG_RING0   :
            case WLG_RING1   : playSoundEffect(0X01020000 + 113); break;
            case WLG_ARMRING0:
            case WLG_ARMRING1: playSoundEffect(0X01020000 + 114); break;
            case WLG_NECKLACE: playSoundEffect(0X01020000 + 115); break;
            case WLG_HELMET  : playSoundEffect(0X01020000 + 116); break;
            default          : playSoundEffect(0X01020000 + 118); break;
        }
    }
    return true;
}

void Hero::jumpLoc(int x, int y, int direction)
{
    // drop pending motions without running their triggers
    // caller should flush them first if they still need to run

    m_motionQueue.clear();
    m_forcedMotionQueue.clear();

    m_currMotion.reset(new MotionNode
    {
        .type = [this]()
        {
            if(onHorse()){
                return MOTION_ONHORSESTAND;
            }
            return MOTION_STAND;
        }(),

        .direction = direction,
        .x = x,
        .y = y,
    });

    m_startShiftX = 0;
    m_startShiftY = 0;
}

bool Hero::interruptAt(const ActionNode &action)
{
    // instead of playing the hop to its end and coming back

    if(action.type != ACTION_MOVE || !m_forcedMotionQueue.empty()){
        return false;
    }

    const auto [shiftX, shiftY] = getShift(m_currMotion->frame);
    const auto startShiftX = (m_currMotion->x - action.x) * SYS_MAPGRIDXP + shiftX;
    const auto startShiftY = (m_currMotion->y - action.y) * SYS_MAPGRIDYP + shiftY;

    if(std::abs(startShiftX) > SYS_MAPGRIDXP || std::abs(startShiftY) > SYS_MAPGRIDYP){
        return false;
    }

    auto motion = makeWalkMotion(action.x, action.y, action.aimX, action.aimY, action.speed);
    if(!motion){
        return false;
    }

    m_currMotion = std::move(motion);
    m_motionQueue.clear();
    m_startShiftX = startShiftX;
    m_startShiftY = startShiftY;
    m_lastActive = SDL_GetTicks();
    return true;
}

bool Hero::interruptHop()
{
    if(!m_forcedMotionQueue.empty() || !hopMotion(m_currMotion->type)){
        return false;
    }

    const auto [x, y] = location();
    const auto [shiftX, shiftY] = getShift(m_currMotion->frame);
    const auto direction = m_currMotion->direction;

    m_startShiftX = (m_currMotion->x - x) * SYS_MAPGRIDXP + shiftX;
    m_startShiftY = (m_currMotion->y - y) * SYS_MAPGRIDYP + shiftY;

    m_currMotion.reset(new MotionNode
    {
        .type = onHorse() ? MOTION_ONHORSESTAND : MOTION_STAND,
        .direction = direction,
        .x = x,
        .y = y,
    });

    m_motionQueue.clear();
    return true;
}

bool Hero::deadFadeOut()
{
    switch(m_currMotion->type){
        case MOTION_DIE:
            {
                if(!m_currMotion->extParam.die.fadeOut){
                    m_currMotion->extParam.die.fadeOut = 1;
                }
                return true;
            }
        default:
            {
                return false; // TODO push an ActionDie here
            }
    }
}

void Hero::setBuff(int type, int state)
{
    switch(type){
        case BFT_SHIELD:
            {
                switch(state){
                    case BFS_OFF:
                        {
                            for(auto p = m_attachMagicList.begin(); p != m_attachMagicList.end();){
                                if(p->get()->magicID() == DBCOM_MAGICID(u8"魔法盾")){
                                    p = m_attachMagicList.erase(p);
                                }
                                else{
                                    p++;
                                }
                            }
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        default:
            {
                break;
            }
    }
}

bool Hero::hasSwingMagic(uint32_t magicID) const
{
    return m_swingMagicList.contains(magicID);
}

void Hero::toggleSwingMagic(uint32_t magicID, std::optional<bool> enable)
{
    if(enable.has_value()){
        if(enable.value()){
            m_swingMagicList.insert(magicID);
        }
        else{
            m_swingMagicList.erase(magicID);
        }
    }
    else{
        if(m_swingMagicList.contains(magicID)){
            m_swingMagicList.erase(magicID);
        }
        else{
            m_swingMagicList.insert(magicID);
        }
    }
}

uint32_t Hero::getNameColor() const
{
    if(m_name.empty() && !m_nameQueried){
        queryName();
        m_nameQueried = true;
    }

    // a red name stays red during guild war
    if(colorf::maskRGB(m_nameColor) != colorf::RED){
        if(const auto color = m_processRun->getGuildWarNameColor(getGuildID())){
            return color.value() + colorf::A_SHF(0XFF);
        }
    }
    return m_nameColor;
}

void Hero::queryName() const
{
    CMQueryPlayerName cmQPN;
    std::memset(&cmQPN, 0, sizeof(cmQPN));

    cmQPN.uid = UID();
    g_client->send({CM_QUERYPLAYERNAME, cmQPN});
}

void Hero::queryStall() const
{
    m_processRun->requestQueryStall(dbid());
}

void Hero::checkQueryGuild() const
{
    if(!m_guildQueried){
        m_guildQueried = true;

        CMQueryPlayerGuild cmQPG;
        std::memset(&cmQPG, 0, sizeof(cmQPG));

        cmQPG.dbid = dbid();
        g_client->send({CM_QUERYPLAYERGUILD, cmQPG});
    }
}

bool Hero::isMyHero() const
{
    return UID() == m_processRun->getMyHeroUID();
}
