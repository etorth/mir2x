#pragma once
#include <set>
#include <deque>
#include <cstdint>
#include <cstring>
#include <optional>
#include <expected>
#include <string_view>
#include <type_traits>
#include "totype.hpp"
#include "colorf.hpp"
#include "server.hpp"
#include "sysconst.hpp"
#include "platform.hpp"
#include "battleobject.hpp"
#include "combatnode.hpp"
#include "guilddb.hpp"

class Player final: public BattleObject
{
    public:
        friend class ServerObject;
        friend class   CharObject;
        friend class BattleObject;

    protected:
        class LuaThreadRunner: public BattleObject::LuaThreadRunner
        {
            public:
                LuaThreadRunner(Player *);

            public:
                Player *getPlayer() const
                {
                    return static_cast<Player *>(getBO());
                }
        };

        struct DBRetrieveChatMessageListParams final
        {
            const uint64_t id = 0;

            const uint32_t from = 0;
            const uint32_t to   = 0;

            const uint64_t dateFrom = 0;
            const uint64_t dataTo   = 0;

            const size_t limitCount = 0;
        };

    protected:
        enum ConnStateType: int
        {
            CONNSTATE_BINDING, // spawned, hasn't bind to a channel yet
            CONNSTATE_ONLINE,  // bound to a working channel
            CONNSTATE_HOSTED,  // 离线挂机, client has left but actor stays on map, a new client can rebind it
            CONNSTATE_LOGOUT,  // logging out, actor deactivates soon
        };

    protected:
        ConnStateType m_connState = CONNSTATE_BINDING;

    protected:
        // channel id of associated working channel
        // non-zero only if m_connState is CONNSTATE_ONLINE, no network message can be posted when zero
        uint32_t m_channID = 0;

    protected:
        size_t m_exp;

    protected:
        bool m_gender;
        int  m_job;

    protected:
        std::string m_name;

    protected:
        int m_pkPoint; // never decays on its own, a redemption NPC is the only way down

    protected:
        int m_viewRange;

    private:
        // players I opened fire on, uid -> last strike time
        //
        // this has to be recorded at the moment of the strike. once the victim defends itself it
        // lands on my offender list too, so by the time it dies the offender list can no longer
        // tell who started it, and checking it there would let an aggressor launder a murder by
        // provoking the victim into hitting back first
        std::unordered_map<uint64_t, uint64_t> m_aggressionList;

    protected:
        uint32_t m_hair;
        uint32_t m_hairColor;

    private:
        int  m_horse   = HORSE_NONE; // owned horse, saved in fld_horse
        bool m_onHorse = false;      // riding m_horse, not saved, player logs in dismounted

    protected:
        size_t m_summonPending = 0; // summons spawning, not in m_slaveList yet
        std::set<uint64_t> m_slaveList;

    protected:
        uint64_t m_teamLeader = 0;
        std::vector<uint64_t> m_teamMemberList; // authoritative on team leader, copy on member
        SDTeamReq             m_teamRequirement;  // ignored if not team leader
        std::set<uint64_t>    m_teamCandidateSet; // ignored if not team leader
        bool                  m_followTeamLeader = true;

    private:
        // m_directTradePeerOffer.uid identifies the peer while the request is
        // pending and after the trade starts.
        bool m_directTradeStarted = false;
        SDDirectTradeOffer m_directTradeOffer;
        SDDirectTradeOffer m_directTradePeerOffer;

    private:
        // m_sdStall.dbid is always dbid()
        // cache of tbl_stall, reloaded after every change since a buyer can change it in database directly
        SDStall m_sdStall;

    private:
        // cache of tbl_guildmember, reloaded after every change since other players can change it in database directly
        std::optional<DBGuildMembership> m_guild;

        // what the client has been told, the database decides whether a kill is a war kill
        std::vector<SDGuildWar> m_guildWarList;

    private:
        bool m_pickUpLock = false;

    private:
        std::deque<CMAction> m_cmActionQueue; // front is the one being handled, it stays till done

        // pullbacks sent so far, every SMAction carries it, the client puts the latest it got on its CMAction
        // a CMAction with an older one was sent before the client saw the last pullback, see onCMAction()
        uint64_t m_pullbackCount = 0;

    private:
        constexpr static uint64_t m_hopSlackPercent =  50;
        constexpr static uint64_t m_hopCapPercent   = 100;
        uint64_t m_nextMoveTime = 0;

