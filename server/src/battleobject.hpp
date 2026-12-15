#pragma once
#include <map>
#include <vector>
#include <memory>
#include <tuple>
#include <optional>
#include <unordered_map>
#include "pathf.hpp"
#include "stdf.hpp"
#include "inplacevector.hpp"
#include "serdesmsg.hpp"
#include "charobject.hpp"
#include "damagenode.hpp"
#include "actionnode.hpp"
#include "protocoldef.hpp"
#include "buffacttrigger.hpp"
#include "buff.hpp"
#include "bufflist.hpp"

class BattleObject: public CharObject
{
    public:
        friend class CharObject;
        friend class BuffList;
        friend class BaseBuff;
        friend class BaseBuffAct;
        friend class BaseBuffActAura;
        friend class BaseBuffActTrigger;
        friend class BaseBuffActAttributeModifier;
        template<uint32_t> friend class BuffActTrigger;

    protected:
        class LuaThreadRunner: public CharObject::LuaThreadRunner
        {
            public:
                LuaThreadRunner(BattleObject *);

            public:
                BattleObject *getBO() const
                {
                    return static_cast<BattleObject *>(getCO());
                }
        };

    protected:
        class BOPathFinder final: public pathf::AStarPathFinder
        {
            private:
                friend class BattleObject;

            private:
                const BattleObject *m_BO;

            private:
                const int m_checkCO;

            private:
                mutable std::map<uint32_t, int> m_cache;

            public:
                /* ctor */  BOPathFinder(const BattleObject *, int);
                /* dtor */ ~BOPathFinder() = default;

            private:
                int getGrid(int, int) const;
        };

    protected:
        enum SpeedType: int
        {
            SPEED_NONE = 0,
            SPEED_MOVE,
            SPEED_ATTACK,
        };

    protected:
        struct Offender
        {
            uint64_t uid = 0;
            uint64_t damage = 0;
            uint64_t activeTime = 0;
        };

    protected:
        SDHealth m_sdHealth;
        SDBuffedAbility m_sdBuffedAbility;

    protected:
        BuffList m_buffList;

    protected:
        bool m_moveLock = false;
        bool m_attackLock = false;

    protected:
        int m_lastAction = ACTION_NONE;
        std::array<uint32_t, ACTION_END> m_lastActionTime;

    protected:
        std::vector<Offender> m_offenderList;

    protected:
        SDSafeZone m_safeZone; // copy of all safe zones of current map merged

    public:
        BattleObject(
                uint64_t, // uid
                uint64_t, // server map uid
                int,      // map x
                int,      // map y
                int);     // direction

    public:
        ~BattleObject() = default;

    public:
        void beforeActivate() override;

    protected:
        void reportCO(uint64_t) override = 0;

    protected:
        virtual bool goDie();
        virtual void onDie() = 0;

    protected:
        virtual void goGhost();

    protected:
        void dispatchHealth();
        void dispatchHealth(uint64_t);
        void dispatchAttackDamage(uint64_t, int, int);

    protected:
        virtual std::optional<std::tuple<int, int, int>> oneStepReach(int, int) const;

    protected:
        virtual int Speed(int) const;

    protected:
        corof::awaitable<bool> requestJump(
                int,            // x
                int,            // y
                int);           // direction

    protected:
        corof::awaitable<bool> requestMove(
                int,            // x
                int,            // y
                int,            // speed
                bool,           // allowHalfMove
                bool,           // removeMonster: force monster on (x, y) go to somewhere else to make room
                std::optional<std::tuple<int, int>> = std::nullopt); // interrupt: grid a player interrupted its last hop at, caller checks it
                                                                     // (x, y) can be any grid, only it is checked, broadcast as a move from the interrupt grid with AMAction::interrupt

        // not a move: the server's grid is behind its client's, it takes (x, y) where the client already has it
        // e.g. a player stopped its last hop short at (x, y), or its client is one hop off
        // only its own list checks (x, y), the map takes it without a check, nothing is broadcast
        // the caller broadcasts what it does there, observers who can't see (x, y) lose sight of it
        corof::awaitable<bool> forceFixGridMismatch(
                int,            // x
                int,            // y
                int);           // mask: MOVEALLOW_XXX

    protected:
        corof::awaitable<bool> requestSpaceMove(
                int,            // x
                int,            // y
                bool,           // strictMove
                bool = false);  // reviveMode

    protected:
        corof::awaitable<bool> requestMapSwitch(
                uint64_t,       // mapUID
                int,            // x
                int,            // y
                bool,           // strictMove
                bool = false);  // reviveMode

