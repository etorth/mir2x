#pragma once
#include <cstdint>
#include "staticbuffer.hpp"
#include "actionnode.hpp"
#include "damagenode.hpp"
#include "actordatapackage.hpp"

enum ActorMsgPackType: int
{
    AM_NONE = 0,

    AM_SYS_BEGIN     = 1,
    AM_SYS_PEERINDEX = 1,
    AM_SYS_LAUNCH,
    AM_SYS_LAUNCHED,
    AM_SYS_SLAVEPEERPORT,
    AM_SYS_SLAVEPEERLIST,
    AM_SYS_END,

    AM_BEGIN = AM_SYS_END,
    AM_OK    = AM_BEGIN,
    AM_ERROR,
    AM_TRUE,
    AM_FALSE,
    AM_BADACTORPOD,
    AM_BADCHANNEL,
    AM_SDBUFFER,
    AM_REMOTECALL,
    AM_UID,
    AM_UIDLIST,
    AM_TIMEOUT,
    AM_CANCEL,
    AM_PING,
    AM_ACTIVATE,
    AM_WAITACTIVATED,
    AM_WAITACTIVATEDOK,
    AM_FIXGRIDMISMATCH,
    AM_TRYJUMP,
    AM_ALLOWJUMP,
    AM_REJECTJUMP,
    AM_JUMPOK,
    AM_JUMPERROR,
    AM_TRYMOVE,         // step-1. CO -> ServerMap  : co requests move
    AM_ALLOWMOVE,       // step-2. Server -> CO     : server map allows  to move
    AM_REJECTMOVE,      // step-2. Server -> CO     : server map refuses to move
    AM_MOVEOK,          // step-3. CO -> ServerMap  : co confirms to take the move permission
    AM_MOVEERROR,       // step-3. CO -> ServerMap  : co rejects  to take the move permission
    AM_TRYSPACEMOVE,
    AM_ALLOWSPACEMOVE,
    AM_REJECTSPACEMOVE,
    AM_SPACEMOVEOK,
    AM_SPACEMOVEERROR,
    AM_TRYLEAVE,        // step-1. CO -> ServerMap  : co requests to leave
    AM_ALLOWLEAVE,      // step-2. ServerMap -> CO  : server map permits to leave
    AM_REJECTLEAVE,     // step-2. ServerMap -> CO  : server map refuses to leave
    AM_LEAVEOK,         // step-3. CO -> ServerMap  : CO confirms to take the leave permission, leave has been done in CO
    AM_LEAVEERROR,      // step-3. CO -> ServerMap  : Co rejects  to take the leave permission
    AM_FINISHLEAVE,     // step-4. ServerMap -> CO  : server map has finished the leave, leave-event broadcasted, CO can broadcast for new location
    AM_LOGINOK,
    AM_SENDPACKAGE,
    AM_RECVPACKAGE,
    AM_ADDCO,
    AM_ADDMAP,
    AM_ADDMAPOK,
    AM_BINDCHANNEL,
    AM_REBINDCHANNEL,
    AM_ACTION,
    AM_QUERYMAPLIST,
    AM_MAPLIST,
    AM_MAPSWITCHTRIGGER,
    AM_TRYMAPSWITCH,
    AM_ALLOWMAPSWITCH,
    AM_REJECTMAPSWITCH,
    AM_MAPSWITCHOK,
    AM_MAPSWITCHERROR,

    // load/close maps
    // shared by service core and peer core
    AM_LOADMAP,
    AM_LOADMAPOK,
    AM_CLOSEMAP,
    AM_CLOSEMAPOK,
    AM_CLOSEMAPERROR,

