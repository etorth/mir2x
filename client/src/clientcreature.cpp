#include <cmath>
#include <algorithm>
#include <tinyxml2.h>
#include <SDL3/SDL.h>

#include "log.hpp"
#include "strf.hpp"
#include "mathf.hpp"
#include "motion.hpp"
#include "fflerror.hpp"
#include "sysconst.hpp"
#include "sdldevice.hpp"
#include "ascendstr.hpp"
#include "processrun.hpp"
#include "magicrecord.hpp"
#include "protocoldef.hpp"
#include "attachmagic.hpp"
#include "soundeffectdb.hpp"
#include "clientcreature.hpp"
#include "clientmonster.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern SDLDevice *g_sdlDevice;
extern SoundEffectDB *g_seffDB;
extern ClientArgParser *g_clientArgParser;

std::tuple<int, int> ClientCreature::hitOffset() const
{
    // hit gfx of flying magics, like 火球术 裂解, is an attach magic drawn relative to anchorPLoc()
    // the gfx is designed for human body, whose target point is about anchorPLoc() + (24, -22)
    // returns the offset to move the hit gfx to target point of current body, otherwise big monsters get hit at legs

    constexpr int humanTargetOffX = SYS_MAPGRIDXP / 2;
    constexpr int humanTargetOffY = -22;

    if(const auto box = getTargetBox()){
        const auto [targetPX, targetPY] = box.targetPLoc();
        const auto [anchorPX, anchorPY] = anchorPLoc();
        return
        {
            targetPX - anchorPX - humanTargetOffX,
            targetPY - anchorPY - humanTargetOffY,
        };
    }
    return {0, 0};
}

bool ClientCreature::showName(int focusMask) const
{
    return m_processRun->getRuntimeConfig<RTCFG_显示角色名字>() || (focusMask & (1 << FOCUS_MOUSE));
}

void ClientCreature::drawName(int centerX, int topY) const
{
    m_nameBoard.draw({.x = centerX - m_nameBoard.w() / 2, .y = topY});
}

bool ClientCreature::advanceMotionFrame()
{
    m_currMotion->frame = (m_currMotion->frame + 1) % getFrameCountEx(m_currMotion.get());
    return true;
}

void ClientCreature::updateAttachGUI(double fUpdateTime)
{
    m_nameBoard.update(fUpdateTime);
    m_overHeadBoard.update(fUpdateTime);
}

void ClientCreature::updateAttachMagic(double fUpdateTime)
{
    for(auto p = m_attachMagicList.begin(); p != m_attachMagicList.end();){
        if((*p)->update(fUpdateTime)){
            p = m_attachMagicList.erase(p);
        }
        else{
            ++p;
        }
    }
}

void ClientCreature::setBuffIDList(SDBuffIDList list)
{
    m_overHeadBoard.setBuffIDList(list);
    m_sdBuffIDList = std::move(list);
}

void ClientCreature::updateHealth(SDHealth health)
{
    const int pixelX = x() * SYS_MAPGRIDXP + SYS_MAPGRIDXP / 2;
    const int pixelY = y() * SYS_MAPGRIDYP - SYS_MAPGRIDYP * 1;

    if(!m_sdHealth.has_value()){
        m_sdHealth = std::move(health);
        return;
    }

    const int diffHP = health.hp - m_sdHealth.value().hp;
    const int diffMP = health.mp - m_sdHealth.value().mp;

    m_sdHealth = health;
    if(diffHP > 0){
        m_processRun->addAscendStr(ASCENDSTR_GREEN, diffHP, pixelX, pixelY);
    }
    else if(diffHP < 0){
        m_processRun->addAscendStr(ASCENDSTR_RED, diffHP, pixelX, pixelY);
    }

    if(diffMP > 0){
        m_processRun->addAscendStr(ASCENDSTR_BLUE, diffMP, pixelX, pixelY - (diffHP ? SYS_MAPGRIDYP : 0));
    }
}

