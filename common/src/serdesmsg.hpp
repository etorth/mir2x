#pragma once
#include <set>
#include <array>
#include <string>
#include <numeric>
#include <variant>
#include <utility>
#include <functional>
#include <optional>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include "totype.hpp"
#include "cerealf.hpp"
#include "fflerror.hpp"
#include "mathf.hpp"
#include "sysconst.hpp"
#include "protocoldef.hpp"
#include "dbcomid.hpp"
#include "luaf.hpp"
#include "sditem.hpp"
#include "sdruntimeconfig.hpp"

struct SDSendPackage
{
    //              SDSendPackage
    // used for SO ---------------> player -> client
    // msg sent by server has no response field

    uint8_t type = 0;
    std::vector<uint8_t> buf;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(type, buf);
    }
};

struct SDObserverNetPackage
{
    //              SDObserverNetPackage                   SDSendPackage
    // used for CO ----------------------> map -> observers -------------> player -> client
    // map forwards to every player whose view range covers grid (x, y), except uid, which is usually the sender itself

    uint64_t uid = 0;

    int x = -1;
    int y = -1;

    SDSendPackage package;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, x, y, package);
    }
};

struct SDInitQuest
{
    uint32_t questID = 0;
    std::string scriptName {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(questID, scriptName);
    }
};

struct SDInitGuard
{
    uint32_t monsterID = 0;

    uint64_t mapUID = 0;
    int x = 0;
    int y = 0;
    bool strictLoc = false;

    int direction = DIR_NONE;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(monsterID, mapUID, x, y, strictLoc, direction);
    }
};

struct SDInitPlayer
{
    uint32_t dbid = 0;
    uint32_t channID = 0;

    std::string name {};

    uint64_t mapUID = 0;

    int x = 0;
    int y = 0;

    bool strictLoc = false;

    int hp = 0;
    int mp = 0;

    size_t exp = 0;
    size_t gold = 0;
    bool gender = true;
    int job = 0;

    int hair = 0;
    int hairColor = 0;

    int pkPoint = 0;
    int viewRange = SYS_PLY_VIEWR;

    int horse = HORSE_NONE; // owned horse, player always logs in dismounted

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(dbid, channID, name, mapUID, x, y, strictLoc, hp, mp, exp, gold, gender, job, hair, hairColor, pkPoint, viewRange, horse);
    }
};

struct SDInitNPChar
{
    uint16_t lookID = 0;
    std::string npcName {};

    std::string scriptName {};
    std::string scriptCode {}; // runs when scriptName is empty, from servermap.addNPChar()

    uint64_t mapUID = 0;

    int x = 0;
    int y = 0;

    bool strictLoc = false;

    int gfxDir = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(lookID, npcName, scriptName, scriptCode, mapUID, x, y, strictLoc, gfxDir);
    }
};

struct SDInitMonster
{
    uint32_t monsterID = 0;
    std::string altName {};

    uint64_t mapUID = 0;
    int x = 0;
    int y = 0;

    bool strictLoc = false;
    int  direction = DIR_NONE;

    uint64_t masterUID = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(monsterID, altName, mapUID, x, y, strictLoc, direction, masterUID);
    }
};

using SDInitCharObject = std::variant<SDInitGuard, SDInitPlayer, SDInitNPChar, SDInitMonster>;

struct SDNPCXMLLayout
{
    uint64_t npcUID = 0;
    std::string eventPath {};
    std::string xmlLayout {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(npcUID, eventPath, xmlLayout);
    }
};

struct SDChatGroupMember
{
    uint32_t dbid = 0;
    uint16_t priority = 0;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(dbid, priority);
    }
};

struct SDChatPeerPlayerVar
{
    bool gender = false;
    int job = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(gender, job);
    }
};

struct SDChatPeerGroupVar
{
    uint32_t creator = 0;
    uint64_t createtime = 0;
    std::vector<SDChatGroupMember> memberList {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(creator, createtime, memberList);
    }
};

class SDChatPeerID
{
    private:
        uint64_t m_data;

    public:
        SDChatPeerID()
            : m_data(0)
        {}

