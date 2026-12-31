#pragma once
#include <cstdint>
#include <utility>
#include "motion.hpp"

constexpr bool valmaskCheck(uint64_t valMask, uint64_t value) noexcept
{
    return (value & ~valMask) == 0;
}

// define of directioin
//
//               0
//            7     1
//          6    +--> 2
//            5  |  3
//               V
//               4
//
enum dir8_t: int
{
    DIR_NONE  = 0,
    DIR_BEGIN = 1,
    DIR_UP    = 1,

    DIR_UPRIGHT,
    DIR_RIGHTUP = DIR_UPRIGHT,

    DIR_RIGHT,

    DIR_DOWNRIGHT,
    DIR_RIGHTDOWN = DIR_DOWNRIGHT,

    DIR_DOWN,

    DIR_DOWNLEFT,
    DIR_LEFTDOWN = DIR_DOWNLEFT,

    DIR_LEFT,

    DIR_UPLEFT,
    DIR_LEFTUP = DIR_UPLEFT,

    DIR_END,
};

enum PathFindType: int
{
    PF_NONE  = 0, // grid outside of map
    PF_BEGIN = 1,

    PF_OBSTACLE = 1,
    PF_OCCUPIED,
    PF_LOCKED,
    PF_FREE,
    PF_END,
};

// grids a move may end on besides a free one, i.e. which PF_XXX results don't block it
enum MoveAllowType: int
{
    MOVEALLOW_NONE     = 0,
    MOVEALLOW_GRACE    = 1 << 0, // a CO that entered the grid within SYS_ENTERGRACETIME, its client may not know yet
    MOVEALLOW_OCCUPIED = 1 << 1, // PF_OCCUPIED, any CO on the grid, covers MOVEALLOW_GRACE
    MOVEALLOW_LOCKED   = 1 << 2, // PF_LOCKED, server: another move in progress, client: a CO drawn there while it moves away
};

enum ActExtType: int
{
    ACTEXT_NONE = 0,

    ACTEXT_FLYIN,
    ACTEXT_FLYOUT,

    ACTEXT_FADEIN,
    ACTEXT_FADEOUT,
};

enum LookIDType: int
{
    LID_BEGIN = 0,
    LID_END   = LID_BEGIN + 2048,
};

enum EffectType: int
{
    EFF_NONE = 0,

    EFF_HPSTEAL = (1 << 8),
    EFF_MPSTEAL = (2 << 8),
    EFF_PUNCH   = (3 << 8),
    EFF_STONE   = (4 << 8),
};

enum GenType: int
{
    GT_NONE = 0,
    GT_MALE,
    GT_FEMALE,
};

enum MonsterAttackType: int
{
    MA_NONE = 0,
    MA_NORMAL,
    MA_DOGZ,
    MA_ATTACKALL,
};

enum WeaponIDType: int
{
    WEAPON_NONE  = 0,
    WEAPON_BEGIN = 1,
    WEAPON_END   = 256,
};

enum HelmetIDType: int
{
    HELMET_NONE  = 0,
    HELMET_BEGIN = 1,
    HELMET_END   = 256,
};

enum DressIDType : int
{
    DRESS_NONE  = -1,
    DRESS_BEGIN =  0,   // zero uses naked gfx
    DRESS_END   =  256,
};

enum HairIDType: int
{
    HAIR_NONE  = 0,
    HAIR_BEGIN = 1,
    HAIR_END   = 256,
};

enum NPCErrorType: int
{
    NPCE_NONE = 0,
    NPCE_TOOFAR,
    NPCE_BADEVENTID,
    NPCE_STALLSELLING,
};

enum ActionFlagType: uint8_t
{
    ACTF_INTERRUPT = 1 << 0,
    ACTF_ALTNAME   = 1 << 1, // monster has a per-spawn display name
};

enum JobType: int
{
    JOB_WARRIOR = 1 << 0,
    JOB_TAOIST  = 1 << 1,
    JOB_WIZARD  = 1 << 2,

    JOB_VALMASK = JOB_WARRIOR | JOB_TAOIST | JOB_WIZARD,
};

// keep it POD
// used in actor/server/client message
// this only includes player look to draw, no necklace, rings etc
struct PlayerLook
{
    uint32_t hair;
    uint32_t hairColor;

    uint32_t helmet;
    uint32_t helmetColor;

    uint32_t dress;
    uint32_t dressColor;

    uint32_t weapon;
    uint32_t weaponColor;
};

struct PlayerWear
{
    uint32_t necklace;
    uint32_t armring[2];
    uint32_t ring[2];

    uint32_t shoes;
    uint32_t torch;
    uint32_t charm;
};

