#pragma once
#include <cstdint>
#include <cctype>
#include <tuple>
#include <array>
#include <optional>
#include "serdesmsg.hpp"
#include "jobf.hpp"
#include "creaturemovable.hpp"
#include "gui/underbodyboard/underbodyboard.hpp"

struct HeroFrameGfxSeq final
{
    const int count = 0;

    operator bool() const
    {
        return count > 0;
    }
};

class Hero: public CreatureMovable
{
    protected:
        uint8_t m_horse;   // last ridden horse, kept after dismount, on-horse motions still playing draw it
        bool    m_onHorse;

    protected:
        mutable bool m_nameQueried = false;
        std::string  m_name;
        uint32_t     m_nameColor;

    protected:
        bool m_gender;

    protected:
        int m_job;

    protected:
        SDWLDesp m_sdWLDesp;

    protected:
        bool m_teamLeader = false;

    protected:
        bool m_stallSelling = false;
        mutable bool m_stallNameQueried = false;
        std::string  m_stallName;

    protected:
        mutable bool m_guildQueried = false;
        uint32_t     m_guildID = 0;
        std::string  m_guildName;
        std::string  m_guildTitle;

    protected:
        std::unordered_set<uint32_t> m_swingMagicList;

    protected:
        UnderBodyBoard m_underBodyBoard;

    public:
        Hero(uint64_t, bool, int, ProcessRun *, const ActionNode &, uint8_t = HORSE_NONE);

    public:
        ~Hero() = default;

    public:
        bool update(double) override;

    public:
        virtual bool queueActionOnIdle()
        {
            return false;
        }

        // on every frame tick before the motion moves on, true to switch to the queued action now
        // only queues and decides, update() does the switch
        virtual bool queueInterrupt()
        {
            return false;
        }

    public:
        void drawFrame(int, int, int, int, bool) override;

    public:
        bool processOverHeadEvent(const SDL_Event &, bool, int, int);

    private:
        std::tuple<int, int> getOverHeadLoc(int, int, int) const;

    public:
        void addPlayerSay(const std::string &);

    public:
        bool onHorse() const
        {
            return m_onHorse;
        }

        // HORSE_NONE dismounts
        void setHorse(uint8_t);

    public:
        bool motionValid(const std::unique_ptr<MotionNode> &) const override;

    public:
        bool parseAction(const ActionNode &) override;

    public:
        uint8_t horse() const
        {
            return m_horse;
        }

        bool gender() const
        {
            return m_gender;
        }

        uint32_t dbid() const
        {
            return uidf::getPlayerDBID(UID());
        }

        SDChatPeerID cpid() const
        {
            return SDChatPeerID(CPR_PLAYER, dbid());
        }

        int job() const
        {
            return m_job;
        }

    public:
        HeroFrameGfxSeq getFrameGfxSeq(int, int) const;

    public:
        int getFrameCount(const MotionNode *motionPtr) const override
        {
            if(motionPtr->type == MOTION_EXT_COMBINED){
                return motionPtr->extParam.combined.frames.size();
            }
            else{
                return getFrameGfxSeq(motionPtr->type, motionPtr->direction).count;
            }
        }

    public:
        static std::optional<int> weaponOrder(int, int, int);

    protected:
        std::unique_ptr<MotionNode> makeWalkMotion(int, int, int, int, int) const override;

    protected:
        static std::optional<uint32_t> gfxMotionID(int motion)
        {
            if((motion >= MOTION_BEGIN) && (motion < MOTION_END)){
                return motion - MOTION_BEGIN;
            }
            return {};
        }

    protected:
        std::optional<uint32_t> gfxHairID  (int, int, int) const;
        std::optional<uint32_t> gfxDressID (int, int, int) const;
        std::optional<uint32_t> gfxWeaponID(int, int, int) const;
        std::optional<uint32_t> gfxHelmetID(int, int, int) const;
        std::optional<uint32_t> gfxHorseKey(int, int, bool) const;

    public:
        int maxStep() const override
        {
            return onHorse() ? 3 : 2;
        }

    public:
        int currStep() const override;