    AM_FORCEOFF,
    AM_FORCEDIE,
    AM_SETDROPONDIE,
    AM_QUERYLOCATION,
    AM_QUERYSELLITEMLIST,
    AM_LOCATION,
    AM_PATHFIND,
    AM_PATHFINDOK,
    AM_ATTACK,
    AM_OBSERVERNETPACKAGE,
    AM_DEADFADEOUT,
    AM_QUERYUIDBUFF,
    AM_QUERYCORECORD,
    AM_QUERYCOCOUNT,
    AM_QUERYCONAME,
    AM_QUERYPLAYERWLDESP,
    AM_COCOUNT,
    AM_PEERCONFIG,
    AM_ADDBUFF,
    AM_REMOVEBUFF,
    AM_QUERYDEAD,
    AM_EXP,
    AM_MISS,
    AM_HEAL,
    AM_QUERYHEALTH,
    AM_HEALTH,
    AM_DROPITEMLIST,
    AM_GRANTITEMLIST,
    AM_SHOWDROPITEM,
    AM_NOTIFYDEAD,
    AM_OFFLINE,
    AM_CODISAPPEAR,
    AM_COHIDDEN,
    AM_PICKUP,
    AM_PICKUPITEMLIST,
    AM_REMOVEGROUNDITEM,
    AM_CORECORD,
    AM_OBSERVE,
    AM_QUERYOBSERVED,
    AM_VIEWRANGE,
    AM_QUERYGROUNDLIST,
    AM_SAFEZONELIST,
    AM_CHECKMASTER,
    AM_CHECKMASTEROK,
    AM_QUERYMASTER,
    AM_QUERYFINALMASTER,
    AM_QUERYFRIENDTYPE,
    AM_FRIENDTYPE,
    AM_CASTFIREWALL,
    AM_STRIKEFIXEDLOCDAMAGE,
    AM_QUERYREDNAME,
    AM_QUERYNAMECOLOR,
    AM_NAMECOLOR,
    AM_MASTERKILL,
    AM_MASTERHITTED,
    AM_NPCEVENT,
    AM_BUY,
    AM_BUYCOST,
    AM_BUYERROR,
    AM_MODIFYQUESTTRIGGERTYPE,
    AM_QUERYQUESTUID,
    AM_QUERYQUESTUIDLIST,
    AM_QUERYQUESTTRIGGERLIST,
    AM_QUERYTEAMMEMBERLIST,
    AM_QUERYTEAMPLAYER,
    AM_TEAMPLAYER,
    AM_TEAMUPDATE,
    AM_TEAMMEMBERLIST,
    AM_SENDNOTIFY,
    AM_REGISTERQUEST,
    AM_REQUESTJOINTEAM,
    AM_REQUESTLEAVETEAM,
    AM_JOINTEAM,
    AM_TEAMERROR,
    AM_QUERYTEAMINFO,
    AM_TEAMINFO,
    AM_TRANSFERTEAMLEADER,
    AM_PLAYERSAY,
    AM_PLAYERBROADCAST,
    AM_PLAYERLOGOUT,
    AM_PLAYERHOSTED,
    AM_ACCEPTDIRECTTRADE,
    AM_REJECTDIRECTTRADE,
    AM_STARTDIRECTTRADE,
    AM_UPDATEDIRECTTRADE,
    AM_COMPLETEDIRECTTRADE,
    AM_DIRECTTRADEERROR,
    AM_CANCELDIRECTTRADE,
    AM_STALLSOLD,
    AM_GUILDUPDATE,
    AM_GUILDCHAT,
    AM_STOPSERVER,
    AM_STOPPHASE,
    AM_STOPPHASECOUNT,
    AM_END,
};

