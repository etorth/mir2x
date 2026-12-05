#pragma once
#include <array>
#include <vector>
#include <string>
#include <numeric>
#include <variant>
#include <utility>
#include <optional>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include "totype.hpp"
#include "cerealf.hpp"
#include "fflerror.hpp"
#include "protocoldef.hpp"
#include "dbcomid.hpp"
#include "luaf.hpp"
#include "strf.hpp"

struct SDItem
{
    enum SDItemXMLLayoutType: int
    {
        XMLLAYOUT_BEGIN = 0,
        XMLLAYOUT_FULL  = 0,
        XMLLAYOUT_ATTRIBUTE,
        XMLLAYOUT_END,
    };

    enum SDItemXMLLayoutParamType: int
    {
        XML_NONE  = 0,
        XML_BEGIN = 1,
        XML_DC    = 1,
        XML_MC,
        XML_SC,
        XML_LEVEL,
        XML_JOB,

        XML_PRICE,
        XML_PRICECOLOR,

        XML_CONSUME,
        XML_DROP,
        XML_END,
    };

    template<int, bool = true> struct EA_t;

    constexpr static int EA_NONE  = 0;
    constexpr static int EA_BEGIN = 1;

    constexpr static int _ea_add_type_counter_begin = __COUNTER__;
#define _MACRO_ADD_EA_TYPE(eaType, eaValType) \
    constexpr static int eaType = __COUNTER__ - _ea_add_type_counter_begin; \
    template<bool Dummy> struct EA_t<eaType, Dummy> \
    { \
        constexpr static int              value =  eaType; \
        constexpr static std::string_view name  = #eaType; \
        using type = eaValType; \
    }; \
    using eaType##_t = EA_t<eaType>; \
    template<typename ... Args> static std::pair<const int, std::string> build_##eaType(Args && ... args) \
    { \
        return {eaType, cerealf::serialize<eaValType>(eaValType(std::forward<Args>(args)...), -1)}; \
    } \

    /**/ // begin of extra-attributes
    /**/ // each line provides three types, take EA_DC as example:
    /**/ //
    /**/ //     SDItem::EA_DC           : an integer used as key
    /**/ //     SDItem::EA_DC_t         : an type contains: EA_DC_t::value and EA_DC_t::type
    /**/ //     SDItem::build_EA_DC()   : an function returns std::pair<int, std::string> where second is the serialized extra-attributes value
    /**/ //
    /**/ // don't put any other code except the macro defines and type aligns
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_DC , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MC , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_SC , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_AC , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MAC, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_DCHIT, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MCHIT, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_DCDODGE, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MCDODGE, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_SPEED, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_COMFORT, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_LUCKCURSE, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_HPADD, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_HPSTEAL, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_HPRECOVER, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_MPADD, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MPSTEAL, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_MPRECOVER, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_DCFIRE   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCICE    , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCLIGHT  , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCWIND   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCHOLY   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCDARK   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_DCPHANTOM, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_ACFIRE   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACICE    , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACLIGHT  , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACWIND   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACHOLY   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACDARK   , int)
    /**/ _MACRO_ADD_EA_TYPE(EA_ACPHANTOM, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_LOADBODY, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_LOADWEAPON, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_LOADINVENTORY, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_EXTEXP, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_EXTGOLD, int)
    /**/ _MACRO_ADD_EA_TYPE(EA_EXTDROP, int)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_BUFFID, int)
    /**/
    /**/ using _helper_type_EA_TELEPORT_t = std::tuple<uint32_t, int, int>;
    /**/ _MACRO_ADD_EA_TYPE(EA_TELEPORT, _helper_type_EA_TELEPORT_t)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_COLOR, uint32_t)
    /**/
    /**/ // once worn the player can not take it off, see GWERR_BIND
    /**/ // only a script can force it off, which is how a quest reclaims the item it lent out
    /**/ _MACRO_ADD_EA_TYPE(EA_BIND, bool)
    /**/
    /**/ _MACRO_ADD_EA_TYPE(EA_QUALITY, int) // ore purity / meat quality
    /**/
    /**/ // end of extra-attributes
    /**/ // any extra-attributes should be put inside above region

#undef _MACRO_ADD_EA_TYPE
    constexpr static int EA_END = __COUNTER__ - _ea_add_type_counter_begin;

    uint32_t itemID = 0;
    uint32_t  seqID = 0;

    size_t count = 1;

    // duration[0]: current durability
    // duration[1]: max durability of this very item
    //
    // duration[1] is per-item
    // the item record only gives the typical durability used to setup a fresh item
    //
    // duration[1] == 0 means the item has no durability at all
    // duration[1] >  0 and duration[0] == 0 means the item is broken, it contributes nothing

    size_t duration[2] = {0, 0};
    std::unordered_map<int, std::string> extAttrList = {};

    template<typename Archive> void serialize(Archive & ar)
    {
        ar(itemID, seqID, count, duration[0], duration[1], extAttrList);
    }

    template<typename Query> static SDItem fromQuery(Query &query)
    {
        SDItem item
        {
            .itemID = check_cast<uint32_t, unsigned>(query.getColumn("fld_itemid")),
            .seqID  = check_cast<uint32_t, unsigned>(query.getColumn("fld_seqid" )),
            .count  = check_cast<  size_t, unsigned>(query.getColumn("fld_count" )),

            .duration
            {
                check_cast<size_t, unsigned>(query.getColumn("fld_duration")),
                check_cast<size_t, unsigned>(query.getColumn("fld_maxduration")),
            },

            .extAttrList = cerealf::deserialize<std::unordered_map<int, std::string>>(query.getColumn("fld_extattrlist")),
        };

        if(!item){
            throw fflpanic("invalid SDItem query result: itemID {}, seqID {}, count {}", item.itemID, item.seqID, item.count);
        }
        return item;
    }

    uint64_t itemIDSeq() const
    {
        return (to_u64(itemID) << 32) | seqID;
    }

    std::u8string getXMLLayout(const std::unordered_map<int, std::string> & = {}, SDItemXMLLayoutType = XMLLAYOUT_FULL) const;

    bool isGold() const
    {
        return to_u8sv(DBCOM_ITEMRECORD(itemID).type) == u8"金币";
    }

    operator bool () const;
    static std::vector<SDItem> buildItemList(uint32_t, size_t);
    static std::vector<SDItem> buildGoldItem(size_t);

    template<typename T> std::optional<typename T::type> getExtAttr() const
    {
        static_assert(T::value >= EA_BEGIN);
        static_assert(T::value <  EA_END  );

        if(const auto p = extAttrList.find(T::value); p != extAttrList.end()){
            return cerealf::deserialize<typename T::type>(p->second);
        }
        return {};
    }

    luaf::luaVar asLuaVar() const;
    static SDItem fromLuaVar(const luaf::luaVar &);

    std::string str() const
    {
        return str_any(asLuaVar());
    }

    friend std::ostream & operator << (std::ostream &os, const SDItem &item)
    {
        return os << item.str();
    }
};