bool ClientCreature::alive() const
{
    if(!motionValid(m_currMotion)){
        throw fflpanic("invalid motion detected");
    }

    switch(m_currMotion->type){
        case MOTION_DIE:
        case MOTION_MON_DIE:
            {
                return false;
            }
        default:
            {
                return true;
            }
    }
}

bool ClientCreature::active() const
{
    if(!motionValid(m_currMotion)){
        throw fflpanic("invalid motion detected");
    }

    switch(m_currMotion->type){
        case MOTION_DIE:
        case MOTION_MON_DIE:
            {
                return (m_currMotion->frame + 1) < getFrameCountEx(m_currMotion.get());
            }
        default:
            {
                return true;
            }
    }
}

bool ClientCreature::visible() const
{
    fflassert(motionValid(m_currMotion));
    switch(m_currMotion->type){
        case MOTION_DIE:
            {
                fflassert(type() == UID_PLY);
                return ((m_currMotion->frame + 1) < getFrameCountEx(m_currMotion.get())) || (m_currMotion->extParam.die.fadeOut < 255);
            }
        case MOTION_MON_DIE:
            {
                // NOTE check (frame + 1) < frameCount
                // because ClientCreature::update() guarantees frame < frmeCount always true

                fflassert(type() == UID_MON);
                if((m_currMotion->frame + 1) < getFrameCountEx(m_currMotion.get())){
                    return true;
                }

                const auto monCPtr = dynamic_cast<const ClientMonster *>(this);
                if(monCPtr->getMR().deadFadeOut){
                    return m_currMotion->extParam.die.fadeOut < 255;
                }

                fflassert(m_currMotion->extParam.die.fadeOut == 0);
                return false;
            }
        default:
            {
                return true;
            }
    }
}

ClientCreature::ClientCreature(uint64_t uid, ProcessRun *runProc)
    : m_UID(uid)
    , m_processRun(runProc)
    , m_lastActive(0)
    , m_lastQuerySelf(0)
    , m_nameBoard
      {{
          .textFunc = [this]() -> std::string
          {
              if(g_clientArgParser->drawUID){
                  return str_printf("%s(%llu)", getName().c_str(), to_llu(UID()));
              }
              return getName();
          },
      }}
    , m_overHeadBoard{{.runProc=runProc, .creature=this}}
{
    fflassert(m_UID);
    fflassert(m_processRun);
    m_lastUpdateTime = m_processRun->getAccuUpdateTime(); // don't skip the first frame
}

bool ClientCreature::checkUpdate(double fUpdateTime)
{
    fflassert(fUpdateTime >= 0.0);

    // frame lock
    // all creatures switch frame on the global grid of k * frameDelay, not by their own clocks
    // then creatures with same speed always switch frame at same time, otherwise they shake relative to each other
    //
    // m_lastUpdateTime is aligned to grid of its frameDelay when switched
    // epsilon helps to get the correct grid index of m_lastUpdateTime if frameDelay doesn't change because of floating point precision

    const auto eps = 1.0e-6; // prevent std::floor(4.99999...) = 4, instead of 5
    const auto frameDelay = m_currMotion->frameDelay();
    const auto globalCurrTime = m_processRun->getAccuUpdateTime();

    if(globalCurrTime >= (std::floor(m_lastUpdateTime / frameDelay + eps) + 1.0) * frameDelay){
        m_lastUpdateTime = std::floor(globalCurrTime / frameDelay) * frameDelay;
        return true;
    }
    return false;
}

void ClientCreature::querySelf()
{
    m_lastQuerySelf = SDL_GetTicks();
    m_processRun->queryCORecord(UID());
}

bool ClientCreature::isMonster(const char8_t *name) const
{
    return (type() == UID_MON) && (dynamic_cast<const ClientMonster *>(this)->monsterID() == DBCOM_MONSTERID(name));
}

void ClientCreature::setBuff(int, int)
{
    // do nothing by default
}

void ClientCreature::playSoundEffect(uint32_t seffID)
{
    if(seffID == SYS_U32NIL){
        return;
    }

    fflassert(m_processRun);
    fflassert(m_processRun->getMyHero());
    m_processRun->playSoundEffectAt(seffID, x(), y(), 1);
}