inline const char *mpkName(int type)
{
#define _add_mpk_type_case(t) case t: return #t;
    switch(type){
        _add_mpk_type_case(AM_NONE)
        _add_mpk_type_case(AM_SYS_PEERINDEX)
        _add_mpk_type_case(AM_SYS_LAUNCH)
        _add_mpk_type_case(AM_SYS_LAUNCHED)
        _add_mpk_type_case(AM_SYS_SLAVEPEERPORT)
        _add_mpk_type_case(AM_SYS_SLAVEPEERLIST)
        _add_mpk_type_case(AM_OK)
        _add_mpk_type_case(AM_ERROR)
        _add_mpk_type_case(AM_TRUE)
        _add_mpk_type_case(AM_FALSE)
        _add_mpk_type_case(AM_BADACTORPOD)
        _add_mpk_type_case(AM_BADCHANNEL)
        _add_mpk_type_case(AM_SDBUFFER)
        _add_mpk_type_case(AM_REMOTECALL)
        _add_mpk_type_case(AM_UID)
        _add_mpk_type_case(AM_UIDLIST)
        _add_mpk_type_case(AM_TIMEOUT)
        _add_mpk_type_case(AM_CANCEL)
        _add_mpk_type_case(AM_PING)
        _add_mpk_type_case(AM_ACTIVATE)
        _add_mpk_type_case(AM_WAITACTIVATED)
        _add_mpk_type_case(AM_WAITACTIVATEDOK)
        _add_mpk_type_case(AM_FIXGRIDMISMATCH)
        _add_mpk_type_case(AM_TRYJUMP)
        _add_mpk_type_case(AM_ALLOWJUMP)
        _add_mpk_type_case(AM_REJECTJUMP)
        _add_mpk_type_case(AM_JUMPOK)
        _add_mpk_type_case(AM_JUMPERROR)
        _add_mpk_type_case(AM_TRYMOVE)
        _add_mpk_type_case(AM_ALLOWMOVE)
        _add_mpk_type_case(AM_REJECTMOVE)
        _add_mpk_type_case(AM_MOVEOK)
        _add_mpk_type_case(AM_MOVEERROR)
        _add_mpk_type_case(AM_TRYSPACEMOVE)
        _add_mpk_type_case(AM_ALLOWSPACEMOVE)
        _add_mpk_type_case(AM_REJECTSPACEMOVE)
        _add_mpk_type_case(AM_SPACEMOVEOK)
        _add_mpk_type_case(AM_SPACEMOVEERROR)
        _add_mpk_type_case(AM_TRYLEAVE)
        _add_mpk_type_case(AM_ALLOWLEAVE)
        _add_mpk_type_case(AM_REJECTLEAVE)
        _add_mpk_type_case(AM_LEAVEOK)
        _add_mpk_type_case(AM_LEAVEERROR)
        _add_mpk_type_case(AM_FINISHLEAVE)
        _add_mpk_type_case(AM_LOGINOK)
        _add_mpk_type_case(AM_SENDPACKAGE)
        _add_mpk_type_case(AM_RECVPACKAGE)
        _add_mpk_type_case(AM_ADDCO)
        _add_mpk_type_case(AM_ADDMAP)
        _add_mpk_type_case(AM_ADDMAPOK)
        _add_mpk_type_case(AM_BINDCHANNEL)
        _add_mpk_type_case(AM_REBINDCHANNEL)
        _add_mpk_type_case(AM_ACTION)
        _add_mpk_type_case(AM_QUERYMAPLIST)
        _add_mpk_type_case(AM_MAPLIST)
        _add_mpk_type_case(AM_MAPSWITCHTRIGGER)
        _add_mpk_type_case(AM_TRYMAPSWITCH)
        _add_mpk_type_case(AM_ALLOWMAPSWITCH)
        _add_mpk_type_case(AM_REJECTMAPSWITCH)
        _add_mpk_type_case(AM_MAPSWITCHOK)
        _add_mpk_type_case(AM_MAPSWITCHERROR)
        _add_mpk_type_case(AM_LOADMAP)
        _add_mpk_type_case(AM_LOADMAPOK)
        _add_mpk_type_case(AM_CLOSEMAP)
        _add_mpk_type_case(AM_CLOSEMAPOK)
        _add_mpk_type_case(AM_CLOSEMAPERROR)
        _add_mpk_type_case(AM_FORCEOFF)
        _add_mpk_type_case(AM_FORCEDIE)
        _add_mpk_type_case(AM_SETDROPONDIE)
        _add_mpk_type_case(AM_QUERYLOCATION)
        _add_mpk_type_case(AM_QUERYSELLITEMLIST)
        _add_mpk_type_case(AM_LOCATION)
        _add_mpk_type_case(AM_PATHFIND)
        _add_mpk_type_case(AM_PATHFINDOK)
        _add_mpk_type_case(AM_ATTACK)
        _add_mpk_type_case(AM_OBSERVERNETPACKAGE)
        _add_mpk_type_case(AM_DEADFADEOUT)
        _add_mpk_type_case(AM_QUERYUIDBUFF)
        _add_mpk_type_case(AM_QUERYCORECORD)
        _add_mpk_type_case(AM_QUERYCOCOUNT)
        _add_mpk_type_case(AM_QUERYCONAME)
        _add_mpk_type_case(AM_QUERYPLAYERWLDESP)
        _add_mpk_type_case(AM_COCOUNT)
        _add_mpk_type_case(AM_PEERCONFIG)
        _add_mpk_type_case(AM_ADDBUFF)
        _add_mpk_type_case(AM_REMOVEBUFF)
        _add_mpk_type_case(AM_QUERYDEAD)
        _add_mpk_type_case(AM_EXP)
        _add_mpk_type_case(AM_MISS)
        _add_mpk_type_case(AM_HEAL)
        _add_mpk_type_case(AM_QUERYHEALTH)
        _add_mpk_type_case(AM_HEALTH)
        _add_mpk_type_case(AM_DROPITEMLIST)
        _add_mpk_type_case(AM_GRANTITEMLIST)
        _add_mpk_type_case(AM_SHOWDROPITEM)
        _add_mpk_type_case(AM_NOTIFYDEAD)
        _add_mpk_type_case(AM_OFFLINE)
        _add_mpk_type_case(AM_CODISAPPEAR)
        _add_mpk_type_case(AM_COHIDDEN)
        _add_mpk_type_case(AM_PICKUP)
        _add_mpk_type_case(AM_PICKUPITEMLIST)
        _add_mpk_type_case(AM_REMOVEGROUNDITEM)
        _add_mpk_type_case(AM_CORECORD)
        _add_mpk_type_case(AM_OBSERVE)
        _add_mpk_type_case(AM_QUERYOBSERVED)
        _add_mpk_type_case(AM_VIEWRANGE)
        _add_mpk_type_case(AM_QUERYGROUNDLIST)
        _add_mpk_type_case(AM_SAFEZONELIST)
        _add_mpk_type_case(AM_CHECKMASTER)
        _add_mpk_type_case(AM_CHECKMASTEROK)
        _add_mpk_type_case(AM_QUERYMASTER)
        _add_mpk_type_case(AM_QUERYFINALMASTER)
        _add_mpk_type_case(AM_QUERYFRIENDTYPE)
        _add_mpk_type_case(AM_FRIENDTYPE)
        _add_mpk_type_case(AM_CASTFIREWALL)
        _add_mpk_type_case(AM_STRIKEFIXEDLOCDAMAGE)
        _add_mpk_type_case(AM_QUERYREDNAME)
        _add_mpk_type_case(AM_QUERYNAMECOLOR)
        _add_mpk_type_case(AM_NAMECOLOR)
        _add_mpk_type_case(AM_MASTERKILL)
        _add_mpk_type_case(AM_MASTERHITTED)
        _add_mpk_type_case(AM_NPCEVENT)
        _add_mpk_type_case(AM_BUY)
        _add_mpk_type_case(AM_BUYCOST)
        _add_mpk_type_case(AM_BUYERROR)
        _add_mpk_type_case(AM_MODIFYQUESTTRIGGERTYPE)
        _add_mpk_type_case(AM_QUERYQUESTUID)
        _add_mpk_type_case(AM_QUERYQUESTUIDLIST)
        _add_mpk_type_case(AM_QUERYQUESTTRIGGERLIST)
        _add_mpk_type_case(AM_QUERYTEAMMEMBERLIST)
        _add_mpk_type_case(AM_QUERYTEAMPLAYER)
        _add_mpk_type_case(AM_TEAMPLAYER)
        _add_mpk_type_case(AM_TEAMUPDATE)
        _add_mpk_type_case(AM_TEAMMEMBERLIST)
        _add_mpk_type_case(AM_SENDNOTIFY)
        _add_mpk_type_case(AM_REGISTERQUEST)
        _add_mpk_type_case(AM_REQUESTJOINTEAM)
        _add_mpk_type_case(AM_REQUESTLEAVETEAM)
        _add_mpk_type_case(AM_JOINTEAM)
        _add_mpk_type_case(AM_TEAMERROR)
        _add_mpk_type_case(AM_QUERYTEAMINFO)
        _add_mpk_type_case(AM_TEAMINFO)
        _add_mpk_type_case(AM_TRANSFERTEAMLEADER)
        _add_mpk_type_case(AM_PLAYERSAY)
        _add_mpk_type_case(AM_PLAYERBROADCAST)
        _add_mpk_type_case(AM_PLAYERLOGOUT)
        _add_mpk_type_case(AM_PLAYERHOSTED)
        _add_mpk_type_case(AM_ACCEPTDIRECTTRADE)
        _add_mpk_type_case(AM_REJECTDIRECTTRADE)
        _add_mpk_type_case(AM_STARTDIRECTTRADE)
        _add_mpk_type_case(AM_UPDATEDIRECTTRADE)
        _add_mpk_type_case(AM_COMPLETEDIRECTTRADE)
        _add_mpk_type_case(AM_DIRECTTRADEERROR)
        _add_mpk_type_case(AM_CANCELDIRECTTRADE)
        _add_mpk_type_case(AM_STALLSOLD)
        _add_mpk_type_case(AM_GUILDUPDATE)
        _add_mpk_type_case(AM_GUILDCHAT)
        _add_mpk_type_case(AM_STOPSERVER)
        _add_mpk_type_case(AM_STOPPHASE)
        _add_mpk_type_case(AM_STOPPHASECOUNT)
        default: return "AM_UNKNOWN";
    }
#undef _add_mpk_type_case
}

