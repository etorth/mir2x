#pragma once
#include <bit>
#include <cstdint>
#include <unordered_map>
#include "msgf.hpp"
#include "staticbuffer.hpp"
#include "actionnode.hpp"

enum SMType: uint8_t
{
    SM_NONE_0 = 0,
    SM_BEGIN  = 1,
    SM_OK     = 1,
    SM_ERROR,
    SM_PING,
    SM_UID,
    SM_LOGINOK,
    SM_LOGINERROR,
    SM_CREATEACCOUNTOK,
    SM_CREATEACCOUNTERROR,
    SM_CHANGEPASSWORDOK,
    SM_CHANGEPASSWORDERROR,
    SM_QUERYCHAROK,
    SM_QUERYCHARERROR,
    SM_CREATECHAROK,
    SM_CREATECHARERROR,
    SM_CREATECHATGROUP,
    SM_ADDFRIENDACCEPTED,
    SM_ADDFRIENDREJECTED,
    SM_DELETECHAROK,
    SM_DELETECHARERROR,
    SM_ONLINEOK,
    SM_LOGOUTOK,
    SM_ONLINEERROR,
    SM_STARTGAMESCENE,
    SM_PLAYERCONFIG,
    SM_FRIENDLIST,
    SM_LEARNEDMAGICLIST,
    SM_PLAYERWLDESP,
    SM_ACTION,
    SM_CORECORD,
    SM_HEALTH,
    SM_NEXTSTRIKE,
    SM_NOTIFYDEAD,
    SM_DEADFADEOUT,
    SM_EXP,
    SM_BUFF,
    SM_BUFFIDLIST,
    SM_MISS,
    SM_CASTMAGIC,
    SM_OFFLINE,
    SM_PICKUPERROR,
    SM_REMOVEGROUNDITEM,
    SM_NPCXMLLAYOUT,
    SM_NPCSELL,
    SM_NPCERROR,
    SM_STARTINVOP,
    SM_STARTINPUT,
    SM_GOLD,
    SM_INVOPCOST,
    SM_STRIKEGRID,
    SM_SELLITEMLIST,
    SM_TEXT,
    SM_PARTEXT,
    SM_BUILDVERSION,
    SM_INVENTORY,
    SM_BELT,
    SM_UPDATEITEM,
    SM_REMOVEITEM,
    SM_REMOVESECUREDITEM,
    SM_BUYSUCCEED,
    SM_BUYERROR,
    SM_GROUNDITEMIDLIST,
    SM_GROUNDFIREWALLLIST,
    SM_SAFEZONELIST,
    SM_EQUIPWEAR,
    SM_EQUIPWEARERROR,
    SM_GRABWEAR,
    SM_GRABWEARERROR,
    SM_EQUIPBELT,
    SM_EQUIPBELTERROR,
    SM_GRABBELT,
    SM_GRABBELTERROR,
    SM_WEARITEMDURATION,
    SM_SHOWSECUREDITEMLIST,
    SM_PLAYERTEAMLEADER,
    SM_TEAMMEMBERLIST,
    SM_TEAMCANDIDATE,
    SM_TEAMERROR,
    SM_TEAMINFO,
    SM_QUESTDESPUPDATE,
    SM_QUESTDESPLIST,
    SM_CHATMESSAGELIST,
    SM_PLAYERSAY,
    SM_PLAYERBROADCAST,
    SM_RANKINGLIST,
    SM_CLAIMDELIVERYERROR,
    SM_AUCTIONITEMLIST,
    SM_AUCTIONREGISTERERROR,
    SM_AUCTIONBUYERROR,
    SM_AUCTIONUNREGISTERERROR,
    SM_QUERYCHATPEERLISTOK,
    SM_QUERYCHATMESSAGEOK,
    SM_CHATMESSAGEOK,
    SM_ADDFRIENDOK,
    SM_CREATECHATGROUPOK,
    SM_REQUESTDIRECTTRADE,
    SM_STARTDIRECTTRADE,
    SM_UPDATEDIRECTTRADE,
    SM_COMPLETEDIRECTTRADE,
    SM_CLOSEDIRECTTRADE,
    SM_DIRECTTRADEERROR,
    SM_CODISAPPEAR,
    SM_REVIVE,
    SM_VIEWRANGE,
    SM_CONAME,
    SM_STALL,
    SM_STALLERROR,
    SM_PLAYERSTALL,
    SM_QUERYSTALLOK,
    SM_PLAYERGUILD,
    SM_GUILDERROR,
    SM_GUILDINFO,
    SM_GUILDCHAT,
    SM_GUILDWARLIST,
    SM_PLAYERHORSE,
    SM_MOUNTERROR,
    SM_SERVERSTOPPING,
    SM_STOPSERVERERROR,
    SM_SERVERSTATUS,
    SM_SERVERSTATUSERROR,
    SM_SETLANDISCOVERABLEERROR,
    SM_END,
};

