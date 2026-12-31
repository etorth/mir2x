#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <unordered_map>
#include "msgf.hpp"
#include "stdf.hpp"
#include "staticbuffer.hpp"
#include "actionnode.hpp"
#include "staticvector.hpp"
#include "totype.hpp"

enum CMType: uint8_t
{
    // CM_NONE already used on windows
    // outside of this file use zero directly for invalid value
    CM_NONE_0 = 0,
    CM_BEGIN  = 1,
    CM_PING   = 1,
    CM_LOGIN,
    CM_QUERYCHAR,
    CM_CREATECHAR,
    CM_DELETECHAR,
    CM_CHANGEPASSWORD,
    CM_ONLINE,
    CM_ACTION,
    CM_SETMAGICKEY,
    CM_SETRUNTIMECONFIG,
    CM_QUERYCORECORD,
    CM_QUERYCONAME,
    CM_REQUESTADDHEALTH,
    CM_REQUESTADDEXP,
    CM_REQUESTDIE,
    CM_REQUESTREVIVE,
    CM_REQUESTLOGOUT,
    CM_REQUESTHOSTOFFLINE,
    CM_REQUESTKILLPETS,
    CM_REQUESTRETRIEVESECUREDITEM,
    CM_REQUESTSPACEMOVE,
    CM_REQUESTMAGICDAMAGE,
    CM_PICKUP,
    CM_QUERYBASEMAPUID,
    CM_QUERYGOLD,
    CM_QUERYUIDBUFF,
    CM_QUERYPLAYERWLDESP,
    CM_QUERYCHATPEERLIST,
    CM_QUERYCHATMESSAGE,
    CM_CREATECHATGROUP,
    CM_CREATEACCOUNT,
    CM_NPCEVENT,
    CM_QUERYSELLITEMLIST,
    CM_DROPITEM,
    CM_CONSUMEITEM,
    CM_MAKEITEM,
    CM_BUY,
    CM_ADDFRIEND,
    CM_ACCEPTADDFRIEND,
    CM_REJECTADDFRIEND,
    CM_BLOCKPLAYER,
    CM_CHATMESSAGE,
    CM_PLAYERSAY,
    CM_PLAYERBROADCAST,
    CM_REQUESTEQUIPWEAR,
    CM_REQUESTGRABWEAR,
    CM_REQUESTEQUIPBELT,
    CM_REQUESTGRABBELT,
    CM_REQUESTCONSUMEBELT,
    CM_REQUESTJOINTEAM,
    CM_REQUESTLEAVETEAM,
    CM_CREATETEAM,
    CM_SETTEAMREQUIREMENT,
    CM_QUERYTEAMINFO,
    CM_TRANSFERTEAMLEADER,
    CM_SETFOLLOWTEAMLEADER,
    CM_REQUESTLATESTCHATMESSAGE,
    CM_QUERYRANKING,
    CM_CLAIMDELIVERY,
    CM_QUERYAUCTIONITEMLIST,
    CM_REGISTERAUCTIONITEM,
    CM_BUYAUCTIONITEM,
    CM_UNREGISTERAUCTIONITEM,
    CM_REQUESTDIRECTTRADE,
    CM_RESPONDDIRECTTRADE,
    CM_UPDATEDIRECTTRADE,
    CM_COMMITDIRECTTRADE,
    CM_CANCELDIRECTTRADE,
    CM_ADDSTALLITEM,
    CM_REMOVESTALLITEM,
    CM_STARTSTALL,
    CM_CLOSESTALL,
    CM_QUERYSTALL,
    CM_BUYSTALLITEM,
    CM_QUERYPLAYERGUILD,
    CM_INVITEGUILDMEMBER,
    CM_RESPONDGUILDINVITE,
    CM_LEAVEGUILD,
    CM_KICKGUILDMEMBER,
    CM_TRANSFERGUILDLEADER,
    CM_DISBANDGUILD,
    CM_QUERYGUILDINFO,
    CM_SETGUILDNOTICE,
    CM_SETGUILDMEMBERTITLE,
    CM_GUILDCHAT,
    CM_CLIENTPLATFORM,
    CM_MOUNT,
    CM_STOPSERVER,
    CM_QUERYSERVERSTATUS,
    CM_SETLANDISCOVERABLE,
    CM_END,
};

