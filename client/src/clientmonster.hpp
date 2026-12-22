#pragma once
#include <tuple>
#include <optional>
#include "uidf.hpp"
#include "pathf.hpp"
#include "client.hpp"
#include "clientmsg.hpp"
#include "protocoldef.hpp"
#include "creaturemovable.hpp"

class ClientMonster;
struct MonsterFrameGfxSeq final
{
    const std::optional<int>      gfxLookID {};
    const std::optional<int>    gfxMotionID {};
    const std::optional<int> gfxDirectionID {};

    const int begin = 0;
    const int count = 0;
    const bool reverse = false;

    operator bool() const
    {
        return begin >= 0 && count > 0;
    }

    // returns {sequence key, frame in the sequence}
    std::optional<std::tuple<uint32_t, int>> gfxID(const ClientMonster *, std::optional<int> = {}, bool = false) const;
};

class ClientMonster: public CreatureMovable
{
    private:
        const uint64_t m_masterUID; // 0 if no master

    private:
        // spawn display name
        // server marks a spawn having one by ACTF_ALTNAME
        //
        // nullopt   : record name
        //     empty : query pending
        // non-empty : the display name
        //
        std::optional<std::string> m_altName {};

    public:
        ClientMonster(uint64_t uid, uint64_t masterUID, ProcessRun *proc, const ActionNode &action)
            : ClientMonster(uid, masterUID, proc)
        {
            switch(action.type){
                case ACTION_DIE:
                    {
                        m_currMotion.reset(new MotionNode
                        {
                            .type = MOTION_MON_DIE,
                            .direction = pathf::dirValid(action.direction) ? to_d(action.direction) : DIR_UP,
                            .x = action.x,
                            .y = action.y,
                        });

                        if(const auto deathEffectName = str_printf(u8"%s_死亡特效", to_cstr(monsterName())); DBCOM_MAGICID(to_u8cstr(deathEffectName))){
                            m_currMotion->addTrigger(true, [deathEffectName, this](MotionNode *) -> bool
                            {
                                addAttachMagic(std::unique_ptr<AttachMagic>(new AttachMagic(to_u8cstr(deathEffectName), u8"运行")));
                                return true;
                            });
                        }
                        break;
                    }
                default:
                    {
                        m_currMotion.reset(new MotionNode
                        {
                            .type = MOTION_MON_STAND,
                            .direction = pathf::dirValid(action.direction) ? to_d(action.direction) : DIR_UP,
                            .x = action.x,
                            .y = action.y,
                        });
                        break;
                    }
            }
        }

    protected:
        ClientMonster(uint64_t, uint64_t, ProcessRun *); // uid, master uid, proc

    public:
        bool update(double) override;

    public:
        void drawFrame(int, int, int, int, bool) const override;

    public:
        uint32_t monsterID() const
        {
            return uidf::getMonsterID(UID());
        }

        std::u8string_view monsterName() const
        {
            return DBCOM_MONSTERRECORD(monsterID()).name;
        }

        const auto &getMR() const
        {
            return DBCOM_MONSTERRECORD(monsterID());
        }

        int lookID() const
        {
            return getMR().lookID;
        }

    public:
        uint64_t masterUID() const
        {
            return m_masterUID;
        }

    public:
        std::string getName() const override;

    public:
        void markAltName();
        void setAltName(std::string);

    public:
        uint32_t getSeffID(int) const;

    public:
        int getFrameCount(const MotionNode *motionPtr) const override
        {
            return getFrameGfxSeq(motionPtr->type, motionPtr->direction).count;
        }

    public:
        bool parseAction(const ActionNode &) override;

    public:
        bool motionValid(const std::unique_ptr<MotionNode> &) const override;

    public:
        virtual MonsterFrameGfxSeq getFrameGfxSeq(int, int) const;

    protected:
        std::unique_ptr<MotionNode> makeWalkMotion(int, int, int, int, int) const override;

    public:
        int  maxStep() const override;
        int currStep() const override;

    protected:
        virtual bool onActionDie      (const ActionNode &);
        virtual bool onActionStand    (const ActionNode &);
        virtual bool onActionHitted   (const ActionNode &);
        virtual bool onActionJump     (const ActionNode &);
        virtual bool onActionMove     (const ActionNode &);
        virtual bool onActionAttack   (const ActionNode &);
        virtual bool onActionSpawn    (const ActionNode &);
        virtual bool onActionTransf   (const ActionNode &);
        virtual bool onActionSpaceMove(const ActionNode &);

    public:
        ClientCreature::TargetBox getTargetBox() const override;

    protected:
        std::unique_ptr<MotionNode> makeIdleMotion() const override
        {
            return std::unique_ptr<MotionNode>(new MotionNode
            {
                .type = MOTION_MON_STAND,
                .direction = m_currMotion->direction,
                .x = m_currMotion->endX,
                .y = m_currMotion->endY,
            });
        }

    public:
        bool deadFadeOut() override;

    public:
        static ClientMonster *create(uint64_t, uint64_t, ProcessRun *, const ActionNode &); // uid, master uid, proc, action
};