static_assert(SM_END < 128);

// messages are sent as raw memory, don't use bitfields
// MinGW gcc uses -mms-bitfields by default and with pack(1) lays out bitfields differently from other compilers
#pragma pack(push, 1)

struct SMPing
{
    uint32_t Tick;
};

struct SMUID
{
    uint64_t uid;
};

struct SMLoginError
{
    uint8_t error;
};

struct SMCreateAccountError
{
    uint32_t error;
};

struct SMChangePasswordError
{
    uint32_t error;
};

struct SMQueryCharOK
{
    StaticBuffer<SYS_NAMESIZE> name;
    uint8_t gender;
    uint8_t job;
    uint64_t exp;
};

struct SMQueryCharError
{
    uint8_t error;
};

struct SMCreateCharError
{
    uint8_t error;
};

struct SMDeleteCharError
{
    uint8_t error;
};

struct SMOnlineOK
{
    uint64_t uid;
    StaticBuffer<128> name;

    uint8_t gender;
    uint8_t job;

    uint64_t mapUID;
    ActionNode action;
};

struct SMOnlineError
{
    uint8_t error;
};

struct SMAction
{
    uint8_t flags;
    uint64_t pbc; // pullback count

    uint64_t UID;
    uint64_t masterUID; // client creates monster with it
    uint64_t mapUID;

    ActionNode action;
};

struct SMCORecord
{
    uint8_t flags;
    uint64_t UID;
    uint64_t mapUID;

    ActionNode action;

    struct _SMCORecord_Monster
    {
        uint32_t MonsterID;
        uint64_t masterUID;
    };

    struct _SMCORecord_Player
    {
        uint8_t gender;
        uint8_t job;
        uint8_t teamLeader;
        uint8_t stall;
        uint8_t horse;
        uint32_t Level;
    };

    struct _SMCORecord_NPC
    {
        uint32_t NPCID;
    };

    union
    {
        _SMCORecord_Monster Monster;
        _SMCORecord_Player  Player;
        _SMCORecord_NPC     NPC;
    };
};

struct SMNotifyDead
{
    uint64_t UID;
};

struct SMDeadFadeOut
{
    uint64_t UID;
    uint64_t mapUID;

    uint32_t X;
    uint32_t Y;
};

struct SMExp
{
    uint64_t exp;
};

struct SMBuff
{
    uint64_t uid;
    uint32_t type;
    uint32_t state;
};

struct SMMiss
{
    uint64_t UID;
};

struct SMCastMagic
{
    uint64_t UID;
    uint64_t mapUID;

    uint8_t Magic;
    uint8_t MagicParam;
    uint8_t Speed;
    uint8_t Direction;

    uint16_t X;
    uint16_t Y;
    uint16_t AimX;
    uint16_t AimY;
    uint64_t AimUID;
};

struct SMOffline
{
    uint64_t UID;
    uint64_t mapUID;
};

struct SMCODisappear
{
    uint64_t UID;
    uint64_t mapUID; // observer's map, not the disappearing CO's destination map
};

struct SMRevive
{
    uint64_t mapUID;
    uint32_t x;
    uint32_t y;
    uint16_t direction;
};

struct SMViewRange
{
    uint8_t viewRange;
};

struct SMPickUpError
{
    uint32_t failedItemID;
};

struct SMRemoveGroundItem
{
    uint16_t X;
    uint16_t Y;
    uint32_t ID;
    uint32_t DBID;
};

struct SMGold
{
    uint64_t gold;
};

struct SMInvOpCost
{
    uint32_t invOp;
    uint32_t itemID;
    uint32_t seqID;
    uint32_t cost;
};

struct SMStrikeGrid
{
    uint32_t x;
    uint32_t y;
};