struct AMPlayerSay
{
    uint64_t uid;
    char content[128];
};

struct AMPlayerBroadcast
{
    uint64_t uid;
    char content[128];
};

struct AMPlayerLogout
{
    uint64_t uid;
    uint32_t channID;
};

struct AMPlayerHosted
{
    uint64_t uid;
    uint32_t channID;
};

struct AMDirectTradePeer
{
    StaticBuffer<SYS_NAMESIZE> name;
};

struct AMDirectTradeError
{
    uint8_t error;
};

struct AMTeamError
{
    uint8_t error;
};

struct AMGuildChat
{
    uint32_t guildID;
    uint64_t uid;
    StaticBuffer<SYS_NAMESIZE> name;
    char content[128];
};

struct AMBadActorPod
{
    int      Type;
    uint64_t from;
    uint64_t ID;
    uint64_t Respond;
    uint64_t UID;
};

struct AMBadChannel
{
    uint32_t channID;
};

struct AMTryLeave
{
    int X;
    int Y;
};

struct AMAllowLeave
{
    int X;
    int Y;
};

struct AMLeaveOK
{
    uint8_t flags;
    uint64_t masterUID;
    uint64_t mapUID;
    int viewRange;
    ActionNode action;
};

struct AMAddCharObject
{
    int type;