    protected:
        virtual bool canAct()        const;
        virtual bool canMove(bool)   const;
        virtual bool canAttack(bool) const;

    protected:
        void setLastAction(int);

    protected:
        virtual bool dcValid(int, bool) = 0;

    protected:
        virtual DamageNode getAttackDamage(int, int) const = 0;

    protected:
        virtual bool struckDamage(uint64_t, const DamageNode &) = 0;

    protected:
        corof::awaitable<uint64_t> addMonster(uint32_t, int, int, bool);

    protected:
        virtual int maxStep() const
        {
            return 1;
        }

        virtual int moveSpeed()
        {
            return SYS_DEFSPEED;
        }

    protected:
        // estimate how many hops we need
        // this function checks map but can't check CO
        // if we found one-hop distance we need send move request to servermap
        // return:
        //          -1: invalid
        //           0: no move needed
        //           1: one-hop can reach
        //           2: more than one-hop can reach
        int estimateHop(int, int);

        // the grids a run passes from (X(), Y()) to (x, y) are free, always true for a one-grid hop
        // (x, y) itself isn't checked
        bool hopPathFree(int, int) const;

    protected:
        int attackSpeed() const
        {
            return SYS_DEFSPEED;
        }

        int MagicSpeed() const
        {
            return SYS_DEFSPEED;
        }

    protected:
        std::array <pathf::PathNode, 3>   getChaseGrid(int, int, int) const;
        std::vector<pathf::PathNode> getValidChaseGrid(int, int, int) const;

    protected:
        void getValidChaseGrid(int, int, int, stdf::inplace_vector<pathf::PathNode, 3> &) const;

    protected:
        int checkPathGrid(int, int) const;      // a player isn't blocked by a CO that just entered, see MOVEALLOW_GRACE
        int checkPathGrid(int, int, int) const; // last: MOVEALLOW_XXX, which COs don't block
        std::optional<double> oneStepCost(const BattleObject::BOPathFinder *, int, int, int, int, int, int) const;

    protected:
        virtual corof::awaitable<int> checkFriend(uint64_t) = 0;

    protected:
        corof::awaitable<std::optional<SDHealth>> queryHealth(uint64_t);

    protected:
        corof::awaitable<uint64_t> queryFinalMaster(uint64_t);
        corof::awaitable<uint64_t> queryPlayerController(uint64_t);
        corof::awaitable<bool> queryRedName(uint64_t);

    protected:
        bool isOffender(uint64_t) const;
        void removeOffender(uint64_t);
        void addOffenderDamage(uint64_t, int);

    protected:
        bool isSafeGrid(int x, int y) const
        {
            return m_safeZone.contains(x, y);
        }

        bool inSafeZone() const
        {
            return isSafeGrid(X(), Y());
        }

        // receiver side of Player::canDamageTarget()'s safe zone rule, only stops PK
        // fire wall, fixed location strikes and pets deliver damage without going through it
        //
        // args are the attacker UID and AMAttack::X/Y, which is the attacker location for a direct hit,
        // or the struck grid for damage delivered by the map
        corof::awaitable<bool> safeZoneBlocksAttack(uint64_t, int, int);

    protected:
        void removeBuff(uint64_t, bool);
        void removeFromBuff(uint64_t, uint64_t, bool);

    private:
        void expireBuffAct(const std::pair<uint64_t, size_t> &);

    private:
        void clearDeadBuffLater();

    protected:
        BaseBuff *addBuff(uint64_t, uint64_t, uint32_t);

    protected:
        void sendBuff(uint64_t, uint64_t, uint32_t);

    protected:
        void dispatchBuffIDList();

    protected:
#define updateHealth_virtualFuncWithDefArgs() updateHealth(int = 0, int = 0, int = 0, int = 0)
#define    setHealth_virtualFuncWithDefArgs()    setHealth(std::optional<int> = std::nullopt, std::optional<int> = std::nullopt, std::optional<int> = std::nullopt, std::optional<int> = std::nullopt)

        virtual bool updateHealth_virtualFuncWithDefArgs();
        virtual bool    setHealth_virtualFuncWithDefArgs();

    protected:
        virtual std::pair<int, SDTaggedValMap &> updateBuffedAbility(
                uint32_t,   // buffActID
                int,        // percentage
                int);       // value
    public:
        const auto &getHealth() const
        {
            return m_sdHealth;
        }

    protected:
        void notifyDead(uint64_t);
};