struct SMBuildVersion
{
    StaticBuffer<128> version;
};

struct SMRemoveItem
{
    uint32_t itemID;
    uint32_t  seqID;
    uint16_t  count;
};

struct SMRemoveSecuredItem
{
    uint32_t itemID;
    uint32_t  seqID;
};

struct SMBuySucceed
{
    uint64_t npcUID;
    uint32_t itemID;
    uint32_t  seqID;
};

struct SMBuyError
{
    uint64_t npcUID;
    uint32_t itemID;
    uint32_t  seqID;
    uint16_t  error;
};

struct SMEquipWearError
{
    uint32_t itemID;
    uint32_t  seqID;
    uint16_t  error;
};

struct SMGrabWearError
{
    uint16_t error;
};

struct SMEquipBeltError
{
    uint32_t itemID;
    uint32_t  seqID;
    uint16_t  error;
};

struct SMGrabBeltError
{
    uint16_t error;
};

// only sent to the owner
// durability doesn't change how the wear item looks, no need to notify in-view players
struct SMWearItemDuration
{
    uint32_t wltype;
    uint32_t duration[2];
};

struct SMPlayerTeamLeader
{
    uint64_t uid;
    uint8_t  teamLeader;
};

struct SMTeamMemberLeft
{
    uint64_t uid;
};

struct SMTeamError
{
    uint8_t error;
};

struct SMRequestDirectTrade
{
    uint64_t uid;
    StaticBuffer<SYS_NAMESIZE> name;
};

struct SMStartDirectTrade
{
    uint64_t uid;
    StaticBuffer<SYS_NAMESIZE> name;
};

struct SMCompleteDirectTrade
{
    uint64_t uid;
};

struct SMCloseDirectTrade
{
    uint64_t uid;
};

struct SMDirectTradeError
{
    uint8_t error;
};

struct SMStallError
{
    uint8_t error;
};

struct SMPlayerStall
{
    uint64_t uid;
    uint8_t  selling;
};

struct SMPlayerHorse
{
    uint64_t uid;
    uint8_t  horse; // HORSE_NONE if not riding
};

struct SMMountError
{
    uint8_t error;
};

struct SMStopServerError
{
    uint8_t error; // StopServerErrorType
};

struct SMServerStatusError
{
    uint8_t error; // ServerStatusErrorType
};

struct SMSetLanDiscoverableError
{
    uint8_t error; // LanDiscoverableErrorType
};

struct SMNPCError
{
    uint8_t error;
};

struct SMPlayerSay
{
    uint64_t uid;
    char content[128];
};

struct SMPlayerBroadcast
{
    uint64_t uid;
    char content[128];
};

struct SMClaimDeliveryError
{
    uint8_t error;
};

struct SMAuctionRegisterError
{
    uint8_t error;
};

struct SMAuctionBuyError
{
    uint8_t error;
};

struct SMAuctionUnregisterError
{
    uint8_t error;
};

struct SMGuildError
{
    uint8_t error;
};

struct SMGuildChat
{
    uint64_t uid;
    StaticBuffer<SYS_NAMESIZE> name;
    char content[128];
};

#pragma pack(pop)

