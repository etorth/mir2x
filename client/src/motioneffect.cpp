#include "strf.hpp"
#include "hero.hpp"
#include "pathf.hpp"
#include "colorf.hpp"
#include "sdldevice.hpp"
#include "magicdb.hpp"
#include "motioneffect.hpp"
#include "clientcreature.hpp"

extern MagicDB *g_magicDB;
extern SDLDevice *g_sdlDevice;

MotionEffect::MotionEffect(const char8_t *magicName, const char8_t *stageName, MotionNode *motionPtr)
    : m_accuTime(0.0)
    , m_motion(motionPtr)
    , m_gfxEntryPair([magicName, stageName]()
      {
          fflassert(str_haschar(magicName));
          fflassert(str_haschar(stageName));

          const auto gfxPair = DBCOM_MAGICGFXENTRY(magicName, stageName);
          fflassert(gfxPair.first);
          fflassert(gfxPair.first->loop == 0);
          fflassert(gfxPair.first->checkType(u8"附着"));

          fflassert(gfxPair.first->speed >= SYS_MINSPEED);
          fflassert(gfxPair.first->speed <= SYS_MAXSPEED);
          return gfxPair;
      }())
    , m_gfxFrameCount([this]()
      {
          fflassert(m_motion);
          fflassert(pathf::dirValid(m_motion->direction));
          return g_magicDB->frameCount(m_gfxEntry, gfxDirIndex());
      }())
{
    fflassert(m_gfxFrameCount > 0, m_gfxFrameCount);
}

int MotionEffect::gfxDirIndex() const
{
    if(m_gfxEntry->gfxDirType > 1){
        return m_motion->direction - DIR_BEGIN;
    }
    return 0;
}

std::optional<std::tuple<uint32_t, int>> MotionEffect::gfxSeqFrame() const
{
    fflassert(!done());
    if(m_gfxEntry->gfxID == SYS_U32NIL){
        return {};
    }

    if(const auto gfxIndex = gfxFrame(); gfxIndex >= 0){
        return std::make_tuple(MagicDB::seqID(m_gfxEntry->gfxID, gfxDirIndex()), gfxIndex);
    }
    return {};
}

void MotionEffect::drawShift(int shiftX, int shiftY, uint32_t modColor) const
{
    // m_motion is always valid in this function
    // because we call it by currMotion: CO::m_currMotion->effect->drawShift()

    fflassert(!done());
    if(const auto seqFrame = gfxSeqFrame()){
        if(auto [texPtr, offX, offY] = g_magicDB->retrieve(std::get<0>(seqFrame.value()), std::get<1>(seqFrame.value())); texPtr){
            SDLDeviceHelper::EnableTextureModColor enableModColor(texPtr, colorf::modRGBA(m_gfxEntryRef ? m_gfxEntryRef->modColor : m_gfxEntry->modColor, modColor));
            SDLDeviceHelper::EnableTextureBlendMode enableBlendMode(texPtr, SDL_BLENDMODE_BLEND);
            g_sdlDevice->drawTexture(texPtr, shiftX + offX, shiftY + offY);
        }
    }
}

HeroSpellMagicEffect::HeroSpellMagicEffect(const char8_t *magicName, Hero *heroPtr, MotionNode *motionPtr)
    : MotionEffect(magicName, u8"启动", motionPtr)
    , m_hero(heroPtr)
{
    fflassert(m_hero);
    switch(m_motion->type){
        case MOTION_SPELL0:
        case MOTION_SPELL1:
        case MOTION_ATTACKMODE: break;
        default: throw fflpanic("invalid motion type: {}", motionName(m_motion->type));
    }

    switch(m_gfxEntry->gfxDirType){
        case  1: break;
        case  8: break;
        default: throw fflpanic("invalid gfxDirType: {}", m_gfxEntry->gfxDirType);
    }
}