    public:
        explicit SDChatPeerID(uint64_t);

    public:
        SDChatPeerID(ChatPeerType, uint32_t);

    public:
        SDChatPeerID(const SDChatPeerID &other)
            : m_data(other.m_data)
        {}

        SDChatPeerID & operator = (const SDChatPeerID &other) noexcept
        {
            m_data = other.m_data;
            return *this;
        }

    public:
        auto operator <=> (const SDChatPeerID &) const = default;

    public:
        template<typename Archive> void serialize(Archive & ar)
        {
            ar(m_data);
        }

    public:
        ChatPeerType type() const
        {
            return (ChatPeerType)(m_data >> 32);
        }

        uint32_t id() const
        {
            return to_u32(m_data);
        }

    public:
        bool group  () const { return type() == CPR_GROUP  ; }
        bool player () const { return type() == CPR_PLAYER ; }
        bool special() const { return type() == CPR_SPECIAL; }

    public:
        uint64_t asU64() const
        {
            return m_data;
        }

    public:
        bool empty() const
        {
            return m_data == 0;
        }

    public:
        operator bool () const
        {
            return !empty();
        }
};

struct SDChatPeer
{
    uint32_t id = 0;
    std::string name {};
    std::optional<uint64_t> avatar {};

    std::variant<std::monostate, SDChatPeerPlayerVar, SDChatPeerGroupVar> despvar {};

    bool special() const
    {
        return std::get_if<std::monostate>(&despvar);
    }

    const SDChatPeerPlayerVar *player() const
    {
        return std::get_if<SDChatPeerPlayerVar>(&despvar);
    }

    const SDChatPeerGroupVar *group() const
    {
        return std::get_if<SDChatPeerGroupVar>(&despvar);
    }

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(id, name, avatar, despvar);
    }

    bool empty() const
    {
        return id == 0;
    }

    SDChatPeerID cpid() const
    {
        if(empty()){
            return {};
        }

        /**/ if(player()){ return {CPR_PLAYER , id}; }
        else if(group ()){ return {CPR_GROUP  , id}; }
        else             { return {CPR_SPECIAL, id}; }
    }

    void clear()
    {
        id = 0;
        name.clear();
        avatar.reset();
        despvar.emplace<0>();
    }
};

using SDChatPeerList = std::vector<SDChatPeer>;

struct SDStartInvOp
{
    int invOp = INVOP_NONE;

    uint64_t uid = 0;
    std::string queryTag {};
    std::string commitTag {};
    std::vector<std::u8string> typeList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(invOp, uid, queryTag, commitTag, typeList);
    }

    bool hasType(const char8_t *type) const
    {
        return std::find(typeList.begin(), typeList.end(), type) != typeList.end();
    }

    void clear()
    {
        invOp = INVOP_NONE;
        uid   = 0;

        queryTag .clear();
        commitTag.clear();
        typeList .clear();
    }
};

struct SDStartInput
{
    uint64_t uid = 0;
    std::string title {};
    std::string commitTag {};
    bool security = false; // masks what the player types

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, title, commitTag, security);
    }
};

struct SDNPCSell
{
    uint64_t npcUID = 0;
    std::vector<uint32_t> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(npcUID, itemList);
    }
};

struct SDCostItem
{
    uint32_t itemID = 0;
    size_t    count = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(itemID, count);
    }

    bool isGold() const
    {
        return to_u8sv(DBCOM_ITEMRECORD(itemID).type) == u8"金币";
    }
};

struct SDDropItem
{
    int x = 0;
    int y = 0;
    SDItem item;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(x, y, item);
    }
};

struct SDDropItemList
{
    int x = 0;
    int y = 0;
    std::vector<SDItem> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(x, y, itemList);
    }
};

struct SDDropItemOdds
{
    SDItem item;
    size_t odds = 1; // odds = 0 means never drop, 1 means 100% drop, 2 means 50% drop rate, etc.

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(item, odds);
    }
};

struct SDDropOnDie
{
    uint64_t playerUID = 0;
    bool allowDefaultDrop = false;
    std::vector<SDDropItemOdds> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(playerUID, allowDefaultDrop, itemList);
    }
};