static_assert(CM_END < 128);

// messages are sent as raw memory, don't use bitfields
// MinGW gcc uses -mms-bitfields by default and with pack(1) lays out bitfields differently from other compilers
#pragma pack(push, 1)

struct CMPing
{
    uint32_t Tick;
};

struct CMLogin
{
    StaticBuffer<SYS_IDSIZE> id;
    StaticBuffer<SYS_PWDSIZE> password;
};

struct CMSetMagicKey
{
    uint32_t magicID;
    uint8_t key;
};

struct CMCreateChar
{
    StaticBuffer<SYS_NAMESIZE> name;
    uint8_t job;
    uint8_t gender;
};

struct CMDeleteChar
{
    StaticBuffer<SYS_PWDSIZE> password;
};

struct CMAction
{
    uint8_t flags;
    uint64_t pbc; // pullback count

    uint64_t UID;
    uint64_t mapUID;

    ActionNode action;
};

struct CMQueryCORecord
{
    uint64_t AimUID;
};

struct CMRequestAddHealth
{
    int32_t addHP;
    int32_t addMP;
};

struct CMRequestAddExp
{
    uint64_t addExp;
};

struct CMRequestRetrieveSecuredItem
{
    uint32_t itemID;
    uint32_t seqID;
};

struct CMRequestSpaceMove
{
    uint64_t mapUID;
    uint16_t X;
    uint16_t Y;
};

struct CMRequestMagicDamage
{
    uint32_t magicID;
    uint64_t aimUID;
};

struct CMPickUp
{
    uint16_t x;
    uint16_t y;
    uint64_t mapUID;
};

struct CMQueryBaseMapUID
{
    uint32_t mapID;
};

struct CMQueryUIDBuff
{
    uint64_t uid;
};

struct CMQueryCOName
{
    uint64_t uid;
};

struct CMQueryPlayerWLDesp
{
    uint64_t uid;
};

struct CMQueryChatPeerList
{
    StaticBuffer<128> input;
};

struct CMChatMessageHeader
{
    uint64_t toCPID;
    uint8_t  hasRef;
    uint64_t refID;
};

struct CMPlayerSay
{
    char content[128];
};

struct CMPlayerBroadcast
{
    char content[128];
};

struct CMQueryChatMessage
{
    uint64_t msgid;
};

struct CMCreateChatGroup
{
    StaticBuffer<128> name;
    StaticVector<uint32_t, 512> list;
};

struct CMCreateAccount
{
    StaticBuffer<SYS_IDSIZE> id;
    StaticBuffer<SYS_PWDSIZE> password;
};

struct CMChangePassword
{
    StaticBuffer<SYS_IDSIZE> id;
    StaticBuffer<SYS_PWDSIZE> password;
    StaticBuffer<SYS_PWDSIZE> passwordNew;
};

struct CMSetRuntimeConfig
{
    uint16_t type;
    StaticBuffer< 64>   keyBuf; // serialized key tuple: (type, extraKeys...)
    StaticBuffer<256> valueBuf; // serialized value
};

struct CMClientPlatform
{
    uint8_t platform; // PlatformType
};

struct CMMount
{
    uint8_t mount; // 0: dismount, otherwise ride the owned horse
};

struct CMStopServer
{
    StaticBuffer<SYS_ADMINKEYSIZE> adminKey;
};

struct CMQueryServerStatus
{
    StaticBuffer<SYS_ADMINKEYSIZE> adminKey;
};