int HeroSpellMagicEffect::frameCount() const
{
    switch(m_motion->type){
        case MOTION_SPELL0: return std::max<int>(MotionEffect::frameCount(), 8);
        case MOTION_SPELL1:
        case MOTION_ATTACKMODE: return std::max<int>(MotionEffect::frameCount(), 10);
        default: throw fflpanic("invalid motion type: {}", motionName(m_motion->type));
    }
}

std::optional<std::tuple<uint32_t, int>> HeroSpellMagicEffect::gfxSeqFrame() const
{
    if(frame() < MotionEffect::frameCount()){
        return MotionEffect::gfxSeqFrame();
    }
    return {};
}

void HeroSpellMagicEffect::update(double fUpdateTime)
{
    fflassert(!done());
    m_accuTime += fUpdateTime;

    if(m_hero->checkUpdate(fUpdateTime)){
        const int effectEndFrame = frameCount() - 1;
        const int motionEndFrame = m_hero->getFrameCountEx(m_motion) - 1;
        const int motionSyncFrameCount = [this]() -> int
        {
            if(m_motion->type == MOTION_SPELL0){
                return 3;
            }
            return 1;
        }();
        const int effectSyncFrameCount = [motionSyncFrameCount, this]() -> int
        {
            return std::lround((to_df(speed()) * motionSyncFrameCount) / m_motion->speed);
        }();

        if( m_motion->frame >= motionEndFrame - motionSyncFrameCount && frame() < effectEndFrame - effectSyncFrameCount){
            m_motion->frame  = motionEndFrame - motionSyncFrameCount;
        }
        else{
            m_hero->updateMotion(false);
        }
    }
}

MotionAlignedEffect::MotionAlignedEffect(const char8_t *magicName, const char8_t *stageName, ClientCreature *creaturePtr, MotionNode *motionPtr, bool useMotionSpeed)
    : MotionEffect(magicName, stageName, motionPtr)
    , m_creature(creaturePtr)
    , m_useMotionSpeed(useMotionSpeed)
{}

int MotionAlignedEffect::absFrame() const
{
    const auto fspeed = [this]() -> double
    {
        if(m_useMotionSpeed){
            return to_df(m_motion->speed * m_gfxFrameCount) / to_df(m_creature->getFrameCountEx(m_motion));
        }
        return to_df(m_gfxEntry->speed);
    }();
    return std::lround((m_accuTime / 1000.0) * SYS_DEFFPS * (fspeed / 100.0));
}

void MotionAlignedEffect::update(double fUpdateTime)
{
    fflassert(!done());
    m_accuTime += fUpdateTime;

    if(m_creature->checkUpdate(fUpdateTime)){
        m_creature->updateMotion(false);
    }
}

MotionSyncEffect::MotionSyncEffect(const char8_t *magicName, const char8_t *stageName, ClientCreature *creaturePtr, MotionNode *motionPtr, int lagFrame)
    : MotionEffect(magicName, stageName, motionPtr)
    , m_creature(creaturePtr)
    , m_lagFrame(lagFrame)
{}

int MotionSyncEffect::speed() const
{
    // previously redefined:
    //
    //     MotionSyncEffect::absFrame() const
    //     {
    //         return m_motion->frame;
    //     }
    //
    // the problem is m_motion->frame never go above frameCount
    // this makes MotionSyncEffect::done() never returns true, then the ClientCreature::update() gets stuck

    return m_motion->speed;
}

int MotionSyncEffect::gfxFrame() const
{
    return absFrame() - m_lagFrame;
}

int MotionSyncEffect::frameCount() const
{
    return std::min<int>(MotionEffect::frameCount() + m_lagFrame, m_creature->getFrameCountEx(m_motion));
}

void MotionSyncEffect::update(double fUpdateTime)
{
    fflassert(!done());
    m_accuTime += fUpdateTime;

    if(m_creature->checkUpdate(fUpdateTime)){
        m_creature->updateMotion(false);
    }
}