struct SDDropOnHit
{
    std::vector<SDDropItemOdds> itemList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(itemList);
    }
};

struct SDBelt // belt items don't have seqID constraint
{
    std::array<SDItem, 6> list;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(list);
    }

    void clear()
    {
        list.fill({});
    }
};

struct SDWear // wear items don't have seqID constraint
{
    private:
        std::unordered_map<int, SDItem> m_list;

    public:
        template<typename Archive> void serialize(Archive & ar)
        {
            ar(m_list);
        }

        void clear()
        {
            m_list.clear();
        }

    public:
        void setWLItem(int, SDItem);
        const SDItem &getWLItem(int) const;
};

struct SDShowSecuredItemList
{
    std::vector<SDItem> itemList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(itemList);
    }
};

struct SDSellItem
{
    SDItem item;
    std::vector<SDCostItem> costList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(item, costList);
    }
};

struct SDSellItemList
{
    uint64_t npcUID = 0;
    std::vector<SDSellItem> list;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(npcUID, list);
    }

    void clear()
    {
        npcUID = 0;
        list.clear();
    }
};

struct SDAuctionItem
{
    uint64_t auctionID = 0;
    SDChatPeer seller {};
    std::string note {};
    size_t timeLeft = 0;
    size_t price = 0;
    SDItem item {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(auctionID, seller, note, timeLeft, price, item);
    }
};

struct SDAuctionItemList
{
    int category = 0;
    std::vector<SDAuctionItem> itemList {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(category, itemList);
    }
};

struct SDUpdateItem
{
    SDItem item;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(item);
    }
};

class SDInventory final
{
    // keep the item list encapsulated
    // don't expose it since we have seqID duplication check

    private:
        std::vector<SDItem> m_list;

    public:
        template<typename Archive> void serialize(Archive & ar)
        {
            ar(m_list);
        }

    public:
        const auto &getItemList() const
        {
            return m_list;
        }

    public:
        size_t has(uint32_t, uint32_t) const;

        // Exact copies totaling count, or nullopt without mutation if too few qualify.
        std::optional<std::vector<SDItem>> getQualityItemList(uint32_t, int, size_t) const;

        const SDItem *find(uint32_t, uint32_t) const;
        /* */ SDItem *find(uint32_t, uint32_t);

    public:
        const SDItem &add(SDItem, bool);

    public:
        // only do change in one item per call
        // returns:
        //          [0]: how many items get removed, 0 means can't remove any item
        //          [1]: seqID of the SDItem which applies the removal
        //          [2]: const pointer to the SDItem, if removed fully then remove nullptr
        std::tuple<size_t, uint32_t, const SDItem *> remove(uint32_t, uint32_t, size_t, bool);

    public:
        void clear()
        {
            m_list.clear();
        }

    public:
        void merge(uint32_t, uint32_t, uint32_t);

    private:
        std::unordered_set<uint64_t> getItemIDSeqSet() const;
};

struct SDGrantItemList
{
    uint64_t playerUID = 0;
    std::vector<SDItem> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(playerUID, itemList);
    }
};

struct SDItemGrant
{
    size_t gold = 0;
    SDInventory inventory;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(gold, inventory);
    }
};

struct SDDirectTradeItem
{
    uint32_t itemID = 0;
    uint32_t seqID  = 0;
    size_t   count  = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(itemID, seqID, count);
    }


    uint64_t itemIDSeq() const
    {
        return SDItem{.itemID = this->itemID, .seqID = this->seqID}.itemIDSeq();
    }
};

struct SDDirectTradeOfferRequest
{
    uint64_t uid = 0;
    size_t gold = 0;
    bool locked = false;
    std::vector<SDDirectTradeItem> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, gold, locked, itemList);
    }
};

struct SDDirectTradeOffer
{
    uint64_t uid = 0;
    size_t gold = 0;
    bool locked = false;
    bool confirmed = false;
    std::vector<SDItem> itemList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, gold, locked, confirmed, itemList);
    }

    void clear()
    {
        uid = 0;
        gold = 0;
        locked = false;
        confirmed = false;
        itemList.clear();
    }
};