struct CMSetLanDiscoverable
{
    StaticBuffer<SYS_ADMINKEYSIZE> adminKey;
    uint8_t discoverable; // 0: hide from LAN discovery, 1: reply to LAN discovery requests
};

struct CMNPCEvent
{
    uint64_t uid;

    char path [100];
    char event[100];
    char value[200];

    int16_t valueSize;
};

struct CMQuerySellItemList
{
    uint64_t npcUID;
    uint32_t itemID;
};

struct CMDropItem
{
    uint32_t itemID;
    uint32_t seqID;
    uint16_t count;
};

struct CMConsumeItem
{
    uint32_t itemID;
    uint32_t seqID;
    uint16_t count;
};

struct CMMakeItem
{
    uint32_t itemID;
    uint16_t count;
};

struct CMBuy
{
    uint64_t npcUID;
    uint32_t itemID;
    uint32_t seqID;
    uint64_t count;
};

struct CMAddFriend
{
    uint64_t cpid;
};

struct CMAcceptAddFriend
{
    uint64_t cpid;
};

struct CMRejectAddFriend
{
    uint64_t cpid;
};

struct CMBlockPlayer
{
    uint64_t cpid;
};

struct CMRequestEquipWear
{
    uint32_t itemID;
    uint32_t seqID;
    uint16_t wltype;
};

struct CMRequestGrabWear
{
    uint16_t wltype;
};

struct CMRequestEquipBelt
{
    uint32_t itemID;
    uint32_t seqID;
    uint16_t slot;
};

struct CMRequestGrabBelt
{
    uint16_t slot;
};

struct CMRequestConsumeBelt
{
    uint16_t slot;
};

struct CMRequestJoinTeam
{
    uint64_t uid;
};

struct CMRequestLeaveTeam
{
    uint64_t uid;
};

struct CMQueryTeamInfo
{
    uint64_t uid;
};

struct CMTransferTeamLeader
{
    uint64_t uid;
};

struct CMSetFollowTeamLeader
{
    uint8_t follow;
};

struct CMRequestDirectTrade
{
    uint64_t uid;
};

struct CMRespondDirectTrade
{
    uint64_t uid;
    uint8_t accept;
};

struct CMCommitDirectTrade
{
    uint64_t uid;
};

struct CMCancelDirectTrade
{
    uint64_t uid;
};

struct CMRequestLatestChatMessage
{
    StaticVector<uint64_t, 128> cpidList;

    uint32_t limitCount;
    uint8_t  includeSend;
    uint8_t  includeRecv;
};

struct CMQueryRanking
{
    uint8_t type;
};

struct CMClaimDelivery
{
    StaticBuffer<SYS_DELIVERYRECORDSIZE> record;
};

struct CMQueryAuctionItemList
{
    uint8_t category;
};

struct CMRegisterAuctionItem
{
    uint32_t itemID;
    uint32_t seqID;
    uint64_t price;
    StaticBuffer<SYS_AUCTIONNOTESIZE> note;
};

struct CMBuyAuctionItem
{
    uint64_t auctionID;
};

struct CMUnregisterAuctionItem
{
    uint64_t auctionID;
};

struct CMAddStallItem
{
    uint32_t itemID;
    uint32_t seqID;
    uint64_t price;
};

struct CMRemoveStallItem
{
    uint32_t itemID;
    uint32_t seqID;
};

struct CMStartStall
{
    StaticBuffer<SYS_STALLNAMESIZE> name;
};

struct CMQueryStall
{
    uint32_t dbid;
};

struct CMBuyStallItem
{
    uint32_t sellerDBID;
    uint32_t itemID;
    uint32_t seqID;
    uint64_t count;
    uint64_t price;
};

struct CMQueryPlayerGuild
{
    uint32_t dbid;
};

struct CMInviteGuildMember
{
    StaticBuffer<SYS_NAMESIZE> name;
};