enum WearLookGridType: int
{
    WLG_NONE  = 0,
    WLG_BEGIN = 1,

    WLG_L_BEGIN = WLG_BEGIN,
    WLG_DRESS   = WLG_L_BEGIN,
    WLG_HELMET,
    WLG_WEAPON,
    WLG_L_END,

    WLG_W_BEGIN = WLG_L_END,
    WLG_SHOES   = WLG_W_BEGIN,
    WLG_NECKLACE,
    WLG_ARMRING0,
    WLG_ARMRING1,
    WLG_RING0,
    WLG_RING1,
    WLG_TORCH,
    WLG_CHARM,
    WLG_W_END,

    WLG_END = WLG_W_END,
};

enum AuctionCategoryType: int
{
    AUCTIONCAT_NONE  = 0,
    AUCTIONCAT_BEGIN = 1,

    AUCTIONCAT_ALL = AUCTIONCAT_BEGIN,
    AUCTIONCAT_DRESS,
    AUCTIONCAT_WEAPON,
    AUCTIONCAT_NECKLACE,
    AUCTIONCAT_HELMET,
    AUCTIONCAT_RING,
    AUCTIONCAT_ARMRING,
    AUCTIONCAT_SHOES,
    AUCTIONCAT_POTION,
    AUCTIONCAT_BOOK,
    AUCTIONCAT_OTHER,

    AUCTIONCAT_END,
};

enum DirectTradeErrorType: uint8_t
{
    DTRADEERR_NONE = 0,
    DTRADEERR_BADTARGET,
    DTRADEERR_NOTALLOWED,
    DTRADEERR_TARGETNOTALLOWED,
    DTRADEERR_BUSY,
    DTRADEERR_TARGETBUSY,
    DTRADEERR_DEAD,
    DTRADEERR_TARGETDEAD,
    DTRADEERR_TOOFAR,
    DTRADEERR_REJECTED,
    DTRADEERR_OFFLINE,
    DTRADEERR_BADOFFER,
    DTRADEERR_BADGOLD,
    DTRADEERR_LOCKED,
    DTRADEERR_NOTREADY,
    DTRADEERR_COMMITFAILED,
    DTRADEERR_STALLSELLING,
};

enum StallErrorType: uint8_t
{
    STALLERR_NONE = 0,
    STALLERR_NOTALLOWED,
    STALLERR_BUSY,
    STALLERR_DEAD,
    STALLERR_SELLING,
    STALLERR_NOTSELLING,
    STALLERR_FULL,
    STALLERR_EMPTY,
    STALLERR_BADITEM,
    STALLERR_BADPRICE,
    STALLERR_BADNAME,
    STALLERR_BADCOUNT,
    STALLERR_NOGOLD,
    STALLERR_SELFBUY,
    STALLERR_STALE,
    STALLERR_DBFAILED,
};

enum MountErrorType: uint8_t
{
    MNTERR_NONE = 0,
    MNTERR_NOHORSE,
    MNTERR_DEAD,
    MNTERR_BUSY,
    MNTERR_STALLSELLING,
};

enum StopServerErrorType: uint8_t
{
    STOPERR_NONE = 0,
    STOPERR_NOTGM,      // not a GM and the admin key does not match
    STOPERR_STOPPING,   // a stop is in progress
    STOPERR_FAILED,     // Server::requestStop() failed
    STOPERR_END,
};

enum ServerStatusErrorType: uint8_t
{
    SVRSTSERR_NONE = 0,
    SVRSTSERR_UNAUTHORIZED,
    SVRSTSERR_FAILED,
    SVRSTSERR_PENDING, // client only, server never reply this
    SVRSTSERR_END,
};

enum LanDiscoverableErrorType: uint8_t
{
    LANDISCERR_NONE = 0,
    LANDISCERR_UNAUTHORIZED,
    LANDISCERR_FAILED,
    LANDISCERR_END,
};

enum GuildRankType: int
{
    GUILDRANK_NONE   = 0,
    GUILDRANK_BEGIN  = 1,
    GUILDRANK_LEADER = 1,
    GUILDRANK_MEMBER,
    GUILDRANK_END,
};

enum GuildErrorType: uint8_t
{
    GUILDERR_NONE = 0,
    GUILDERR_INGUILD,
    GUILDERR_NOGUILD,
    GUILDERR_NOTLEADER,
    GUILDERR_BADNAME,
    GUILDERR_NAMETAKEN,
    GUILDERR_NOGOLD,
    GUILDERR_NOITEM,
    GUILDERR_BADTARGET,
    GUILDERR_TARGETINGUILD,
    GUILDERR_NOTMEMBER,
    GUILDERR_LEADERLEAVE, // leader transfers the guild or disbands it, never just leaves
    GUILDERR_NOINVITE,
    GUILDERR_REJECTED,
    GUILDERR_NOPLAYER,
    GUILDERR_TARGETNOTALLOWED,
    GUILDERR_BADTITLE,
    GUILDERR_BADNOTICE,
    GUILDERR_SELFWAR,
};