struct SDDirectTradeResult
{
    uint64_t uid = 0;
    size_t gold = 0;
    SDInventory inventory;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, gold, inventory);
    }
};

struct SDCOName
{
    uint64_t uid = 0;
    std::string name;
    std::optional<uint32_t> nameColor {}; // players only

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(uid, name, nameColor);
    }
};

struct SDPlayerGuild
{
    uint32_t dbid = 0;
    uint32_t guildID = 0; // 0 if not in a guild
    std::string guildName {};
    std::string title {};

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(dbid, guildID, guildName, title);
    }
};

struct SDGuildWar
{
    uint32_t guildID = 0; // the enemy
    std::string guildName {};
    uint64_t endTime = 0; // epoch seconds

    bool operator == (const SDGuildWar &) const = default;

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(guildID, guildName, endTime);
    }
};

struct SDGuildWarList
{
    uint32_t guildID = 0; // my guild, 0 if not in a guild
    std::vector<SDGuildWar> warList {};

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(guildID, warList);
    }
};

struct SDGuildMember
{
    uint32_t dbid = 0;
    std::string name {};

    int rank = 0;
    std::string title {};

    bool online = false;

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(dbid, name, rank, title, online);
    }
};

struct SDGuildInfo
{
    uint32_t guildID = 0; // 0 if not in a guild
    std::string name {};
    std::string notice {};
    std::vector<SDGuildMember> memberList {}; // leader first

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(guildID, name, notice, memberList);
    }
};

struct SDWLDesp
{
    SDWear wear;
    uint32_t hair;
    uint32_t hairColor;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(wear, hair, hairColor);
    }

    void clear()
    {
        hair = 0;
        hairColor = 0;
        wear.clear();
    }
};

using SDUIDList = std::vector<uint64_t>;

struct SDUIDWLDesp
{
    uint64_t uid = 0;
    SDWLDesp desp;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, desp);
    }
};

struct SDStallItem
{
    SDItem item {};
    size_t price = 0; // per unit

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(item, price);
    }
};

struct SDStall
{
    // stall items never merge since they can have different prices
    // seqID is allocated by stall itself, not inherited from inventory

    uint32_t dbid = 0;
    bool selling = false; // selling vs setting up

    std::string name {};
    std::vector<SDStallItem> itemList {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(dbid, selling, name, itemList);
    }

    bool empty() const
    {
        return itemList.empty();
    }

    const SDStallItem *find(uint32_t itemID, uint32_t seqID) const
    {
        for(const auto &stallItem: itemList){
            if(stallItem.item.itemID == itemID && stallItem.item.seqID == seqID){
                return &stallItem;
            }
        }
        return nullptr;
    }

    uint32_t allocSeqID(uint32_t itemID) const
    {
        for(uint32_t seqID = 1;; ++seqID){
            if(!find(itemID, seqID)){
                return seqID;
            }
        }
    }

    void clear()
    {
        dbid = 0;
        selling = false;

        name.clear();
        itemList.clear();
    }
};

struct SDStartGameScene
{
    uint64_t uid    = 0;
    uint64_t mapUID = 0;

    int x = -1;
    int y = -1;
    int direction = DIR_NONE;

    SDWLDesp desp;
    std::string name {};
    uint32_t nameColor = 0;
    int viewRange = SYS_PLY_VIEWR;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, mapUID, x, y, direction, desp, name, nameColor, viewRange);
    }
};

struct SDItemStorage
{
    size_t gold = 0;

    SDWear wear;
    SDBelt belt;
    SDInventory inventory;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(gold, wear, belt, inventory);
    }

    void clear()
    {
        gold = 0;
        wear.clear();
        belt.clear();
        inventory.clear();
    }
};

struct SDEquipWear
{
    uint64_t uid = 0;
    int wltype = WLG_NONE;
    SDItem item;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, wltype, item);
    }
};

struct SDGrabWear
{
    int wltype = WLG_NONE;
    SDItem item;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(wltype, item);
    }
};