struct CMRespondGuildInvite
{
    uint32_t guildID;
    uint8_t accept;
};

struct CMKickGuildMember
{
    uint32_t dbid;
};

struct CMTransferGuildLeader
{
    uint32_t dbid;
};

struct CMSetGuildNotice
{
    StaticBuffer<SYS_GUILDNOTICESIZE> notice;
};

struct CMSetGuildMemberTitle
{
    uint32_t dbid;
    StaticBuffer<SYS_GUILDTITLESIZE> title;
};

struct CMGuildChat
{
    char content[128];
};

#pragma pack(pop)

// I was using class name ClientMessage
// unfortunately this name has been taken by Xlib
// and ClientMessage seems like a real message but actually this class only give general information

namespace
{
    inline const auto _RSVD_clientmsg_attribute_list = []
    {
        std::array<std::unique_ptr<const msgf::MsgAttribute>, std::min<size_t>(CM_END, 128)> result;
#define _RSVD_register_clientmsg(type, ...) result.at(type) = std::make_unique<msgf::MsgAttribute>(#type, __VA_ARGS__)

        //  0    :       empty
        //  1    :   not empty,     fixed size,     compressed
        //  2    :   not empty,     fixed size, not compressed
        //  3    : maybe empty, not fixed size, not compressed
        _RSVD_register_clientmsg(CM_NONE_0,                     0                                      );
        _RSVD_register_clientmsg(CM_PING,                       2, sizeof(CMPing)                      );
        _RSVD_register_clientmsg(CM_LOGIN,                      1, sizeof(CMLogin)                     );
        _RSVD_register_clientmsg(CM_QUERYCHAR,                  0                                      );
        _RSVD_register_clientmsg(CM_CREATECHAR,                 1, sizeof(CMCreateChar)                );
        _RSVD_register_clientmsg(CM_DELETECHAR,                 1, sizeof(CMDeleteChar)                );
        _RSVD_register_clientmsg(CM_ONLINE,                     0                                      );
        _RSVD_register_clientmsg(CM_ACTION,                     1, sizeof(CMAction)                    );
        _RSVD_register_clientmsg(CM_SETMAGICKEY,                1, sizeof(CMSetMagicKey)               );
        _RSVD_register_clientmsg(CM_QUERYCORECORD,              1, sizeof(CMQueryCORecord)             );
        _RSVD_register_clientmsg(CM_QUERYCONAME,                1, sizeof(CMQueryCOName)               );
        _RSVD_register_clientmsg(CM_REQUESTADDHEALTH,           1, sizeof(CMRequestAddHealth)          );
        _RSVD_register_clientmsg(CM_REQUESTADDEXP,              1, sizeof(CMRequestAddExp)             );
        _RSVD_register_clientmsg(CM_REQUESTDIE,                 0                                      );
        _RSVD_register_clientmsg(CM_REQUESTREVIVE,              0                                      );
        _RSVD_register_clientmsg(CM_REQUESTLOGOUT,              0                                      );
        _RSVD_register_clientmsg(CM_REQUESTHOSTOFFLINE,         0                                      );
        _RSVD_register_clientmsg(CM_REQUESTKILLPETS,            0                                      );
        _RSVD_register_clientmsg(CM_REQUESTRETRIEVESECUREDITEM, 1, sizeof(CMRequestRetrieveSecuredItem));
        _RSVD_register_clientmsg(CM_REQUESTSPACEMOVE,           1, sizeof(CMRequestSpaceMove)          );
        _RSVD_register_clientmsg(CM_REQUESTMAGICDAMAGE,         1, sizeof(CMRequestMagicDamage)        );
        _RSVD_register_clientmsg(CM_PICKUP,                     1, sizeof(CMPickUp)                    );
        _RSVD_register_clientmsg(CM_QUERYBASEMAPUID,            1, sizeof(CMQueryBaseMapUID)           );
        _RSVD_register_clientmsg(CM_QUERYGOLD,                  0                                      );
        _RSVD_register_clientmsg(CM_QUERYUIDBUFF,               1, sizeof(CMQueryUIDBuff)              );
        _RSVD_register_clientmsg(CM_QUERYPLAYERWLDESP,          1, sizeof(CMQueryPlayerWLDesp)         );
        _RSVD_register_clientmsg(CM_QUERYCHATPEERLIST,          1, sizeof(CMQueryChatPeerList)         );
        _RSVD_register_clientmsg(CM_QUERYCHATMESSAGE,           1, sizeof(CMQueryChatMessage)          );
        _RSVD_register_clientmsg(CM_CREATECHATGROUP,            1, sizeof(CMCreateChatGroup)           );
        _RSVD_register_clientmsg(CM_CREATEACCOUNT,              1, sizeof(CMCreateAccount)             );
        _RSVD_register_clientmsg(CM_CHANGEPASSWORD,             1, sizeof(CMChangePassword)            );
        _RSVD_register_clientmsg(CM_SETRUNTIMECONFIG,           1, sizeof(CMSetRuntimeConfig)          );
        _RSVD_register_clientmsg(CM_NPCEVENT,                   1, sizeof(CMNPCEvent)                  );
        _RSVD_register_clientmsg(CM_QUERYSELLITEMLIST,          1, sizeof(CMQuerySellItemList)         );
        _RSVD_register_clientmsg(CM_DROPITEM,                   1, sizeof(CMDropItem)                  );
        _RSVD_register_clientmsg(CM_CONSUMEITEM,                1, sizeof(CMConsumeItem)               );
        _RSVD_register_clientmsg(CM_MAKEITEM,                   1, sizeof(CMMakeItem)                  );
        _RSVD_register_clientmsg(CM_BUY,                        1, sizeof(CMBuy)                       );
        _RSVD_register_clientmsg(CM_ADDFRIEND,                  1, sizeof(CMAddFriend)                 );
        _RSVD_register_clientmsg(CM_ACCEPTADDFRIEND,            1, sizeof(CMAcceptAddFriend)           );
        _RSVD_register_clientmsg(CM_REJECTADDFRIEND,            1, sizeof(CMRejectAddFriend)           );
        _RSVD_register_clientmsg(CM_BLOCKPLAYER,                1, sizeof(CMBlockPlayer)               );
        _RSVD_register_clientmsg(CM_CHATMESSAGE,                3                                      );
        _RSVD_register_clientmsg(CM_PLAYERSAY,                  1, sizeof(CMPlayerSay)                 );
        _RSVD_register_clientmsg(CM_PLAYERBROADCAST,            1, sizeof(CMPlayerBroadcast)           );
        _RSVD_register_clientmsg(CM_REQUESTEQUIPWEAR,           1, sizeof(CMRequestEquipWear)          );
        _RSVD_register_clientmsg(CM_REQUESTGRABWEAR,            1, sizeof(CMRequestGrabWear)           );
        _RSVD_register_clientmsg(CM_REQUESTEQUIPBELT,           1, sizeof(CMRequestEquipBelt)          );
        _RSVD_register_clientmsg(CM_REQUESTGRABBELT,            1, sizeof(CMRequestGrabBelt)           );
        _RSVD_register_clientmsg(CM_REQUESTCONSUMEBELT,         1, sizeof(CMRequestConsumeBelt)        );
        _RSVD_register_clientmsg(CM_REQUESTJOINTEAM,            1, sizeof(CMRequestJoinTeam)           );
        _RSVD_register_clientmsg(CM_REQUESTLEAVETEAM,           1, sizeof(CMRequestLeaveTeam)          );
        _RSVD_register_clientmsg(CM_CREATETEAM,                 3                                      );
        _RSVD_register_clientmsg(CM_SETTEAMREQUIREMENT,         3                                      );
        _RSVD_register_clientmsg(CM_QUERYTEAMINFO,              1, sizeof(CMQueryTeamInfo)             );
        _RSVD_register_clientmsg(CM_TRANSFERTEAMLEADER,         1, sizeof(CMTransferTeamLeader)        );
        _RSVD_register_clientmsg(CM_SETFOLLOWTEAMLEADER,        1, sizeof(CMSetFollowTeamLeader)       );
        _RSVD_register_clientmsg(CM_REQUESTLATESTCHATMESSAGE,   1, sizeof(CMRequestLatestChatMessage)  );
        _RSVD_register_clientmsg(CM_QUERYRANKING,               2, sizeof(CMQueryRanking)              );
        _RSVD_register_clientmsg(CM_CLAIMDELIVERY,              1, sizeof(CMClaimDelivery)             );
        _RSVD_register_clientmsg(CM_QUERYAUCTIONITEMLIST,       2, sizeof(CMQueryAuctionItemList)      );
        _RSVD_register_clientmsg(CM_REGISTERAUCTIONITEM,        1, sizeof(CMRegisterAuctionItem)       );
        _RSVD_register_clientmsg(CM_BUYAUCTIONITEM,             1, sizeof(CMBuyAuctionItem)            );
        _RSVD_register_clientmsg(CM_UNREGISTERAUCTIONITEM,      1, sizeof(CMUnregisterAuctionItem)     );
        _RSVD_register_clientmsg(CM_REQUESTDIRECTTRADE,         1, sizeof(CMRequestDirectTrade)        );
        _RSVD_register_clientmsg(CM_RESPONDDIRECTTRADE,         1, sizeof(CMRespondDirectTrade)        );
        _RSVD_register_clientmsg(CM_UPDATEDIRECTTRADE,          3                                      );
        _RSVD_register_clientmsg(CM_COMMITDIRECTTRADE,          1, sizeof(CMCommitDirectTrade)         );
        _RSVD_register_clientmsg(CM_CANCELDIRECTTRADE,          1, sizeof(CMCancelDirectTrade)         );
        _RSVD_register_clientmsg(CM_ADDSTALLITEM,               1, sizeof(CMAddStallItem)              );
        _RSVD_register_clientmsg(CM_REMOVESTALLITEM,            1, sizeof(CMRemoveStallItem)           );
        _RSVD_register_clientmsg(CM_STARTSTALL,                 1, sizeof(CMStartStall)                );
        _RSVD_register_clientmsg(CM_CLOSESTALL,                 0                                      );
        _RSVD_register_clientmsg(CM_QUERYSTALL,                 1, sizeof(CMQueryStall)                );
        _RSVD_register_clientmsg(CM_BUYSTALLITEM,               1, sizeof(CMBuyStallItem)              );
        _RSVD_register_clientmsg(CM_QUERYPLAYERGUILD,           1, sizeof(CMQueryPlayerGuild)          );
        _RSVD_register_clientmsg(CM_INVITEGUILDMEMBER,          1, sizeof(CMInviteGuildMember)         );
        _RSVD_register_clientmsg(CM_RESPONDGUILDINVITE,         1, sizeof(CMRespondGuildInvite)        );
        _RSVD_register_clientmsg(CM_LEAVEGUILD,                 0                                      );
        _RSVD_register_clientmsg(CM_KICKGUILDMEMBER,            1, sizeof(CMKickGuildMember)           );
        _RSVD_register_clientmsg(CM_TRANSFERGUILDLEADER,        1, sizeof(CMTransferGuildLeader)       );
        _RSVD_register_clientmsg(CM_DISBANDGUILD,               0                                      );
        _RSVD_register_clientmsg(CM_QUERYGUILDINFO,             0                                      );
        _RSVD_register_clientmsg(CM_SETGUILDNOTICE,             1, sizeof(CMSetGuildNotice)            );
        _RSVD_register_clientmsg(CM_SETGUILDMEMBERTITLE,        1, sizeof(CMSetGuildMemberTitle)       );
        _RSVD_register_clientmsg(CM_GUILDCHAT,                  1, sizeof(CMGuildChat)                 );
        _RSVD_register_clientmsg(CM_CLIENTPLATFORM,             1, sizeof(CMClientPlatform)            );
        _RSVD_register_clientmsg(CM_MOUNT,                      1, sizeof(CMMount)                     );
        _RSVD_register_clientmsg(CM_STOPSERVER,                 1, sizeof(CMStopServer)                );
        _RSVD_register_clientmsg(CM_QUERYSERVERSTATUS,          1, sizeof(CMQueryServerStatus)         );
        _RSVD_register_clientmsg(CM_SETLANDISCOVERABLE,         1, sizeof(CMSetLanDiscoverable)        );

#undef _RSVD_register_clientmsg
        return result;
    }();
}