    uint64_t mapUID;
    int x;
    int y;

    bool strictLoc;

    struct _monsterType
    {
        uint32_t monsterID;
        uint64_t masterUID;
    };

    struct _playerType
    {
        uint32_t DBID;
        uint32_t jobID;

        int level;
        int direction;
        uint32_t channID;
    };

    struct _NPCType
    {
        int direction;
        uint16_t NPCID;
    };

    union
    {
        _NPCType NPC;
        _playerType player;
        _monsterType monster;
    };

    StaticBuffer<256> buf;
};

struct AMTrySpaceMove
{
    int X;
    int Y;
    int EndX;
    int EndY;

    bool StrictMove;
    bool reviveMode;
};

struct AMAllowSpaceMove
{
    int X;
    int Y;
    int EndX;
    int EndY;
};

struct AMSpaceMoveOK
{
    uint8_t flags;
    uint64_t uid;
    uint64_t masterUID;
    uint64_t mapUID;
    int viewRange;
    ActionNode action;
};

struct AMTryMove
{
    uint64_t UID;
    uint64_t mapUID;

    int X;
    int Y;

    int EndX;
    int EndY;

    bool AllowHalfMove;
    bool RemoveMonster;
    bool Interrupt; // a player interrupted its last hop, (EndX, EndY) can be any grid, only it is checked
};

struct AMAllowMove
{
    uint64_t UID;
    uint64_t mapUID;

    int X;
    int Y;

    int EndX;
    int EndY;
};

struct AMMoveOK
{
    uint64_t uid;
    uint64_t masterUID;
    uint64_t mapUID;