    private:
        struct LastHop
        {
            uint64_t mapUID = 0;

            int x = -1;
            int y = -1;

            int endX = -1;
            int endY = -1;

            uint64_t startTime = 0; // on the hop clock, not when the move arrived
            uint64_t time = 0;

            bool operator == (const LastHop &) const = default;
        };

        std::optional<LastHop> m_lastHop;

    private:
        // flag to show next hit is 攻杀剑术
        // by implementation client reports action to server, at the same time client present action gfx without wait server's response
        // so for some random action like 攻杀技术, server has to send enable flag to client in advance to show that ``next hit you can use 攻杀技术"
        bool m_nextStrike = false;

    private:
        SDFriendList       m_sdFriendList;
        SDItemStorage      m_sdItemStorage;
        SDPlayerConfig     m_sdPlayerConfig;
        SDLearnedMagicList m_sdLearnedMagicList;

    private:
        // from CM_CLIENTPLATFORM
        // use with SDRuntimeConfig_getUserConfig() for what the player really sees
        int m_clientPlatform = PLATFORM_NONE;

    private:
        std::unordered_map<int, std::function<void()>> m_onBeltOff;
        std::unordered_map<int, std::function<void()>> m_onWLOff;

    private:
        uint64_t m_threadKey = 1;
        std::unique_ptr<Player::LuaThreadRunner> m_luaRunner;

    private:
        std::unordered_map<int, std::vector<sol::function>> m_scriptEventTriggerList;

    public:
        Player(const SDInitPlayer &);

    public:
        ~Player() = default;

    public:
        corof::awaitable<> onActivate() override;

    protected:
        size_t exp() const
        {
            return m_exp;
        }

        size_t gold() const
        {
            return m_sdItemStorage.gold;
        }

        uint32_t level() const
        {
            return std::get<0>(SYS_LEVEL(exp()));
        }

        std::string name() const
        {
            return m_name;
        }

        int pkPoint() const
        {
            return m_pkPoint;
        }

        bool redName() const
        {
            return m_pkPoint >= SYS_PKPOINTREDNAME;
        }

        int viewRange() const override
        {
            return m_viewRange;
        }

        // fully derived from the pk point, there is nothing stored to keep in sync
        uint32_t nameColor() const
        {
            return redName() ? colorf::RED : colorf::WHITE;
        }

        int attackMode() const
        {
            const auto mode = SDRuntimeConfig_getConfig<RTCFG_ATTACKMODE>(m_sdPlayerConfig.runtimeConfig);
            if(mode >= ATKMODE_BEGIN && mode < ATKMODE_END){
                return mode;
            }
            return ATKMODE_PEACE;
        }

    public:
        int Speed(int) const override
        {
            return 5;
        }

    protected:
        corof::awaitable<> operateNet(uint8_t, const uint8_t *, size_t, uint64_t);

    protected:
        void onInViewCODisappear(uint64_t) override;
        corof::awaitable<> onActorMsg(const ActorMsgPack &) override;