class ClientMsg final: public msgf::MsgBase
{
    public:
        ClientMsg(uint8_t headCode)
            : MsgBase(headCode)
        {}

    private:
        const msgf::MsgAttribute &getAttribute() const override
        {
            if(auto attPtr = _RSVD_clientmsg_attribute_list[headCode()].get()){
                return *attPtr;
            }
            else{
                throw fflpanic("message not registered: {:02d}", (int)(headCode()));
            }
        }

    public:
        static const msgf::MsgAttribute *headCodeValid(uint8_t argHeadCode)
        {
            return _RSVD_clientmsg_attribute_list[argHeadCode & 0x7f].get();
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

struct ClientMsgBuf final
{
    const uint8_t  headCode;
    const uint8_t *data;
    const  size_t  size;

    ClientMsgBuf(uint8_t argHeadCode, const void *argData, const size_t argSize)
        : headCode(argHeadCode)
        , data(reinterpret_cast<const uint8_t *>(argData))
        , size(argSize)
    {
        if(headCode & 0x80){
            throw fflpanic("invalid head code 0x{:02x}", (int)(headCode));
        }

        if(!ClientMsg(headCode).checkData(data, size)){
            throw fflpanic("invalid data size, data {:p}, size {}", to_cvptr(data), size);
        }
    }

    ClientMsgBuf(uint8_t argHeadCode, const std::string &buf)
        : ClientMsgBuf(argHeadCode, buf.empty() ? nullptr : buf.data(), buf.size())
    {}

    ClientMsgBuf(uint8_t argHeadCode, const std::u8string &buf)
        : ClientMsgBuf(argHeadCode, buf.empty() ? nullptr : buf.data(), buf.size())
    {}

    ClientMsgBuf(uint8_t argHeadCode, const std::string_view &buf)
        : ClientMsgBuf(argHeadCode, buf.empty() ? nullptr : buf.data(), buf.size())
    {}

    ClientMsgBuf(uint8_t argHeadCode, const std::u8string_view &buf)
        : ClientMsgBuf(argHeadCode, buf.empty() ? nullptr : buf.data(), buf.size())
    {}

    ClientMsgBuf(uint8_t argHeadCode)
        : ClientMsgBuf(argHeadCode, nullptr, 0)
    {}

    template<stdf::TriviallyCopyable T> ClientMsgBuf(uint8_t argHeadCode, const T &t)
        : ClientMsgBuf(argHeadCode, &t, sizeof(t))
    {}

    template<typename T> T conv() const
    {
        if constexpr (!std::is_trivially_copyable_v<T>){
            return cerealf::deserialize<T>(data, size);
        }
        else if(sizeof(T) == size){
            // always use memcpy
            // a trivially copyable type may also defines serialization/deserialization

            T t;
            std::memcpy(&t, data, size);
            return t;
        }
        else{
            throw fflpanic("failed to deserialize {} bytes into {} buffer", size, sizeof(T));
        }
    }
};