    int viewRange;
    uint8_t flags;
    ActionNode action;
};

struct AMFixGridMismatch
{
    uint64_t UID;
    uint64_t mapUID;

    int X;
    int Y;

    int EndX;
    int EndY;

    int viewRange;
};

struct AMTryJump
{
    int X;
    int Y;

    int EndX;
    int EndY;
};

struct AMAllowJump
{
    int X;
    int Y;

    int EndX;
    int EndY;
};

struct AMJumpOK
{
    uint8_t flags;
    uint64_t uid;
    uint64_t masterUID;
    uint64_t mapUID;
    int viewRange;
    ActionNode action;
};

struct AMSendPackage
{
    ActorDataPackage package;
};

struct AMRecvPackage
{
    uint32_t channID;
    ActorDataPackage package;
};

struct AMBindChannel
{
    uint32_t channID;
};

struct AMRebindChannel
{
    uint32_t channID;
};

struct AMAction
{
    uint64_t UID;
    uint64_t masterUID; // client creates monster with it
    uint64_t mapUID;

    int viewRange;
    uint8_t flags;
    ActionNode action;
};

struct AMMapList
{
    uint32_t MapList[256];
};

struct AMMapSwitchTrigger
{
    uint64_t mapUID;
    int X;
    int Y;
};

struct AMTryMapSwitch
{
    int X;
    int Y;
    bool strictMove;
    bool reviveMode;
};

struct AMAllowMapSwitch
{
    int X;
    int Y;
};

struct AMMapSwitchOK
{
    uint8_t flags;
    uint64_t masterUID;
    int viewRange;
    ActionNode action;
};

// load/close map
// shared by service core and peer core

struct AMLoadMap
{
    uint64_t mapUID;
    uint8_t  waitActivated;
};

struct AMLoadMapOK
{
    uint8_t newLoad;
};

struct AMCloseMap
{
    uint64_t mapUID;
    uint32_t exitMapID; // must be valid

    int exitX;
    int exitY;
};

struct AMCloseMapOK
{
    uint8_t hasMap;
};

struct AMCloseMapError
{
    uint8_t hasMap;
};

struct AMForceDie
{
    uint8_t drop    : 1;
    uint8_t sendExp : 1;
};

struct AMUID
{
    uint64_t uid;
};

struct AMQueryLocation
{
    uint64_t UID;
    uint64_t mapUID;
};

struct AMQuerySellItemList
{
    uint32_t itemID;
};

struct AMLocation
{
    uint64_t UID;
    uint64_t mapUID;

    int X;
    int Y;
    int Direction;
};

struct AMPathFind
{
    uint64_t UID;
    uint64_t mapUID;

    int CheckCO;
    int MaxStep;

    int X;
    int Y;
    int direction;

    int EndX;
    int EndY;
};

struct AMPathFindOK
{
    uint64_t UID;
    uint64_t mapUID;

    struct _Point
    {
        int X;
        int Y;
    }Point[8];
};

struct AMAttack
{
    uint64_t UID;
    uint64_t mapUID;

    int X;
    int Y;

    DamageNode damage;
};

struct AMDeadFadeOut
{
    uint64_t UID;
    uint64_t mapUID;

    int viewRange;
    int X;
    int Y;
};

struct AMQueryCORecord
{
    uint64_t UID;
};

struct AMQueryCOCount
{
    uint64_t mapUID;
    struct _Check
    {
        bool NPC;
        bool Player;
        bool Monster;
    }Check;

    struct _CheckParam
    {
        // initialize and use it as needed
        // collection to put all checking paramters here
        bool     Male;
        uint32_t MonsterID;
    }CheckParam;
};

struct AMCOCount
{
    size_t Count;
};

struct AMAddBuff
{
    int id;
    uint64_t fromUID;
    uint64_t fromBuffSeq;
};

struct AMRemoveBuff
{
    uint64_t fromUID;
    uint64_t fromBuffSeq;
};

struct AMExp
{
    int exp;
};

struct AMMiss
{
    uint64_t UID;
};

struct AMHeal
{
    uint64_t mapUID;
    int x;
    int y;

    int addHP;
    int addMP;
};

struct AMNotifyDead
{
    uint64_t UID;
};