struct SDEquipBelt
{
    int slot = -1;
    SDItem item;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(slot, item);
    }
};

struct SDGrabBelt
{
    int slot = -1;
    SDItem item;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(slot, item);
    }
};

struct SDBuyCost
{
    SDItem item;
    std::vector<SDCostItem> costList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(item, costList);
    }
};

struct SDPickUpItemList
{
    uint32_t failedItemID = 0;
    std::vector<SDItem> itemList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(failedItemID, itemList);
    }
};

struct SDGroundItemIDList
{
    struct GridItemIDList
    {
        int x = -1;
        int y = -1;
        std::vector<uint32_t> itemIDList;
        template<typename Archive> void serialize(Archive & ar)
        {
            ar(x, y, itemIDList);
        }
    };

    uint64_t mapUID = 0;
    std::vector<GridItemIDList> gridItemIDList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(mapUID, gridItemIDList);
    }

    void clear()
    {
        mapUID = 0;
        gridItemIDList.clear();
    }
};

struct SDGridFireWall
{
    int x = 0;
    int y = 0;
    int count = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(x, y, count);
    }
};

struct SDGroundFireWallList
{
    uint64_t mapUID = 0;
    std::vector<SDGridFireWall> fireWallList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(mapUID, fireWallList);
    }
};

struct SDSafeZone
{
    std::vector<std::array<int, 4>>   rectList {}; // x, y, w, h
    std::vector<std::array<int, 3>> circleList {}; // x, y, r

    bool empty() const
    {
        return rectList.empty() && circleList.empty();
    }

    void clear()
    {
        rectList.clear();
        circleList.clear();
    }

    bool contains(int x, int y) const
    {
        return std::ranges::any_of(rectList, [x, y](const auto &rect)
        {
            return mathf::pointInRectangle(x, y, rect[0], rect[1], rect[2], rect[3]);
        })

        || std::ranges::any_of(circleList, [x, y](const auto &circle)
        {
            return mathf::pointInCircle<int64_t>(x, y, circle[0], circle[1], circle[2]); // no overflow when squaring
        });
    }

    std::vector<std::array<int, 2>> edgeGridList(int, int) const;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(rectList, circleList);
    }
};

struct SDSafeZoneList
{
    uint64_t mapUID = 0;
    SDSafeZone zone {}; // all zones of the map merged

    void clear()
    {
        mapUID = 0;
        zone.clear();
    }

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(mapUID, zone);
    }
};

struct SDLearnedMagic
{
    uint32_t magicID = 0;
    int exp = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(magicID, exp);
    }

    int level() const
    {
        return 1;
    }
};

struct SDLearnedMagicList
{
    std::vector<SDLearnedMagic> magicList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(magicList);
    }

    bool has(uint32_t magicID) const
    {
        return std::ranges::find_if(magicList, [magicID](const auto &param)
        {
            return param.magicID == magicID;
        }) != magicList.end();
    }

    void clear()
    {
        magicList.clear();
    }
};

struct SDMagicKeyList
{
    std::unordered_map<uint32_t, char> keyList;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(keyList);
    }

    void clear()
    {
        keyList.clear();
    }

    constexpr static bool validKey(char key) // keys 1 ~ 6 are reserved to consume belt items
    {
        return (key >= 'a' && key <= 'z') || (key == '0') || (key >= '7' && key <= '9');
    }

    bool setMagicKey(uint32_t, char);
};

struct SDPlayerConfig
{
    SDMagicKeyList magicKeyList;
    SDRuntimeConfig runtimeConfig;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(magicKeyList, runtimeConfig);
    }
};

using SDFriendList = std::vector<SDChatPeer>;
using SDXMLMessage = std::string;

struct SDAddFriendNotif
{
    int notif = 0;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(notif);
    }
};

struct SDBlockPlayerNotif
{
    int notif = 0;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(notif);
    }
};

struct SDChatMessageDBSeq
{
    uint64_t id = 0;
    uint64_t timestamp = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(id, timestamp);
    }
};

