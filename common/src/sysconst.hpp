#pragma once
#include <cstdint>
#include <cstddef>
#include <tuple>
#include <vector>
#include <ranges>
#include <algorithm>
#include <type_traits>

#ifdef MIR2X_DEBUG_MODE
    constexpr bool SYS_DEBUG = true;
#else
    constexpr bool SYS_DEBUG = false;
#endif

enum SysTriggerType: int
{
    SYS_ON_BEGIN = 0,

    SYS_ON_GAINEXP = SYS_ON_BEGIN,
    SYS_ON_GAINITEM,
    SYS_ON_GAINGOLD,

    SYS_ON_ONLINE,
    SYS_ON_OFFLINE,

    SYS_ON_DIE,
    SYS_ON_REVIVE,

    SYS_ON_LEVELUP,
    SYS_ON_KILL,

    SYS_ON_TEAMUP,
    SYS_ON_TEAMDOWN,

    SYS_ON_APPEAR,
    SYS_ON_DISAPPEAR,

    SYS_ON_END,
};

enum HorseType: int
{
    HORSE_NONE  = 0,
    HORSE_BEGIN = 1,

    HORSE_BROWN = HORSE_BEGIN,
    HORSE_WHITE,
    HORSE_BLACK,

    HORSE_END,
};

// monster name in monsterrecord.inc, client draws horse with its gfx
constexpr const char8_t *SYS_HORSENAME(int horse)
{
    switch(horse){
        case HORSE_BROWN: return u8"褐色马";
        case HORSE_WHITE: return u8"白马";
        case HORSE_BLACK: return u8"黑马";
        default         : return nullptr;
    }
}

// In code of mirx, the MAX_Y_COUNT_FOR_OBJ_H is 44, means we need to check 44 * 32 in
// height when drawing map because of the long object slice. Do some math the screen
// height is 600, then for object slice it's (44 * 32 - 600) / 32 = 25.25, means there
// are 26 cells of one object slice at most, then design data structure for object
// rendering method based on this information

constexpr double SYS_PI = 3.14159265359;
constexpr int SYS_DEFFPS = 10; //   frame per second, decides many motion/animation speed
constexpr int SYS_DEFRPS = 30; // refresh per second, decides screen refresh rate, two draws can show identically

// UDP ports for LAN server discovery
// server binds the first available one and clients probe all
constexpr int SYS_UDPPORTS[] = {22731, 33451, 39713, 46289, 51427};

constexpr char SYS_LANDISCOVERYMAGIC[] = "mir2x_landiscovery";
constexpr size_t SYS_LANDISCOVERYBUFSIZE = 255; // size info uses 1 byte only

constexpr int SYS_TARGETRGN_GAPX = 10;
constexpr int SYS_TARGETRGN_GAPY = 8;

constexpr int SYS_MAPGRIDXP = 48;
constexpr int SYS_MAPGRIDYP = 32;

constexpr int SYS_OBJMAXW = 3;
constexpr int SYS_OBJMAXH = 25;

constexpr int SYS_MAXR         = 40;
constexpr int SYS_MAPVISIBLEW  = 60;
constexpr int SYS_MAPVISIBLEH  = 40;
constexpr int SYS_MAPVISIBLECD = 100;

constexpr int SYS_MAX_VIEWR = 40; // for addDeleteList creation
constexpr int SYS_PLY_VIEWR = 15;
constexpr int SYS_NPC_VIEWR =  8;
constexpr int SYS_MON_VIEWR = 10; // monster default view range, specified in MonsterRecord::view

// monster targeting expire time
// CO targeted longer than the time is expired, for monster only
constexpr int SYS_TARGETSEC = 60;

constexpr int SYS_MAXDROPITEM     = 10;
constexpr int SYS_MAXTEAMMEMBER   = 100;
constexpr int SYS_MAXDROPITEMGRID = 81;

constexpr char SYS_DEFMAPNAME[] = "道馆_1";
constexpr int  SYS_DEFMAPX      = 400;
constexpr int  SYS_DEFMAPY      = 120;

constexpr int SYS_MINSPEED =  20;
constexpr int SYS_DEFSPEED = 100;
constexpr int SYS_MAXSPEED = 500;

constexpr int SYS_HOPFRAMES    = 6;
constexpr int SYS_HITTEDFRAMES = 3;

constexpr uint64_t SYS_MOTIONTIME(int frames, int speed) // ms
{
    return 1000ULL * frames * 100 / (SYS_DEFFPS * std::clamp<int>(speed, SYS_MINSPEED, SYS_MAXSPEED));
}

// ms, a creature that entered a grid this recently doesn't block a player's move
// the player's client may not have its move yet, the player and the creature share the grid for a while
constexpr uint64_t SYS_ENTERGRACETIME = SYS_MOTIONTIME(SYS_HOPFRAMES, SYS_DEFSPEED) / 2;