enum AttributeType: int
{
    ATR_NONE  = 0,
    ATR_BEGIN = 1,
    ATR_DC    = 1,
    ATR_MC,
    ATR_SC,
    ATR_AC,
    ATR_MAC,
    ATR_HP,
    ATR_MP,
    ATR_HPR,
    ATR_MPR,
    ATR_HIT,
    ATR_SPD,
    ATR_END,
};

enum BuyErrorType: int
{
    BUYERR_NONE    = 0,
    BUYERR_BEGIN   = 1,
    BUYERR_BADITEM = 1,
    BUYERR_LOCKED,
    BUYERR_SOLDOUT,
    BUYERR_INSUFFCIENT,
    BUYERR_STALLSELLING,
    BUYERR_BADCOUNT,
    BUYERR_END,
};

enum EquipWearErrorType: int
{
    EQWERR_NONE = 0,
    EQWERR_BEGIN = 1,
    EQWERR_NOITEM = 1,
    EQWERR_BADITEM,
    EQWERR_BADWLTYPE,
    EQWERR_JOB,
    EQWERR_LEVEL,
    EQWERR_DC,
    EQWERR_MC,
    EQWERR_SC,
    EQWERR_STALLSELLING,
    EQWERR_END,
};

enum GrabWearErrorType: int
{
    GWERR_NONE = 0,
    GWERR_BEGIN = 1,
    GWERR_NOITEM = 1,
    GWERR_BIND, // some item you can't manually remove it after wear
    GWERR_STALLSELLING,
    GWERR_END,
};

enum EquipBeltErrorType: int
{
    EQBERR_NONE = 0,
    EQBERR_BEGIN = 1,
    EQBERR_NOITEM = 1,
    EQBERR_BADITEM,
    EQBERR_BADITEMTYPE,
    EQBERR_BADSLOT,
    EQBERR_STALLSELLING,
    EQBERR_END,
};

enum GrabBeltErrorType: int
{
    GBERR_NONE = 0,
    GBERR_BEGIN = 1,
    GBERR_NOITEM = 1,
    GBERR_STALLSELLING,
    GBERR_END,
};

enum CreateAccountErrorType: int
{
    CRTACCERR_NONE         = 0,
    CRTACCERR_BEGIN        = 1,
    CRTACCERR_ACCOUNTEXIST = 1,
    CRTACCERR_BADACCOUNT,
    CRTACCERR_BADPASSWORD,
    CRTACCERR_SERVERSTOPPING,
    CRTACCERR_END,
};

enum ChangePasswordErrorType: int
{
    CHGPWDERR_NONE       = 0,
    CHGPWDERR_BEGIN      = 1,
    CHGPWDERR_BADACCOUNT = 1,       // bad      account for general check
    CHGPWDERR_BADPASSWORD,          // bad     password for general check
    CHGPWDERR_BADNEWPASSWORD,       // bad new password for general check
    CHGPWDERR_BADACCOUNTPASSWORD,   // can not find (account, password) in database
    CHGPWDERR_END,
};

enum LoginErrorType: int
{
    LOGINERR_NONE      = 0,
    LOGINERR_BEGIN     = 1,
    LOGINERR_NOACCOUNT = 1,
    LOGINERR_MULTILOGIN,
    LOGINERR_SERVERSTOPPING,
    LOGINERR_END,
};

enum CreateCharErrorType: int
{
    CRTCHARERR_NONE    = 0,
    CRTCHARERR_BEGIN   = 1,
    CRTCHARERR_NOLOGIN = 1,     //
    CRTCHARERR_CHAREXIST,       // current account has char created
    CRTCHARERR_NAMEEXIST,       // name has been used by another existing char
    CRTCHARERR_BADNAME,         // name not allowed
    CRTCHARERR_BADGENDER,       // gender not allowed
    CRTCHARERR_BADJOB,          // job not allowed
    CRTCHARERR_DBERROR,         // sqlite3 error when creating player
    CRTCHARERR_SERVERSTOPPING,  // server is shutting down
    CRTCHARERR_END,
};

enum QueryCharErrorType: int
{
    QUERYCHARERR_NONE    = 0,
    QUERYCHARERR_BEGIN   = 1,
    QUERYCHARERR_NOLOGIN = 1,
    QUERYCHARERR_NOCHAR,
    QUERYCHARERR_END,
};