struct SDChatMessage
{
    std::optional<SDChatMessageDBSeq> seq {};
    std::optional<uint64_t> refer {};

    SDChatPeerID from {};
    SDChatPeerID to   {};

    std::string message; // always serialized

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(seq, refer, from, to, message);
    }
};

using SDChatMessageList = std::vector<SDChatMessage>;

struct SDNPCEvent
{
    int x = 0;
    int y = 0;
    uint64_t mapUID = 0;

    std::string path {};
    std::string event {};
    std::optional<std::string> value {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(x, y, mapUID, path, event, value);
    }
};

struct SDTaggedValMap
{
    std::map<int, int> valMap;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(valMap);
    }

    int add(int val)
    {
        if(valMap.empty()){
            valMap[1] = val;
        }
        else{
            valMap[valMap.rbegin()->first + 1] = val;
        }
        return valMap.rbegin()->first;
    }

    void erase(int tag)
    {
        valMap.erase(tag);
    }

    int sum() const
    {
        return std::accumulate(valMap.begin(), valMap.end(), 0, [](const auto x, const auto y){ return x + y.second; });
    }
};

struct SDPeerConfig
{
    double dropRate = 1.0f;
    double goldRate = 1.0f;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(dropRate, goldRate);
    }
};

struct SDBuffedAbility
{
    SDTaggedValMap dc[2];
    SDTaggedValMap mc[2];
    SDTaggedValMap sc[2];

    SDTaggedValMap  ac[2];
    SDTaggedValMap mac[2];

    SDTaggedValMap dcHit;
    SDTaggedValMap mcHit;

    SDTaggedValMap dcDodge;
    SDTaggedValMap mcDodge;

    SDTaggedValMap speed;
    SDTaggedValMap luckCurse;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(dc[0], dc[1], mc[0], mc[1], sc[0], sc[1], ac[0], ac[1], mac[0], mac[1], dcHit, mcHit, dcDodge, mcDodge, speed, luckCurse);
    }
};

struct SDHealth
{
    uint64_t uid = 0;

    int hp = 0;
    int mp = 0;

    int maxHP = 0;
    int maxMP = 0;

    int hpRecover = 0;
    int mpRecover = 0;

    SDTaggedValMap buffedMaxHP;
    SDTaggedValMap buffedMaxMP;

    SDTaggedValMap buffedHPRecover;
    SDTaggedValMap buffedMPRecover;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, hp, mp, maxHP, maxMP, hpRecover, mpRecover, buffedMaxHP, buffedMaxMP, buffedHPRecover, buffedMPRecover);
    }

    bool dead() const
    {
        return hp <= 0;
    }

    bool updateHealth(
            int    addHP = 0,
            int    addMP = 0,
            int addMaxHP = 0,
            int addMaxMP = 0)
    {
        const auto oldHP    = hp;
        const auto oldMP    = mp;
        const auto oldMaxHP = maxHP;
        const auto oldMaxMP = maxMP;

        maxHP = std::max<int>(0, maxHP + addMaxHP);
        maxMP = std::max<int>(0, maxMP + addMaxMP);

        hp = std::max<int>(0, std::min<int>(hp + addHP, getMaxHP()));
        mp = std::max<int>(0, std::min<int>(mp + addMP, getMaxMP()));

        return false
            || (oldHP != hp)
            || (oldMP != mp)
            || (oldMaxHP != maxHP)
            || (oldMaxMP != maxMP);
    }

    bool setHealth(
            std::optional<int>    argHP = std::nullopt,
            std::optional<int>    argMP = std::nullopt,
            std::optional<int> argMaxHP = std::nullopt,
            std::optional<int> argMaxMP = std::nullopt)
    {
        const auto oldHP    = hp;
        const auto oldMP    = mp;
        const auto oldMaxHP = maxHP;
        const auto oldMaxMP = maxMP;

        if(argMaxHP.has_value()){
            maxHP = std::max<int>(0, argMaxHP.value());
        }

        if(argMaxMP.has_value()){
            maxMP = std::max<int>(0, argMaxMP.value());
        }

        hp = std::max<int>(0, std::min<int>(argHP.value_or(hp), getMaxHP()));
        mp = std::max<int>(0, std::min<int>(argMP.value_or(mp), getMaxMP()));

        return false
            || (oldHP != hp)
            || (oldMP != mp)
            || (oldMaxHP != maxHP)
            || (oldMaxMP != maxMP);
    }

    int getMaxHP() const
    {
        return std::max<int>(0, maxHP + buffedMaxHP.sum());
    }

    int getMaxMP() const
    {
        return std::max<int>(0, maxMP + buffedMaxMP.sum());
    }

    int getHPRecover() const
    {
        return hpRecover + buffedHPRecover.sum();
    }

    int getMPRecover() const
    {
        return mpRecover + buffedMPRecover.sum();
    }

    std::optional<float> hpRatio() const
    {
        if(const auto maxHP = getMaxHP(); maxHP > 0){
            return 1.0f * hp / maxHP;
        }
        return std::nullopt;
    }

    std::optional<float> mpRatio() const
    {
        if(const auto maxMP = getMaxMP(); maxMP > 0){
            return 1.0f * mp / maxMP;
        }
        return std::nullopt;
    }
};