    private:
        corof::awaitable<> on_AM_EXP                (const ActorMsgPack &);
        corof::awaitable<> on_AM_GRANTITEMLIST      (const ActorMsgPack &);
        corof::awaitable<> on_AM_ADDBUFF            (const ActorMsgPack &);
        corof::awaitable<> on_AM_REMOVEBUFF         (const ActorMsgPack &);
        corof::awaitable<> on_AM_MISS               (const ActorMsgPack &);
        corof::awaitable<> on_AM_HEAL               (const ActorMsgPack &);
        corof::awaitable<> on_AM_GIFT               (const ActorMsgPack &);
        corof::awaitable<> on_AM_ACTION             (const ActorMsgPack &);
        corof::awaitable<> on_AM_ATTACK             (const ActorMsgPack &);
        corof::awaitable<> on_AM_OFFLINE            (const ActorMsgPack &);
        corof::awaitable<> on_AM_CODISAPPEAR        (const ActorMsgPack &);
        corof::awaitable<> on_AM_CORECORD           (const ActorMsgPack &);
        corof::awaitable<> on_AM_MAPSWITCHTRIGGER   (const ActorMsgPack &);
        corof::awaitable<> on_AM_SENDPACKAGE        (const ActorMsgPack &);
        corof::awaitable<> on_AM_RECVPACKAGE        (const ActorMsgPack &);
        corof::awaitable<> on_AM_BADCHANNEL         (const ActorMsgPack &);
        corof::awaitable<> on_AM_NOTIFYDEAD         (const ActorMsgPack &);
        corof::awaitable<> on_AM_OBSERVE            (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYHEALTH        (const ActorMsgPack &);
        corof::awaitable<> on_AM_DEADFADEOUT        (const ActorMsgPack &);
        corof::awaitable<> on_AM_BADACTORPOD        (const ActorMsgPack &);
        corof::awaitable<> on_AM_BINDCHANNEL        (const ActorMsgPack &);
        corof::awaitable<> on_AM_REBINDCHANNEL      (const ActorMsgPack &);
        corof::awaitable<> on_AM_CHECKMASTER        (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYCORECORD      (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYLOCATION      (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYFRIENDTYPE    (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYREDNAME       (const ActorMsgPack &);
        corof::awaitable<> on_AM_REMOVEGROUNDITEM   (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYUIDBUFF       (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYCONAME        (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYPLAYERWLDESP  (const ActorMsgPack &);
        corof::awaitable<> on_AM_REMOTECALL         (const ActorMsgPack &);
        corof::awaitable<> on_AM_REQUESTJOINTEAM    (const ActorMsgPack &);
        corof::awaitable<> on_AM_JOINTEAM           (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYTEAMINFO      (const ActorMsgPack &);
        corof::awaitable<> on_AM_TRANSFERTEAMLEADER (const ActorMsgPack &);
        corof::awaitable<> on_AM_REQUESTLEAVETEAM   (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYTEAMPLAYER    (const ActorMsgPack &);
        corof::awaitable<> on_AM_QUERYTEAMMEMBERLIST(const ActorMsgPack &);
        corof::awaitable<> on_AM_TEAMUPDATE         (const ActorMsgPack &);
        corof::awaitable<> on_AM_PLAYERSAY          (const ActorMsgPack &);
        corof::awaitable<> on_AM_PLAYERBROADCAST    (const ActorMsgPack &);
        corof::awaitable<> on_AM_ACCEPTDIRECTTRADE  (const ActorMsgPack &);
        corof::awaitable<> on_AM_REJECTDIRECTTRADE  (const ActorMsgPack &);
        corof::awaitable<> on_AM_UPDATEDIRECTTRADE  (const ActorMsgPack &);
        corof::awaitable<> on_AM_COMPLETEDIRECTTRADE(const ActorMsgPack &);
        corof::awaitable<> on_AM_DIRECTTRADEERROR   (const ActorMsgPack &);
        corof::awaitable<> on_AM_CANCELDIRECTTRADE  (const ActorMsgPack &);
        corof::awaitable<> on_AM_STALLSOLD          (const ActorMsgPack &);
        corof::awaitable<> on_AM_GUILDUPDATE        (const ActorMsgPack &);
        corof::awaitable<> on_AM_GUILDCHAT          (const ActorMsgPack &);

    private:
        corof::awaitable<> net_CM_ACTION                    (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_BUY                       (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_ADDFRIEND                 (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_ACCEPTADDFRIEND           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REJECTADDFRIEND           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_BLOCKPLAYER               (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CHATMESSAGE               (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_PLAYERSAY                 (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_PLAYERBROADCAST           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CONSUMEITEM               (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_DROPITEM                  (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_MAKEITEM                  (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_NPCEVENT                  (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_PICKUP                    (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_PING                      (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYCORECORD             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYBASEMAPUID           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYGOLD                 (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYCONAME               (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYPLAYERWLDESP         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYCHATPEERLIST         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYCHATMESSAGE          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYSELLITEMLIST         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYUIDBUFF              (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTADDHEALTH          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTADDEXP             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTEQUIPBELT          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTEQUIPWEAR          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTGRABBELT           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTCONSUMEBELT        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTGRABWEAR           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTJOINTEAM           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTDIE                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTREVIVE             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTLOGOUT             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTHOSTOFFLINE        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTKILLPETS           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTLATESTCHATMESSAGE  (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYRANKING              (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CLAIMDELIVERY             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYAUCTIONITEMLIST      (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REGISTERAUCTIONITEM       (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_BUYAUCTIONITEM            (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_UNREGISTERAUCTIONITEM     (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTLEAVETEAM          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CREATETEAM                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYTEAMINFO             (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_TRANSFERTEAMLEADER        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETFOLLOWTEAMLEADER       (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETTEAMREQUIREMENT        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTMAGICDAMAGE        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTRETRIEVESECUREDITEM(uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTSPACEMOVE          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETMAGICKEY               (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETRUNTIMECONFIG          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CREATECHATGROUP           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REQUESTDIRECTTRADE        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_RESPONDDIRECTTRADE        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_UPDATEDIRECTTRADE         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_COMMITDIRECTTRADE         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CANCELDIRECTTRADE         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_ADDSTALLITEM              (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_REMOVESTALLITEM           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_STARTSTALL                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CLOSESTALL                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYSTALL                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_BUYSTALLITEM              (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYPLAYERGUILD          (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_INVITEGUILDMEMBER         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_RESPONDGUILDINVITE        (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_LEAVEGUILD                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_KICKGUILDMEMBER           (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_TRANSFERGUILDLEADER       (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_DISBANDGUILD              (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYGUILDINFO            (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETGUILDNOTICE            (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETGUILDMEMBERTITLE       (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_GUILDCHAT                 (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_CLIENTPLATFORM            (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_MOUNT                     (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_STOPSERVER                (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_QUERYSERVERSTATUS         (uint8_t, const uint8_t *, size_t, uint64_t);
        corof::awaitable<> net_CM_SETLANDISCOVERABLE        (uint8_t, const uint8_t *, size_t, uint64_t);

    protected:
        bool hasAdminAuth(std::string_view) const;
        void postServerStatus();
        void reportGold();
        void reportStand();
        void reportHealth();

        // with --trace-player-pullback, logs which check refused a move to (x, y) and what this player's list has on its grids
        // an interrupt or a grid fix checks only (x, y), see BattleObject::requestMove() and BattleObject::forceFixGridMismatch()
        void traceRefusedMove(int, int, bool, const char *) const;
        void reportNextStrike();
        corof::awaitable<> reportTeamMemberList();

    protected:
        void setTeamLeader(uint64_t);
        void reportDeadUID(uint64_t);
        void reportCO(uint64_t) override;
        void reportOffline(uint64_t, uint64_t);
        void reportCODisappear(uint64_t);
        void reportUpdateItem(const SDItem &);
        void reportRemoveItem(uint32_t, uint32_t, size_t);
        void reportSecuredItemList();

    protected:
        void reportAction(uint64_t, uint64_t, const ActionNode &, uint64_t = 0, uint8_t = 0); // uid, map uid, action, master uid, flags

    protected:
        corof::awaitable<bool> followTeamLeader();
        corof::awaitable<std::optional<SDTeamMemberList>> pullTeamMemberList();

    protected:
        void dispatchOffline();

    private:
        bool directTradeBusy() const;
        bool directTradeCoordinator() const;
        bool directTradeReady() const;
        bool directTradeConfirmed() const;
        void startDirectTrade();
        void clearDirectTrade();
        void postDirectTradeError(int);
        void applyDirectTradeResult(SDDirectTradeResult);
        void cancelDirectTrade();
        void commitDirectTrade();

    public:
        bool stallSelling() const
        {
            return m_sdStall.selling;
        }

    private:
        void loadStall();
        void reloadStall();
        void closeStall();
        void postStall();
        void postStallError(int, uint64_t = 0);
        void dispatchStallState();

    private:
        int createGuild(const std::string &, size_t, uint32_t);
        void reloadGuild();
        void postGuildInfo();
        void postGuildError(int);
        void updateGuild(const std::vector<uint32_t> &);
        void postSystemMessage(uint32_t, const std::string &);

    private:
        int declareGuildWar(const std::string &, size_t);
        void refreshGuildWarList(bool);
        void scheduleGuildWarEnd(const SDGuildWar &);
        bool atGuildWar(uint64_t) const;

    private:
        static SDPlayerGuild buildPlayerGuild(uint32_t, const std::optional<DBGuildMembership> &);

    protected:
        bool struckDamage(uint64_t, const DamageNode &) override;

    protected:
        void requestDie();
        void requestKillPets();

    protected:
        corof::awaitable<> summonSlave(uint32_t, int, int);

    protected:
        DamageNode getAttackDamage(int, int) const override;

    protected:
        bool dcValid(int, bool) override;

    protected:
        bool ActionValid(const ActionNode &);
        bool MotionValid(const ActionNode &);

    protected:
        // when the client reached (x, y) on its last hop at the hop's speed, it stopped the hop short there
        // a corner beside a diagonal path counts as the further grid it touches
        // nullopt if there's no last hop, the player isn't at its end, or (x, y) isn't on it
        std::optional<uint64_t> lastHopReachTime(int, int) const;

    protected:
        corof::awaitable<> onCMAction        (CMAction);
        corof::awaitable<> onCMActionMove    (CMAction);
        corof::awaitable<> onCMActionMine    (CMAction);
        corof::awaitable<> onCMActionStand   (CMAction);
        corof::awaitable<> onCMActionSpell   (CMAction);
        corof::awaitable<> onCMActionSpinKick(CMAction);
        corof::awaitable<> onCMActionAttack  (CMAction);
        corof::awaitable<> onCMActionPickUp  (CMAction);

    private:
        void postNetMessage(uint8_t, const void *, size_t, uint64_t = 0);
        void postTeamError(int);
        void postTeamUpdate();
        void leaveTeam();

    private:
        int teamStat() const;
        bool meetTeamRequirement(const SDTeamReq &) const;
        corof::awaitable<int> addTeamMember(uint64_t);

    private:
        void postNetMessage(uint8_t headCode , uint64_t respID = 0)
        {
            postNetMessage(headCode, nullptr, 0, respID);
        }

        void postNetMessage(uint8_t headCode, const std::string &buf, uint64_t respID = 0)
        {
            postNetMessage(headCode, buf.data(), buf.length(), respID);
        }

        void postNetMessage(uint8_t headCode, const std::u8string &buf, uint64_t respID = 0)
        {
            postNetMessage(headCode, buf.data(), buf.length(), respID);
        }

        template<typename T> void postNetMessage(uint8_t headCode, const T &t, uint64_t respID = 0)
        {
            static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
            postNetMessage(headCode, &t, sizeof(t), respID);
        }

    protected:
        void onDie() override;

    protected:
        void onRevive();
        corof::awaitable<bool> requestRevive(uint64_t, int, int);

    protected:
        corof::awaitable<> onStopPhase(const ActorMsgPack &) override;

    protected:
        void logout(bool = true); // false: soft logout, keep channel and return to character selection
        void hostOffline();       // 离线挂机, client returns to character selection and actor stays on map

        bool onHorse() const
        {
            return m_onHorse;
        }

        uint8_t ridingHorse() const
        {
            if(m_onHorse){
                return to_u8(m_horse);
            }
            return HORSE_NONE;
        }

    private:
        void setHorse(int);
        void setOnHorse(bool);
        void dispatchHorseState();
        void postMountError(int);

    protected:
        int maxStep() const override
        {
            if(onHorse()){
                return 3;
            }
            else{
                return 2;
            }
        }

    protected:
        void gainExp(size_t);

    protected:
        bool CanPickUp(uint32_t, uint32_t);

    private:
        luaf::luaVar                  dbGetVar   (const std::string &);
        void                          dbSetVar   (const std::string &, luaf::luaVar);
        std::pair<bool, luaf::luaVar> dbHasVar   (const std::string &);
        void                          dbRemoveVar(const std::string &);

    private:
        void dbUpdateExp();
        void dbUpdatePKPoint();
        void dbUpdateViewRange();
        void dbUpdateHorse();
        void dbUpdateHealth();
        void dbUpdateMapGLoc();

    private:
        void dbLoadFriendList();

    private:
        std::expected<std::vector<SDItem>, int> dbClaimDelivery(const std::string &);

    private:
        void dbSecureItem(uint32_t, uint32_t);
        SDItem dbRetrieveSecuredItem(uint32_t, uint32_t);
        std::vector<SDItem> dbLoadSecuredItemList() const;

    private:
        void dbLoadBelt();
        void dbUpdateBeltItem(size_t, const SDItem &);
        void dbRemoveBeltItem(size_t);

    private:
        void dbLoadWear();
        void dbUpdateWearItem(int, const SDItem &);
        void dbRemoveWearItem(int);

    private:
        void dbLoadPlayerConfig();

    private:
        void dbLoadLearnedMagic();
        void dbUpdateMagicKey(uint32_t, char);

    private:
        void dbUpdateRuntimeConfig();

    private:
        void dbLearnMagic(uint32_t);
        void dbAddMagicExp(uint32_t, size_t);

    private:
        static bool dbHasPlayer(uint32_t);
        static SDRuntimeConfig dbGetRuntimeConfig(uint32_t);

    private:
        static bool dbIsFriend(uint32_t, uint32_t);
        static bool dbIsBlocked(uint32_t, uint32_t);

    private:
        static std::string dbGetPlayerName(uint32_t);

    private:
        static int dbAddFriend(uint32_t, uint32_t);
        static int dbBlockPlayer(uint32_t, uint32_t);

    protected:
        corof::awaitable<int> checkFriend(uint64_t) override;

    private:
        void postExp();

    private:
        void postOnlineOK();
        void postRebindOK();
        void setupWearBuff();

    private:
        bool hasInventoryItem(uint32_t, uint32_t, size_t) const;
        const SDItem &addInventoryItem(SDItem, bool);

    private:
        size_t removeInventoryItem(const SDItem &);
        size_t removeInventoryItem(uint32_t, uint32_t);
        size_t removeInventoryItem(uint32_t, uint32_t, size_t);

    private:
        const SDItem *findInventoryItem(uint32_t, uint32_t) const;
        /* */ SDItem *findInventoryItem(uint32_t, uint32_t);

    private:
        void secureItem(uint32_t, uint32_t);
        void removeSecuredItem(uint32_t, uint32_t);

    private:
        bool damageWearItem(int, int);
        void damageDefendWearItem();
        bool repairInventoryItem(uint32_t, uint32_t, bool);

    private:

        corof::awaitable<bool> canDamageTarget(uint64_t);


        void markAggression(uint64_t);
        bool hasAggression(uint64_t) const;

        void addPKPoint(int);
        void setViewRange(int);
        void reportName();

    private:
        void setGold(size_t);
        bool addGold(size_t); // false and no change if it exceeds SYS_MAXGOLD

    protected:
        bool updateHealth_virtualFuncWithDefArgs() override;
        bool    setHealth_virtualFuncWithDefArgs() override;

    public:
        uint32_t dbid() const
        {
            return uidf::getPlayerDBID(UID());
        }

        SDChatPeerID cpid() const
        {
            return SDChatPeerID(CPR_PLAYER, dbid());
        }

        bool gender() const
        {
            return m_gender;
        }

        int job() const
        {
            return m_job;
        }

    private:
        void setWLItem(int, SDItem);

    private:
        SDItem createItem(uint32_t);

    private:
        bool canWear(uint32_t, int) const;

    private:
        static std::vector<std::string> parseRemoteCall(const char *);

    private:
        template<typename... Args> void dispatchNetPackage(bool sendSelf, uint8_t type, Args && ... args)
        {
            if(sendSelf){
                postNetMessage(type, std::forward<Args>(args)...);
            }
            dispatchObserverNetPackage(type, std::forward<Args>(args)...);
        }

    public:
        void afterChangeGLoc();

    public:
        int maxHP() const;
        int maxMP() const;

    protected:
        void addWLOffTrigger(int wltype, std::function<void()> trigger)
        {
            fflassert(wltype >= WLG_BEGIN, wltype);
            fflassert(wltype <  WLG_END  , wltype);

            fflassert(trigger);
            auto lastTrigger = std::move(m_onWLOff[wltype]);

            m_onWLOff[wltype] = [lastTrigger = std::move(lastTrigger), currTrigger = std::move(trigger)]()
            {
                if(lastTrigger){
                    lastTrigger();
                }

                if(currTrigger){
                    currTrigger();
                }
            };
        }

        void triggerWLOff(int wltype)
        {
            if(auto cbp = m_onWLOff.find(wltype); cbp != m_onWLOff.end()){
                if(auto trigger = std::move(m_onWLOff.extract(cbp).mapped()); trigger){
                    trigger();
                }
            }
        }

    protected:
        const SDChatPeer *findFriendChatPeer(const SDChatPeerID &sdCPID) const
        {
            const auto fnOp = [&sdCPID](const SDChatPeer &peer)
            {
                return peer.cpid() == sdCPID;
            };

            if(auto p = std::find_if(m_sdFriendList.begin(), m_sdFriendList.end(), fnOp); p != m_sdFriendList.end()){
                return std::addressof(*p);
            }

            return nullptr;
        }

    protected:
        void resumeCORunner(uint64_t);

    protected:
        bool consumeBook(uint32_t);
        bool consumePotion(uint32_t);

    private:
        std::string sendDelivery(std::vector<SDItem>);
        std::optional<int> claimDelivery(const std::string &);
};
