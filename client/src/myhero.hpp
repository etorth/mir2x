#pragma once
#include <tuple>
#include <optional>
#include <functional>
#include "hero.hpp"
#include "mathf.hpp"
#include "invpack.hpp"
#include "combatnode.hpp"
#include "actionnode.hpp"

class MyHero: public Hero
{
    private:
        size_t m_exp = 0;
        int m_viewRange = SYS_PLY_VIEWR;

    private:
        std::unordered_map<uint32_t, uint64_t> m_lastCastTime;

    private:
        SDBelt m_sdBelt;
        InvPack m_invPack;

    private:
        SDStall m_stall;

    private:
        // complete actions only, each with its start grid
        std::deque<ActionNode> m_actionQueue;

        // pending interrupt, see emplaceInterrupt()
        // builds the action from x, y where the hero stops, unknown till the next frame tick
        // empty if none, never pending together with a queued action
        std::function<ActionNode(int, int)> m_interruptReq;

    private:
        // last move reported, only its hop can be interrupted, the server is at its end
        std::optional<std::tuple<int, int, int, int>> m_reportedHop;

    private:
        // the latest SMAction::pbc, sent with every action
        // the server drops an action with an older one, it was sent before the client saw the pullback
        uint64_t m_pullbackCount = 0;

    private:
        bool m_nextStrike = false;

    public:
        MyHero(uint64_t, bool, int, ProcessRun *, const ActionNode &);

    public:
        ~MyHero() = default;

    public:
        void setViewRange(int range)
        {
            fflassert(range >= 1 && range <= SYS_MAX_VIEWR, range);
            m_viewRange = range;
        }

        bool inViewRange(int x, int y) const
        {
            // server tracks my location by accepted actions
            // it can be either start or end of current motion, check all of them
            //
            // otherwise a CO reported at view edge can be rejected or erased by client
            // and server never reports it again since it's already in view on server side, until it moves

            const auto fnInView = [x, y, this](int heroX, int heroY)
            {
                return mathf::LDistance2<int>(heroX, heroY, x, y) <= (m_viewRange - 1) * (m_viewRange - 1);
            };

            return fnInView(this->x(), this->y())
                || fnInView(currMotion()->x, currMotion()->y)
                || fnInView(currMotion()->endX, currMotion()->endY);
        }

        bool inViewRange(const ClientCreature *creature) const
        {
            fflassert(creature);
            const auto [x, y] = creature->location();
            return inViewRange(x, y) || inViewRange(creature->currMotion()->endX, creature->currMotion()->endY);
        }

    public:
        // decompose (srcLoc->dstLoc) => (srcLoc->decompLoc->dstLoc)
        // this function is used for parsing ACTION_MOVE and ACTION_ATTACK
        // return true if under setting (bCheckGround, bCheckCreature, bCheckMove) we get
        // 0. srcLoc->dstLoc is possible
        // 1. decompLoc != srcLoc
        // 2. srcLoc->decompLoc is one-hop reachable

        // notice:
        // 1. we could have decompLoc == dstLoc
        //    which means provided srcLoc->dstLoc is unit motion
        // 2.

        // parameter: bCheckGround    : see ClientPathFinder
        //          : bCheckCreature  : see ClientPathFinder
        //          : bCheckMove      : true  : srcLoc->decompLoc is valid and non-occupied
        //                            : false : not guaranteed
        bool decompMove(bool,   // bCheckGround
                int,            // nCheckCreature
                bool,           // bCheckMove
                int, int,       // srcLoc
                int, int,       // dstLoc
                int *, int *);  // decompLoc

    public:
        bool moveNextMotion() override;
        bool queueActionOnIdle() override;

    protected:
        bool decompActionMove(bool);
        bool decompActionMine();
        bool decompActionSpell();
        bool decompActionAttack();
        bool decompActionPickUp();

    public:
        // interrupt: the front action is the first one after an interrupt, see reportAction()
        bool parseActionQueue(bool = false);

        // the server corrected my hero: drops the queued actions and the pending interrupt
        // and the hop playing may not be the server's last hop any more, e.g. a rejected hop rushed to its end
        void clearActionQueue();