    public:
        ClientCreature::TargetBox getTargetBox() const override;

    public:
        void setWLDesp(SDWLDesp desp)
        {
            m_sdWLDesp = std::move(desp);
        }

        void setName(const char *name, uint32_t nameColor)
        {
            m_name = str_haschar(name) ? name : "";
            m_nameColor = (colorf::maskRGB(nameColor) ? nameColor : colorf::WHITE) + colorf::A_SHF(0XFF);

            while(!m_name.empty() && std::isdigit(static_cast<unsigned char>(m_name.back()))){
                m_name.pop_back();
            }
        }

        const auto &getWLDesp() const
        {
            return m_sdWLDesp;
        }

    public:
        std::string getName() const override
        {
            if(m_name.empty() && !m_nameQueried){
                queryName();
                m_nameQueried = true;
            }
            return m_name;
        }

        uint32_t getNameColor() const;

    private:
        void queryName() const;

    public:
        const SDItem &getWLItem(int) const;
        bool          setWLItem(int, SDItem, bool playSound = false);

    public:
        void jumpLoc(int, int, int);

    public:
        // the player interrupted its hop at (x, y) and turned, a move from there with ACTF_INTERRUPT, the server moved it from the hop end
        // walks on to the move's end from where it's drawn
        // false if this client shows it too far away, i.e. a hop behind, then it's played as usual
        bool interruptAt(const ActionNode &);

        // the current hop becomes a stand at location(), drawn where it is
        // false if it's not on a hop or forced motions wait, nothing changed
        bool interruptHop();

    protected:
        std::unique_ptr<MotionNode> makeIdleMotion() const override
        {
            return std::unique_ptr<MotionNode>(new MotionNode
            {
                .type = onHorse() ? MOTION_ONHORSESTAND : MOTION_STAND,
                .direction = m_currMotion->direction,
                .x = m_currMotion->endX,
                .y = m_currMotion->endY,
            });
        }

    protected:
        bool deadFadeOut() override;

    public:
        void setBuff(int, int) override;

    public:
        bool hasSwingMagic(uint32_t) const;
        void toggleSwingMagic(uint32_t, std::optional<bool> = {});

    public:
        virtual bool hasTeam() const
        {
            return false;
        }

        bool isTeamLeader() const
        {
            return m_teamLeader;
        }

        void setTeamLeader(bool teamLeader)
        {
            m_teamLeader = teamLeader;
        }

    public:
        bool stallSelling() const
        {
            return m_stallSelling;
        }

        void setStallSelling(bool selling)
        {
            if(m_stallSelling != selling){
                m_stallSelling = selling;
                m_stallName.clear();
                m_stallNameQueried = false;
            }
        }

        void setStallName(std::string stallName)
        {
            m_stallName = std::move(stallName);
        }

        const std::string &getStallName() const
        {
            if(m_stallSelling && m_stallName.empty() && !m_stallNameQueried){
                queryStall();
                m_stallNameQueried = true;
            }
            return m_stallName;
        }

    private:
        void queryStall() const;

    public:
        void setGuild(uint32_t guildID, std::string guildName, std::string guildTitle)
        {
            m_guildQueried = true;
            m_guildID    = guildID;
            m_guildName  = std::move(guildName);
            m_guildTitle = std::move(guildTitle);
        }

        uint32_t getGuildID() const
        {
            checkQueryGuild();
            return m_guildID;
        }

        const std::string &getGuildName() const
        {
            checkQueryGuild();
            return m_guildName;
        }

        const std::string &getGuildTitle() const
        {
            checkQueryGuild();
            return m_guildTitle;
        }

    private:
        void checkQueryGuild() const;

    public:
        bool isMyHero() const;

    public:
        uint32_t faceGfxID() const
        {
            return Hero::faceGfxID(gender(), job());
        }

    public:
        uint32_t static faceGfxID(bool argGender, int argJob)
        {
            const auto jobIndexList = jobf::jobGfxIndex(argJob);
            fflassert(!jobIndexList.empty());
            return UINT32_C(0X02000000) + to_u32(jobIndexList.front() * 2 + (argGender ? 0 : 1));
        }
};