struct SDBuffIDList
{
    uint64_t uid = 0;
    std::vector<uint32_t> idList;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, idList);
    }
};

struct SDRemoteCall
{
    std::string code {};
    luaf::luaVar args {}; // use table.unpack() to restore all args

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(code, args);
    }
};

struct SDRemoteCallResult
{
    std::vector<std::string> error {}; // a multiline error
    std::vector<luaf::luaVar> varList {}; // lua supports return-multiple-results syntax

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(error, varList);
    }
};

struct SDSendNotify
{
    uint64_t key = 0;
    uint64_t seqID = 0;
    luaf::luaVar varList {}; // table by table.pack(...)

    bool waitConsume = false; // if send response after notification has been consumed

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(key, seqID, varList, waitConsume);
    }
};

struct SDRegisterQuest
{
    std::string name {};
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(name);
    }
};

struct SDQueryQuestUID
{
    std::string name {};
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(name);
    }
};

struct SDTeamJobReq
{
    int minLevel = -1;   // negative means no limit
    int maxLevel = -1;   //
    int minCapacity = 0; // warrior: DC, wizard: MC, taoist: SC

    std::set<uint32_t> magicIDList {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(minLevel, maxLevel, minCapacity, magicIDList);
    }

    bool empty() const
    {
        return minLevel < 0 && maxLevel < 0 && minCapacity <= 0 && magicIDList.empty();
    }

    bool valid() const
    {
        if(minLevel >= 0 && to_u32(minLevel) > SYS_MAXLEVEL){ return false; }
        if(maxLevel >= 0 && to_u32(maxLevel) > SYS_MAXLEVEL){ return false; }

        if(minLevel >= 0 && maxLevel >= 0){
            if(minLevel > maxLevel){
                return false;
            }
        }

        if(minCapacity < 0){
            return false;
        }
        return true;
    }

    bool operator == (const SDTeamJobReq &req) const // invalid reqs can also be equal
    {
        return eqLevel(this->minLevel, req.minLevel)
            && eqLevel(this->maxLevel, req.maxLevel)

            && (minCapacity == req.minCapacity)
            && (magicIDList == req.magicIDList);
    }

    static bool eqLevel(int lv1, int lv2)
    {
        if(lv1 < 0 && lv2 < 0){
            return true;
        }

        else if(lv1 >= 0 && lv2 >= 0){
            return lv1 == lv2;
        }

        else{
            return false;
        }
    }
};

struct SDTeamReq
{
    // 0 means SYS_MAXTEAMMEMBER
    // 1 means only team creator itself, wired but allowed