enum DeleteCharErrorType: int
{
    DELCHARERR_NONE    = 0,
    DELCHARERR_BEGIN   = 1,
    DELCHARERR_NOLOGIN = 1,
    DELCHARERR_NOCHAR,
    DELCHARERR_BADPASSWORD,
    DELCHARERR_DBERROR,
    DELCHARERR_HOSTED,
    DELCHARERR_END,
};

enum OnlineErrorTpe: int
{
    ONLINEERR_NONE  = 0,
    ONLINEERR_BEGIN = 1,
    ONLINEERR_NOLOGIN,
    ONLINEERR_MULTIONLINE,
    ONLINEERR_NOCHAR,
    ONLINEERR_AMERROR,
    ONLINEERR_SERVERSTOPPING,
    ONLINEERR_END,
};

enum BuffType: int
{
    BFT_NONE   = 0,
    BFT_BEGIN  = 1,
    BFT_SHIELD = BFT_BEGIN,
    BFT_END,
};

enum BuffStateType: int
{
    BFS_NONE  = 0,
    BFS_BEGIN = 1,
    BFS_ON    = BFS_BEGIN,
    BFS_OFF,
    BFS_END,
};

// how a player uses a learnt magic
enum MagicCastType: int
{
    MCT_NONE      = 0,
    MCT_BEGIN     = 1,
    MCT_CAST      = 1, // tap or key to cast once cooled down, i.e. 火球术
    MCT_ONESTRIKE,     // tap to arm the next strike, cleared by the strike or another tap, i.e. 烈火剑法
    MCT_TOGGLE,        // tap to switch on, stays on until tapped again, i.e. 半月弯刀
    MCT_PASSIVE,       // works by itself once learnt, can't be used by hand, i.e. 基本剑术
    MCT_END,
};

// magic or buff effect on the target, by the target's relation to the caster
// XXX_SE: side effect on who is not the target
//
//     1. SELF_SE  : the caster, i.e. a magic kills a friend to heal the caster
//     2. FRIEND_SE: friends around, i.e. an attack heals friends around the enemy
//     3. ENEMY_SE : enemies around, i.e. 抗拒火环 pushes enemies around the caster
//
// same effect on more targets is not side effect, i.e. 群体治愈术 is FRIEND_GOOD
// 0: no creature target, i.e. 召唤骷髅
enum FavorBitType: int
{
    FAVOR_NONE           = 0,
    FAVOR_SELF_GOOD      = 1 <<  0, // the caster can be the target
    FAVOR_SELF_BAD       = 1 <<  1,
    FAVOR_FRIEND_GOOD    = 1 <<  2,
    FAVOR_FRIEND_BAD     = 1 <<  3,
    FAVOR_ENEMY_GOOD     = 1 <<  4,
    FAVOR_ENEMY_BAD      = 1 <<  5,
    FAVOR_SELF_SE_GOOD   = 1 <<  6,
    FAVOR_SELF_SE_BAD    = 1 <<  7, // i.e. a magic paid with the caster's HP
    FAVOR_FRIEND_SE_GOOD = 1 <<  8,
    FAVOR_FRIEND_SE_BAD  = 1 <<  9,
    FAVOR_ENEMY_SE_GOOD  = 1 << 10,
    FAVOR_ENEMY_SE_BAD   = 1 << 11,

    // who can be the target
    FAVOR_SELF   = FAVOR_SELF_GOOD   | FAVOR_SELF_BAD,
    FAVOR_FRIEND = FAVOR_FRIEND_GOOD | FAVOR_FRIEND_BAD,
    FAVOR_ENEMY  = FAVOR_ENEMY_GOOD  | FAVOR_ENEMY_BAD,

    // what the target gets
    FAVOR_GOOD = FAVOR_SELF_GOOD | FAVOR_FRIEND_GOOD | FAVOR_ENEMY_GOOD,
    FAVOR_BAD  = FAVOR_SELF_BAD  | FAVOR_FRIEND_BAD  | FAVOR_ENEMY_BAD,
};

enum InvOpType: int
{
    INVOP_NONE  = 0,
    INVOP_BEGIN = 1,
    INVOP_TRADE = INVOP_BEGIN,
    INVOP_SECURE,
    INVOP_REPAIR,
    INVOP_STALL, // client only, select items to put on stall
    INVOP_END,
};

enum AttackModeType: int
{
    ATKMODE_NONE  = 0,
    ATKMODE_BEGIN = 1,