    public:
        size_t getExp() const
        {
            return m_exp;
        }

        void setExp(size_t exp)
        {
            m_exp = exp;
        }

        size_t getGold() const
        {
            return m_invPack.getGold();
        }

        void setGold(size_t gold)
        {
            return m_invPack.setGold(gold);
        }

    public:
        const SDStall &getStall() const
        {
            return m_stall;
        }

        void setStall(SDStall stall)
        {
            m_stall = std::move(stall);
            setStallSelling(m_stall.selling);
            setStallName(m_stall.selling ? m_stall.name : std::string{});
        }

    public:
        uint32_t getLevel() const
        {
            return std::get<0>(SYS_LEVEL(getExp()));
        }

        double getLevelRatio() const
        {
            const auto level = SYS_LEVEL(getExp());
            return to_df(std::get<1>(level)) / std::get<2>(level);
        }

    public:
        double getInventoryRatio() const
        {
            return mathf::bound<double>(to_df(getInvPack().getWeight()) / getCombatNode().load.inventory, 0.0, 1.0);
        }

    public:
        CombatNode getCombatNode() const
        {
            return ::getCombatNode(m_sdWLDesp.wear, {}, job(), getLevel());
        }

    public:
        /* */ SDBelt &getBelt()       { return m_sdBelt; }
        const SDBelt &getBelt() const { return m_sdBelt; }

        /* */ InvPack &getInvPack()       { return m_invPack; }
        const InvPack &getInvPack() const { return m_invPack; }

        /* */ SDItem &getBelt(size_t i)       { return m_sdBelt.list.at(i); }
        const SDItem &getBelt(size_t i) const { return m_sdBelt.list.at(i); }

    public:
        bool stayIdle() const override
        {
            return Hero::stayIdle() && m_actionQueue.empty() && !m_interruptReq;
        }

        // x, y and direction where an action queued now starts: after the current motion and the forced ones
        // e.g. the walk back to where the server has the player after a pullback, input doesn't drop it
        std::tuple<int, int, int> actionStartGLoc() const
        {
            return motionEndGLoc().at(1);
        }

    public:
        // right-click move
        // on its own hop it turns like hold-move if the way goes a different direction, or stops on the grid clicked
        void moveTo(int, int);

    public:
        bool queueInterrupt() override;

    private:
        // the current motion is a hop it reported itself, the server's last hop with the player at its end, it can be moved back along it
        // a hop the server made it play, e.g. the walk back after a pullback, isn't the server's last hop
        bool canInterruptHop() const;

        // its own hop can stop at (x, y) to stand or spell there, no other creature's move ends there
        // the server moves the player back there from the hop end, the hop end is always fine
        // a walk after the interrupt doesn't stop there, only its end has to be free
        bool canStopAt(int, int) const;

        // stops the current motion for the pending interrupt and queues its action from where the hero stops
        // true if it stopped its own hop short of the end, see CMAction::interrupt
        bool applyInterrupt();

    public:
        // queues a complete action to follow the current motion, drops a pending interrupt
        bool emplaceAction(const ActionNode &);

        // the action stops the current motion at the next frame tick instead of following it
        // built then from x, y where the hero stops, drops the queued actions
        // only queues, update() switches to it, see Hero::queueInterrupt()
        bool emplaceInterrupt(std::function<ActionNode(int, int)>);

    public:
        // interrupt: x/y is where it stopped its last hop short, see CMAction::interrupt
        void reportAction(bool, const ActionNode &);

        void setPullbackCount(uint64_t pullbackCount)
        {
            m_pullbackCount = pullbackCount;
        }

    public:
        void pullGold();

    public:
        void flushForcedMotion() override;

    public:
        void setBelt(SDBelt);
        void setBelt(int, SDItem, bool playSound = true);

    public:
        bool canWear(uint32_t, int) const;

    public:
        void setMagicCastTime(uint32_t);
        int getMagicCoolDownAngle(uint32_t) const;

    public:
        bool getNextStrike() const
        {
            return m_nextStrike;
        }

        void setNextStrike(bool nextStrike)
        {
            m_nextStrike = nextStrike;
        }

    public:
        bool hasTeam() const override;
};