// pixels per second, a flying magic like 火球术 flies by time, not by refresh rate
// default of MagicRecord::flySpeed
constexpr int SYS_FLYSPEED = 1000;

constexpr int SYS_INVGRIDGW = 10;
constexpr int SYS_INVGRIDGH = 10;
constexpr int SYS_INVGRIDPW = 38;
constexpr int SYS_INVGRIDPH = 38;
constexpr int SYS_INVGRIDMAXHOLD = 99;

constexpr uint64_t SYS_MAXPRICE = (1ULL << 60) - 1; // any price, unit price or total price
constexpr size_t SYS_MAXITEMCOUNT = SYS_MAXPRICE; // item count in one transaction, same as SYS_MAXPRICE since price N is N count of gold
constexpr uint64_t SYS_MAXGOLD = INT64_MAX; // gold one player holds, fld_gold is a signed 64-bit sqlite integer

constexpr int SYS_MAXTARGET = 8;
constexpr int SYS_MAXACTOR  = 65521;

constexpr size_t SYS_IDSIZE = 64;
constexpr size_t SYS_PWDSIZE = 64;
constexpr size_t SYS_ADMINKEYSIZE = 16;
constexpr size_t SYS_NAMESIZE = 64;
constexpr size_t SYS_DELIVERYRECORDSIZE = 32;
constexpr size_t SYS_AUCTIONNOTESIZE = 128;
constexpr size_t SYS_AUCTIONLIFETIME = 7u * 24 * 60 * 60; // 7 days
constexpr size_t SYS_AUCTIONTAXRATE = 2;
constexpr size_t SYS_STALLMAXITEM = 36;
constexpr size_t SYS_STALLNAMESIZE = 48; // bytes of utf-8 stall name, including the null terminator
constexpr size_t SYS_GUILDNAMESIZE = 32; // bytes of utf-8 guild name, including the null terminator
constexpr size_t SYS_GUILDTITLESIZE = 32; // bytes of utf-8 rank title of a guild member, including the null terminator
constexpr size_t SYS_GUILDNOTICESIZE = 1024; // bytes of utf-8 guild notice, including the null terminator
constexpr size_t SYS_GUILDWARTIME = 60 * 60; // seconds, declaring again restarts it

constexpr size_t SYS_SEFFSIZE = 16;
constexpr uint32_t SYS_MONSEFFBASE(int lookID)
{
    return 0X02000000 + lookID * SYS_SEFFSIZE;
}

constexpr uint32_t SYS_U32NIL = 0XFFFFFFFF;
constexpr uint64_t SYS_U64NIL = 0XFFFFFFFFFFFFFFFFULL;

constexpr uint32_t SYS_MAXDBID_GM = 0X000000FF;
constexpr uint32_t SYS_MAXDBID    = 0X7FFFFF00;

constexpr uint32_t SYS_CHATDBID_SYSTEM = SYS_MAXDBID + 1;
constexpr uint32_t SYS_CHATDBID_GROUP  = SYS_MAXDBID + 2;
constexpr uint32_t SYS_CHATDBID_AI     = SYS_MAXDBID + 3;

constexpr char SYS_NAME_CHATDBID_SYSTEM[] = "系统助手";
constexpr char SYS_NAME_CHATDBID_GROUP [] =   "群助手";
constexpr char SYS_NAME_CHATDBID_AI    [] =   "AI助手";

constexpr int SYS_MAXNPCDISTANCE = 10;
constexpr char SYS_QUEST_TBL_PREFIX[] = "tbl_questdb_";


// pk point never decays by itself
// player pays a redemption NPC to bring it down

constexpr int SYS_PKPOINTPERKILL = 100;
constexpr int SYS_PKPOINTREDNAME = 200;

// seconds an aggression mark stays valid, same window as an offender entry
constexpr uint64_t SYS_PKAGGRESSIONTIME = 120;

// item durability
//
// SDItem::duration[0/1] uses the same unit as ItemRecord::equip.duration, which is a small number in [1, 60]
// Instead of decreasing the durability on every swing/hit, roll a dice and only lose one point when it hits
// This also keeps the durability database writes rare

constexpr int SYS_WEAPONDURALOSSODDS = 200; // 1/N chance to lose one durability point per attack
constexpr int SYS_ARMORDURALOSSODDS  = 300; // 1/N chance to lose one durability point per hit taken
constexpr int SYS_DURALOSSRATE       =  10; // normal repair permanently loses (max - curr) / N of the max durability

// commonly used quest variable name in fld_vars
// use key in luaTable instead of key in database table to avoid change table structure

struct SYS_QUESTFIELD
{
    constexpr static char  VARS[] = "_RSVD_NAME_QUESTFIELD::VARS__837517653";
    constexpr static char FLAGS[] = "_RSVD_NAME_QUESTFIELD::FLAGS_837517653";
    constexpr static char STATE[] = "_RSVD_NAME_QUESTFIELD::STATE_837517653";