struct AMOffline
{
    uint64_t UID;
    uint64_t mapUID;

    int viewRange;
    int X;
    int Y;
};

struct AMStallSold
{
    uint32_t sellerDBID;
};

// CO -> its map, hidden: observers drop the CO, the map stops forwarding its actions and net packages
// shown: the map forwards again, the CO then broadcasts a stand so observers create it again
struct AMCOHidden
{
    int X;
    int Y;
    bool hidden;
};

struct AMCODisappear
{
    uint64_t UID;
    uint64_t mapUID;
};

struct AMPickUp
{
    int x;
    int y;
    uint32_t availableWeight;
};

struct AMRemoveGroundItem
{
    int X;
    int Y;

    uint32_t ID;
    uint32_t DBID;
};

struct AMCORecord
{
    uint8_t flags;
    uint64_t UID;
    uint64_t mapUID;
    ActionNode action;

    // instantiation of anonymous struct is supported in C11
    // not C++11, so we define structs outside of anonymous union

    struct _AMCORecord_Monster
    {
        uint32_t MonsterID;
        uint64_t masterUID;
    };

    struct _AMCORecord_Player
    {
        uint8_t gender     : 1;
        uint8_t job        : 3;
        uint8_t teamLeader : 1;
        uint8_t stall      : 1;
        uint8_t horse;
        uint32_t Level;
    };

    struct _AMCORecord_NPC
    {
        uint32_t NPCID;
    };

    union
    {
        _AMCORecord_Monster Monster;
        _AMCORecord_Player  Player;
        _AMCORecord_NPC     NPC;
    };
};

struct AMObserve
{
    uint64_t UID; // CO that starts to observe the receiver
};

struct AMQueryObserved
{
    int X;
    int Y;
};

struct AMViewRange
{
    int X;
    int Y;

    int oldViewRange;
    int newViewRange;
};

struct AMQueryGroundList
{
    int X;
    int Y;
    int viewRange;
};

struct AMCheckMasterOK
{
    int dc[2];
    int mc[2];
    int sc[2];

    int  ac[2];
    int mac[2];
};

struct AMCastFireWall
{
    int x;
    int y;

    int minDC;
    int maxDC;
    int mcHit;

    int duration;
    int dps;
};

struct AMStrikeFixedLocDamage
{
    int x;
    int y;

    DamageNode damage;
};

struct AMQueryFriendType
{
    uint64_t UID;
};

struct AMFriendType
{
    int Type;
};

struct AMNameColor
{
    int Color;
};

struct AMBuy
{
    uint32_t itemID;
    uint32_t seqID;
    size_t   count;
};

struct AMBuyError
{
    int error;
};

struct AMModifyQuestTriggerType
{
    int  type;
    bool enable;
};

struct AMQueryQuestTriggerList
{
    int type;
};

// a server stop removes the game world in this order, see ServiceCore::on_AM_STOPSERVER()
// players go first, their logout still needs live maps and quests

enum StopPhaseType: int
{
    STOPPHASE_NONE   = 0,
    STOPPHASE_BEGIN  = 1,
    STOPPHASE_FREEZE = 1,   // no new player, monster, NPC, map or command window SLO
    STOPPHASE_PLY,          // players log out
    STOPPHASE_MON,          // monsters, guards and pets
    STOPPHASE_NPC,
    STOPPHASE_QST,          // quests and command window SLOs
    STOPPHASE_MAP,
    STOPPHASE_DONE,         // master to slaves, all phases done
    STOPPHASE_END,
};

inline const char *stopPhaseName(int phase)
{
    switch(phase){
        case STOPPHASE_FREEZE: return "FREEZE";
        case STOPPHASE_PLY   : return "PLY";
        case STOPPHASE_MON   : return "MON";
        case STOPPHASE_NPC   : return "NPC";
        case STOPPHASE_QST   : return "QST";
        case STOPPHASE_MAP   : return "MAP";
        case STOPPHASE_DONE  : return "DONE";
        default              : return "UNKNOWN";
    }
}

struct AMStopPhase
{
    int phase;
};

struct AMStopPhaseCount
{
    size_t count; // actors of the phase still in the pool, including the ones deactivated but not deleted yet
};