    ATKMODE_PEACE = ATKMODE_BEGIN,
    ATKMODE_GROUP,
    ATKMODE_GUILD,
    ATKMODE_ALL,
    ATKMODE_END,
};

constexpr const char8_t *attackModeName(int mode)
{
    switch(mode){
        case ATKMODE_PEACE: return u8"和平";
        case ATKMODE_GROUP: return u8"编队";
        case ATKMODE_GUILD: return u8"行会";
        case ATKMODE_ALL  : return u8"全体";
        default           : return u8"未知";
    }
}

enum TeamErrorType: int
{
    TEAMERR_NONE  = 0,
    TEAMERR_BEGIN = 1,
    TEAMERR_INTEAM,
    TEAMERR_NOTLEADER,
    TEAMERR_BADREQUIREMENT,
    TEAMERR_NOTEAM,
    TEAMERR_FULL,
    TEAMERR_REQUIREMENT,
    TEAMERR_BADCANDIDATE,
    TEAMERR_TRANSFERLEADER,
    TEAMERR_KICKED,
    TEAMERR_DISBANDED,
    TEAMERR_END,
};

enum AddFriendResultType: int
{
    AF_NONE    = -1,
    AF_BEGIN   =  0,
    AF_INVALID =  0,    // invalid dbid
    AF_BLOCKED,         // in blacklist
    AF_ACCEPTED,        // manually/automatically accepted
    AF_REJECTED,        // manually/automatically rejected
    AF_PENDING,         // waiting response
    AF_EXIST,           // has already been your friend
    AF_END,
};

enum FriendRespondType: int
{
    FR_NONE   = -1,
    FR_BEGIN  =  0,
    FR_ACCEPT =  0,
    FR_REJECT,
    FR_VERIFY,
    FR_END,
};

enum BlockPlayerResultType: int
{
    BP_NONE    = 0,
    BP_BEGIN   = 1,
    BP_INVALID = 1,
    BP_DONE,
    BP_EXIST,   // has already been in blacklist
    BP_END,
};

enum ChatPeerType: int
{
    // Use CPR_ instead of CP_: Windows GDI defines CP_NONE through windows.h.
    CPR_NONE    = 0,
    CPR_BEGIN   = 1,
    CPR_SPECIAL = 1,
    CPR_PLAYER,
    CPR_GROUP,
    CPR_END,
};

enum IMEType: int
{
    IME_NONE  = 0,
    IME_BEGIN = 1,
    IME_DISABLE = 1,
    IME_EMBEDED,
    IME_SYSTEM,
    IME_END,
};

enum WindowModeType: int
{
    WMT_NONE  = 0,
    WMT_BEGIN = 1,
    WMT_WINDOWED = 1,
    WMT_MAXIMIZED,
    WMT_FULLSCREEN,
    WMT_END,
};

enum DropItemRuleFlag: uint32_t
{
    DIRF_HIGHLIGHT = 1U << 0,
    DIRF_FILTER    = 1U << 1,

    DIRF_VALMASK = DIRF_HIGHLIGHT | DIRF_FILTER,
};

enum RankingType: uint8_t
{
    RANKING_LEVEL = 0,
    RANKING_GOLD  = 1,
    RANKING_END,
};

enum ClaimDeliveryError: int
{
    CDERR_NONE = 0,
    CDERR_BEGIN = 1,
    CDERR_UNKNOWN_ERROR = 1,
    CDERR_INVALID_CLAIM,
    CDERR_INVALID_RECORD,
    CDERR_GOLDFULL,
    CDERR_END,
};

enum AuctionRegisterErrorType: int
{
    AUCTIONREGERR_NONE = 0,
    AUCTIONREGERR_BEGIN = 1,
    AUCTIONREGERR_BADITEM = 1,
    AUCTIONREGERR_BADPRICE,
    AUCTIONREGERR_BADNOTE,
    AUCTIONREGERR_STALLSELLING,
    AUCTIONREGERR_END,
};

enum AuctionBuyErrorType: int
{
    AUCTIONBUYERR_NONE = 0,
    AUCTIONBUYERR_BEGIN = 1,
    AUCTIONBUYERR_BADITEM = 1,
    AUCTIONBUYERR_UNAVAILABLE,
    AUCTIONBUYERR_INSUFFICIENT,
    AUCTIONBUYERR_OWNITEM,
    AUCTIONBUYERR_END,
};

enum AuctionUnregisterErrorType: int
{
    AUCTIONUNREGERR_NONE = 0,
    AUCTIONUNREGERR_BEGIN = 1,
    AUCTIONUNREGERR_BADITEM = 1,
    AUCTIONUNREGERR_UNAVAILABLE,
    AUCTIONUNREGERR_END,
};