    int maxMember = 0;
    bool autoAccept = false;
    std::array<std::optional<SDTeamJobReq>, 3> jobReqList {}; // 0/1/2 follows jobf::jofGfxIndex()

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(maxMember, autoAccept, jobReqList);
    }

    bool operator == (const SDTeamReq &req) const // invalid reqs can also be equal
    {
        return (this->memberLimit() == req.memberLimit())
            && (this->autoAccept    == req.autoAccept   )
            && (this->jobReqList    == req.jobReqList   );
    }

    int memberLimit() const
    {
        return (maxMember > 0) ? maxMember : SYS_MAXTEAMMEMBER;
    }

    bool valid() const;
    bool accept(int, int, int, const std::function<bool(uint32_t)> &) const; // job, level, capacity, hasMagic
};

struct SDTeamPlayer
{
    uint64_t uid = 0;
    uint32_t level = 0;
    int job = 0;
    std::string name {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uid, level, job, name);
    }
};

struct SDTeamCandidate
{
    SDTeamPlayer player {};
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(player);
    }
};

struct SDRequestJoinTeam
{
    SDTeamPlayer player {};

    int job  = 0;
    int stat = 0; // DC/MC/SC upper value by job
    std::vector<uint32_t> magicIDList {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(player, job, stat, magicIDList);
    }
};

struct SDTeamMemberList
{
    uint64_t teamLeader = 0;
    std::vector<SDTeamPlayer> memberList {};
    SDTeamReq req {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(teamLeader, memberList, req);
    }

    void clear()
    {
        teamLeader = 0;
        memberList.clear();
        req = {};
    }

    bool hasMember(uint64_t uid) const
    {
        if(teamLeader){
            return std::find_if(memberList.begin(), memberList.end(), [uid](const auto &member) -> bool
            {
                return member.uid == uid;
            }) != memberList.end();
        }
        return false;
    }

    std::vector<uint64_t> getUIDList() const
    {
        if(teamLeader){
            std::vector<uint64_t> uidList;
            uidList.reserve(memberList.size());

            for(const auto &member: memberList){
                uidList.push_back(member.uid);
            }

            return uidList;
        }
        return {};
    }
};

struct SDTransferTeamLeader
{
    std::vector<uint64_t> memberList {};
    SDTeamReq req {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(memberList, req);
    }
};

struct SDTeamInfo
{
    uint64_t leader = 0;
    std::string name {};

    int job   = 0;
    int level = 0;

    int memberCount = 0;
    SDTeamReq req {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(leader, name, job, level, memberCount, req);
    }
};

struct SDSysSlavePeerPort
{
    int port = 0;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(port);
    }
};

struct SDSysSlavePeerList
{
    std::map<size_t, std::pair<std::string, uint32_t>> list;
    template<typename Archive> void serialize(Archive & ar)
    {
        ar(list);
    }
};

struct SDSysPeerIndex
{
    size_t index {};
    std::string masterConfig {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(index, masterConfig);
    }
};

struct SDQuestDespUpdate
{
    std::string name {};
    std::string  fsm {};

    std::optional<std::string> desp {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(name, fsm, desp);
    }
};

using SDQuestDespList = std::unordered_map<std::string, std::unordered_map<std::string, std::string>>; // sdQDL[quest][fsm] = desp

struct SDRankingEntry
{
    uint32_t  dbid  = 0;
    uint32_t  level = 0;
    uint64_t  gold  = 0;

    std::string name {};

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(dbid, level, gold, name);
    }
};

struct SDRankingList
{
    uint8_t type = 0;
    std::vector<SDRankingEntry> entries {};

    template<typename Archive> void serialize(Archive &ar)
    {
        ar(type, entries);
    }
};

struct SDServerStatus
{
    uint64_t uptime = 0;

    size_t  playerCount = 0;
    size_t monsterCount = 0;

    double experienceRate = 0.0;
    double       dropRate = 0.0;
    double       goldRate = 0.0;

    bool lanDiscoverable = false;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(uptime, playerCount, monsterCount, experienceRate, dropRate, goldRate, lanDiscoverable);
    }
};

struct SDLanDiscoveryReply
{
    std::string hostName;

    std::string ip;
    uint16_t port = 0;

    uint32_t    playerCount = 0;
    uint32_t maxPlayerCount = 0;

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(hostName, ip, port, playerCount, maxPlayerCount);
    }
};