namespace
{
    inline const auto _RSVD_severmsg_attribute_list = []
    {
        std::array<std::unique_ptr<const msgf::MsgAttribute>, std::min<size_t>(SM_END, 128)> result;
#define _RSVD_register_servermsg(type, ...) result.at(type) = std::make_unique<msgf::MsgAttribute>(#type, __VA_ARGS__)

        //  0    :       empty
        //  1    :   not empty,     fixed size,     compressed
        //  2    :   not empty,     fixed size, not compressed
        //  3    : maybe empty, not fixed size, not compressed
        _RSVD_register_servermsg(SM_NONE_0,                  0                                  );
        _RSVD_register_servermsg(SM_OK,                      0                                  );
        _RSVD_register_servermsg(SM_ERROR,                   0                                  );
        _RSVD_register_servermsg(SM_PING,                    2, sizeof(SMPing)                  );
        _RSVD_register_servermsg(SM_UID,                     2, sizeof(SMUID)                   );
        _RSVD_register_servermsg(SM_LOGINOK,                 0                                  );
        _RSVD_register_servermsg(SM_LOGINERROR,              1, sizeof(SMLoginError)            );
        _RSVD_register_servermsg(SM_CREATEACCOUNTOK,         0                                  );
        _RSVD_register_servermsg(SM_CREATEACCOUNTERROR,      1, sizeof(SMCreateAccountError)    );
        _RSVD_register_servermsg(SM_CHANGEPASSWORDOK,        0                                  );
        _RSVD_register_servermsg(SM_CHANGEPASSWORDERROR,     1, sizeof(SMChangePasswordError)   );
        _RSVD_register_servermsg(SM_CREATECHAROK,            0                                  );
        _RSVD_register_servermsg(SM_CREATECHARERROR,         1, sizeof(SMCreateCharError)       );
        _RSVD_register_servermsg(SM_CREATECHATGROUP,         3                                  );
        _RSVD_register_servermsg(SM_ADDFRIENDACCEPTED,       3                                  );
        _RSVD_register_servermsg(SM_ADDFRIENDREJECTED,       3                                  );
        _RSVD_register_servermsg(SM_DELETECHAROK,            0                                  );
        _RSVD_register_servermsg(SM_DELETECHARERROR,         1, sizeof(SMDeleteCharError)       );
        _RSVD_register_servermsg(SM_ONLINEOK,                1, sizeof(SMOnlineOK)              );
        _RSVD_register_servermsg(SM_LOGOUTOK,                0                                  );
        _RSVD_register_servermsg(SM_ONLINEERROR,             1, sizeof(SMOnlineError)           );
        _RSVD_register_servermsg(SM_STARTGAMESCENE,          3                                  );
        _RSVD_register_servermsg(SM_PLAYERCONFIG,            3                                  );
        _RSVD_register_servermsg(SM_FRIENDLIST,              3                                  );
        _RSVD_register_servermsg(SM_LEARNEDMAGICLIST,        3                                  );
        _RSVD_register_servermsg(SM_QUERYCHAROK,             1, sizeof(SMQueryCharOK)           );
        _RSVD_register_servermsg(SM_QUERYCHARERROR,          1, sizeof(SMQueryCharError)        );
        _RSVD_register_servermsg(SM_PLAYERWLDESP,            3                                  );
        _RSVD_register_servermsg(SM_ACTION,                  1, sizeof(SMAction)                );
        _RSVD_register_servermsg(SM_CORECORD,                1, sizeof(SMCORecord)              );
        _RSVD_register_servermsg(SM_HEALTH,                  3                                  );
        _RSVD_register_servermsg(SM_NEXTSTRIKE,              0                                  );
        _RSVD_register_servermsg(SM_NOTIFYDEAD,              1, sizeof(SMNotifyDead)            );
        _RSVD_register_servermsg(SM_DEADFADEOUT,             1, sizeof(SMDeadFadeOut)           );
        _RSVD_register_servermsg(SM_EXP,                     1, sizeof(SMExp)                   );
        _RSVD_register_servermsg(SM_BUFF,                    1, sizeof(SMBuff)                  );
        _RSVD_register_servermsg(SM_BUFFIDLIST,              3                                  );
        _RSVD_register_servermsg(SM_MISS,                    1, sizeof(SMMiss)                  );
        _RSVD_register_servermsg(SM_CASTMAGIC,               1, sizeof(SMCastMagic)             );
        _RSVD_register_servermsg(SM_OFFLINE,                 1, sizeof(SMOffline)               );
        _RSVD_register_servermsg(SM_CODISAPPEAR,             1, sizeof(SMCODisappear)           );
        _RSVD_register_servermsg(SM_REVIVE,                  1, sizeof(SMRevive)                );
        _RSVD_register_servermsg(SM_VIEWRANGE,               1, sizeof(SMViewRange)             );
        _RSVD_register_servermsg(SM_PICKUPERROR,             1, sizeof(SMPickUpError)           );
        _RSVD_register_servermsg(SM_REMOVEGROUNDITEM,        1, sizeof(SMRemoveGroundItem)      );
        _RSVD_register_servermsg(SM_NPCXMLLAYOUT,            3                                  );
        _RSVD_register_servermsg(SM_NPCSELL,                 3                                  );
        _RSVD_register_servermsg(SM_NPCERROR,                1, sizeof(SMNPCError)              );
        _RSVD_register_servermsg(SM_STARTINVOP,              3                                  );
        _RSVD_register_servermsg(SM_STARTINPUT,              3                                  );
        _RSVD_register_servermsg(SM_GOLD,                    1, sizeof(SMGold)                  );
        _RSVD_register_servermsg(SM_INVOPCOST,               1, sizeof(SMInvOpCost)             );
        _RSVD_register_servermsg(SM_STRIKEGRID,              1, sizeof(SMStrikeGrid)            );
        _RSVD_register_servermsg(SM_SELLITEMLIST,            3                                  );
        _RSVD_register_servermsg(SM_TEXT,                    3                                  );
        _RSVD_register_servermsg(SM_PARTEXT,                 3                                  );
        _RSVD_register_servermsg(SM_CONAME,                  3                                  );
        _RSVD_register_servermsg(SM_PLAYERTEAMLEADER,        1, sizeof(SMPlayerTeamLeader)      );
        _RSVD_register_servermsg(SM_BUILDVERSION,            1, sizeof(SMBuildVersion)          );
        _RSVD_register_servermsg(SM_INVENTORY,               3                                  );
        _RSVD_register_servermsg(SM_BELT,                    3                                  );
        _RSVD_register_servermsg(SM_UPDATEITEM,              3                                  );
        _RSVD_register_servermsg(SM_REMOVEITEM,              1, sizeof(SMRemoveItem)            );
        _RSVD_register_servermsg(SM_REMOVESECUREDITEM,       1, sizeof(SMRemoveSecuredItem)     );
        _RSVD_register_servermsg(SM_BUYSUCCEED,              1, sizeof(SMBuySucceed)            );
        _RSVD_register_servermsg(SM_BUYERROR,                1, sizeof(SMBuyError)              );
        _RSVD_register_servermsg(SM_GROUNDITEMIDLIST,        3                                  );
        _RSVD_register_servermsg(SM_GROUNDFIREWALLLIST,      3                                  );
        _RSVD_register_servermsg(SM_SAFEZONELIST,            3                                  );
        _RSVD_register_servermsg(SM_EQUIPWEAR,               3                                  );
        _RSVD_register_servermsg(SM_EQUIPWEARERROR,          1, sizeof(SMEquipWearError)        );
        _RSVD_register_servermsg(SM_GRABWEAR,                3                                  );
        _RSVD_register_servermsg(SM_GRABWEARERROR,           1, sizeof(SMGrabWearError)         );
        _RSVD_register_servermsg(SM_EQUIPBELT,               3                                  );
        _RSVD_register_servermsg(SM_EQUIPBELTERROR,          1, sizeof(SMEquipBeltError)        );
        _RSVD_register_servermsg(SM_GRABBELT,                3                                  );
        _RSVD_register_servermsg(SM_GRABBELTERROR,           1, sizeof(SMGrabBeltError)         );
        _RSVD_register_servermsg(SM_WEARITEMDURATION,        1, sizeof(SMWearItemDuration)      );
        _RSVD_register_servermsg(SM_SHOWSECUREDITEMLIST,     3                                  );
        _RSVD_register_servermsg(SM_TEAMMEMBERLIST,          3                                  );
        _RSVD_register_servermsg(SM_TEAMCANDIDATE,           3                                  );
        _RSVD_register_servermsg(SM_TEAMERROR,               1, sizeof(SMTeamError)             );
        _RSVD_register_servermsg(SM_TEAMINFO,                3                                  );
        _RSVD_register_servermsg(SM_QUESTDESPUPDATE,         3                                  );
        _RSVD_register_servermsg(SM_QUESTDESPLIST,           3                                  );
        _RSVD_register_servermsg(SM_CHATMESSAGELIST,         3                                  );
        _RSVD_register_servermsg(SM_PLAYERSAY,               1, sizeof(SMPlayerSay)             );
        _RSVD_register_servermsg(SM_PLAYERBROADCAST,         1, sizeof(SMPlayerBroadcast)       );
        _RSVD_register_servermsg(SM_RANKINGLIST,             3                                  );
        _RSVD_register_servermsg(SM_CLAIMDELIVERYERROR,      1, sizeof(SMClaimDeliveryError)    );
        _RSVD_register_servermsg(SM_AUCTIONITEMLIST,         3                                  );
        _RSVD_register_servermsg(SM_AUCTIONREGISTERERROR,    1, sizeof(SMAuctionRegisterError)  );
        _RSVD_register_servermsg(SM_AUCTIONBUYERROR,         1, sizeof(SMAuctionBuyError)       );
        _RSVD_register_servermsg(SM_AUCTIONUNREGISTERERROR,  1, sizeof(SMAuctionUnregisterError));
        _RSVD_register_servermsg(SM_QUERYCHATPEERLISTOK,     3                                  );
        _RSVD_register_servermsg(SM_QUERYCHATMESSAGEOK,      3                                  );
        _RSVD_register_servermsg(SM_CHATMESSAGEOK,           3                                  );
        _RSVD_register_servermsg(SM_ADDFRIENDOK,             3                                  );
        _RSVD_register_servermsg(SM_CREATECHATGROUPOK,       3                                  );
        _RSVD_register_servermsg(SM_REQUESTDIRECTTRADE,      1, sizeof(SMRequestDirectTrade)    );
        _RSVD_register_servermsg(SM_STARTDIRECTTRADE,        1, sizeof(SMStartDirectTrade)      );
        _RSVD_register_servermsg(SM_UPDATEDIRECTTRADE,       3                                  );
        _RSVD_register_servermsg(SM_COMPLETEDIRECTTRADE,     1, sizeof(SMCompleteDirectTrade)   );
        _RSVD_register_servermsg(SM_CLOSEDIRECTTRADE,        1, sizeof(SMCloseDirectTrade)      );
        _RSVD_register_servermsg(SM_DIRECTTRADEERROR,        1, sizeof(SMDirectTradeError)      );
        _RSVD_register_servermsg(SM_STALL,                   3                                  );
        _RSVD_register_servermsg(SM_STALLERROR,              1, sizeof(SMStallError)            );
        _RSVD_register_servermsg(SM_PLAYERSTALL,             1, sizeof(SMPlayerStall)           );
        _RSVD_register_servermsg(SM_QUERYSTALLOK,            3                                  );
        _RSVD_register_servermsg(SM_PLAYERGUILD,             3                                  );
        _RSVD_register_servermsg(SM_GUILDERROR,              1, sizeof(SMGuildError)            );
        _RSVD_register_servermsg(SM_GUILDINFO,               3                                  );
        _RSVD_register_servermsg(SM_GUILDCHAT,               1, sizeof(SMGuildChat)             );
        _RSVD_register_servermsg(SM_GUILDWARLIST,            3                                  );
        _RSVD_register_servermsg(SM_PLAYERHORSE,             1, sizeof(SMPlayerHorse)           );
        _RSVD_register_servermsg(SM_MOUNTERROR,              1, sizeof(SMMountError)            );
        _RSVD_register_servermsg(SM_SERVERSTOPPING,          0                                  );
        _RSVD_register_servermsg(SM_STOPSERVERERROR,         1, sizeof(SMStopServerError)       );
        _RSVD_register_servermsg(SM_SERVERSTATUS,            3                                  );
        _RSVD_register_servermsg(SM_SERVERSTATUSERROR,       1, sizeof(SMServerStatusError)     );
        _RSVD_register_servermsg(SM_SETLANDISCOVERABLEERROR, 1, sizeof(SMSetLanDiscoverableError));

#undef _RSVD_register_servermsg
        return result;
    }();
}

class ServerMsg final: public msgf::MsgBase
{
    public:
        ServerMsg(uint8_t argHeadCode)
            : MsgBase(argHeadCode)
        {}

    private:
        const msgf::MsgAttribute &getAttribute() const override
        {
            if(const auto attPtr = _RSVD_severmsg_attribute_list[headCode()].get()){
                return *attPtr;
            }
            else{
                throw fflpanic("message not registered: {:02d}", (int)(headCode()));
            }
        }

    public:
        static const msgf::MsgAttribute *headCodeValid(uint8_t argHeadCode)
        {
            return _RSVD_severmsg_attribute_list[argHeadCode & 0x7f].get();
        }

    public:
        template<typename T> static T conv(const uint8_t *buf, size_t bufLen = 0)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            static_assert(std::endian::native == std::endian::little);

            if(bufLen && bufLen != sizeof(T)){
                throw fflpanic("invalid buffer length");
            }

            T t;
            std::memcpy(&t, buf, sizeof(t));
            return t;
        }
};