    struct TEAM
    {
        constexpr static char     LEADER[] = "_RSVD_NAME_QUESTFIELD::TEAM::LEADER_____622091631";
        constexpr static char MEMBERLIST[] = "_RSVD_NAME_QUESTFIELD::TEAM::MEMBERLIST_694437683";
        constexpr static char   ROLELIST[] = "_RSVD_NAME_QUESTFIELD::TEAM::ROLELIST___556867549";
    };
};

constexpr char SYS_NPCERROR[] = "_RSVD_NAME_NPC_ERROR_45421406723";

constexpr char SYS_ENTER[] = "_RSVD_NAME_ENTER_90360178872";
constexpr char SYS_DONE [] = "_RSVD_NAME_DONE__06562813788";
constexpr char SYS_EXIT [] = "_RSVD_NAME_EXIT__14208236065";
constexpr char SYS_ABORT[] = "_RSVD_NAME_ABORT_72061294738";

// stands for nil where a nil can't be written, i.e. as a table value, which a nil deletes
constexpr char SYS_LUANIL[] = "_RSVD_NAME_LUA_NIL_31840276915";

constexpr char SYS_POSINF[] = "_RSVD_NAME_POS_INF_63583688";
constexpr char SYS_NEGINF[] = "_RSVD_NAME_NEG_INF_55461872";

constexpr char SYS_EXECDONE  [] = "_RSVD_NAME_EXEC_DONE___1952748411";
constexpr char SYS_EXECCLOSE [] = "_RSVD_NAME_EXEC_CLOSE__8553768451";
constexpr char SYS_EXECBADUID[] = "_RSVD_NAME_EXEC_BADUID_7259708252";
constexpr char SYS_EXECERROR [] = "_RSVD_NAME_EXEC_ERROR__3069184527";

constexpr char SYS_HIDE        [] = "_RSVD_NAME_HIDE_3194448323";
constexpr char SYS_LABEL       [] = "_RSVD_NAME_LABEL_78921733019";
constexpr char SYS_CHECKACTIVE [] = "_RSVD_NAME_CHECK_ACTIVE_4054544333";
constexpr char SYS_ALLOWREDNAME[] = "_RSVD_NAME_ALLOW_REDNAME_761479946";

// individual functions supported
constexpr char SYS_SPACEMOVE[] = "_RSVD_NAME_SPACE_MOVE_683761479946";

constexpr char SYS_SAFEZONE[] = "_RSVD_NAME_SAFE_ZONE_5182730946"; // name of the fixed safe zone a map script installs

constexpr char SYS_EPDEF[] = "_RSVD_NAME_EVENT_PATH_DEF_2965316381";
constexpr char SYS_EPUID[] = "_RSVD_NAME_EVENT_PATH_UID_3623042653";
constexpr char SYS_EPQST[] = "_RSVD_NAME_EVENT_PATH_QST_6329204623";

constexpr char SYS_COOP[] = "_RSVD_NAME_COOP_293173013";

constexpr char SYS_QSTFSM[] = "_RSVD_NAME_QST_FSM_4194347313";

constexpr char SYS_FLAGVAL[] = "_RSVD_NAME_FLAG_VAL_8192362390";

constexpr char SYS_AFRESP[] = "_RSVD_NAME_AFRESP_8368138412597";
constexpr char SYS_GIRESP[] = "_RSVD_NAME_GIRESP_2961748350172";
constexpr char SYS_DELIVERY[] = "_RSVD_NAME_DELIVERY_5639021748316";

constexpr uint32_t SYS_MAXLEVEL = 1024;
constexpr size_t SYS_SUMEXP(uint32_t level) // how much exp is needed to reach level from 0
{
    if(level == 0){
        return 0;
    }

    constexpr size_t a =  100;
    constexpr size_t b =  100;
    constexpr size_t c =  100;
    constexpr size_t d = 1000;
    return a * level * level * level + b * level * level + c * level + d;
}

static_assert(SYS_SUMEXP(SYS_MAXLEVEL    ) <= SIZE_MAX);
static_assert(SYS_SUMEXP(SYS_MAXLEVEL + 1) <= SIZE_MAX);

constexpr std::tuple<uint32_t, size_t, size_t> SYS_LEVEL(size_t exp)
{
    if(const auto maxExp = SYS_SUMEXP(SYS_MAXLEVEL); exp >= maxExp){
        return
        {
            SYS_MAXLEVEL,
            0,
            SYS_SUMEXP(SYS_MAXLEVEL + 1) - maxExp,
        };
    }

    auto levelView = std::views::iota(UINT32_C(0), SYS_MAXLEVEL + 1);
    auto levelIter = std::ranges::upper_bound(levelView, exp, {}, SYS_SUMEXP);

    const auto level = (levelIter == levelView.begin()) ? UINT32_C(0) : (*levelIter - 1);
    const auto base = SYS_SUMEXP(level);

    return
    {
        level,
        exp                   - base,
        SYS_SUMEXP(level + 1) - base,
    };
}
