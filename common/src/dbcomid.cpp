#include <string>
#include <charconv>
#include <cstdint>
#include <algorithm>
#include <string_view>
#include "dbcomid.hpp"

// compile-time checks for records defined in *.inc files, any violation fails building libcommon
// don't put them in dbcomid.hpp, otherwise every file including dbcomid.hpp checks again

namespace
{
    // returns empty string if all records pass fnCheck, otherwise returns name of the first bad record
    // record 0 is reserved as invalid record, not checked
    template<typename T, uint32_t N> constexpr std::string findBadRecord(const T (&recordList)[N], const auto &fnCheck)
    {
        for(uint32_t i = 1; i < N; ++i){
            if(!fnCheck(recordList[i], i)){
                if(const std::u8string_view name = recordList[i].name ? recordList[i].name : u8""; !name.empty()){
                    return std::string(name.begin(), name.end());
                }

                char buf[16] {};
                return "<record " + std::string(buf, std::to_chars(buf, buf + std::size(buf), i).ptr) + ">";
            }
        }
        return {};
    }
}

#define DBCOM_ASSERT_RECORDS(recordList, ...) static_assert(findBadRecord(recordList, __VA_ARGS__).empty(), findBadRecord(recordList, __VA_ARGS__) + " fails check in " #recordList ": " #__VA_ARGS__)

// for name uniqueness check: lookup by name finds the record itself, not an earlier one with same name

static_assert(!DBCOM_MONSTERRECORD(nullptr));
DBCOM_ASSERT_RECORDS(_inn_MonsterRecordList, [](const MonsterRecord &mr, uint32_t  ){ return static_cast<bool>(mr); });
// 未知 is placeholder name shared by unidentified monsters, scripts skip it
DBCOM_ASSERT_RECORDS(_inn_MonsterRecordList, [](const MonsterRecord &mr, uint32_t i){ return std::u8string_view(mr.name) == u8"未知" || DBCOM_MONSTERID(mr.name) == i; });
DBCOM_ASSERT_RECORDS(_inn_MonsterRecordList, [](const MonsterRecord &mr, uint32_t  ){ return std::ranges::all_of(mr.seff.list, [](const auto &seff){ return !seff.has_value() || std::get<0>(seff.value()).empty() || std::get<1>(seff.value()) < SYS_SEFFSIZE; }); });

static_assert(!DBCOM_ITEMRECORD(nullptr));
DBCOM_ASSERT_RECORDS(_inn_ItemRecordList, [](const ItemRecord &ir, uint32_t  ){ return static_cast<bool>(ir); });
DBCOM_ASSERT_RECORDS(_inn_ItemRecordList, [](const ItemRecord &ir, uint32_t i){ return DBCOM_ITEMID(ir.name) == i; });

static_assert(!DBCOM_BUFFACTRECORD(nullptr));
DBCOM_ASSERT_RECORDS(_inn_BuffActRecordList, [](const BuffActRecord &bar, uint32_t  ){ return static_cast<bool>(bar); });
DBCOM_ASSERT_RECORDS(_inn_BuffActRecordList, [](const BuffActRecord &bar, uint32_t i){ return DBCOM_BUFFACTID(bar.name) == i; });

static_assert(!DBCOM_MAGICRECORD(nullptr));
DBCOM_ASSERT_RECORDS(_inn_MagicRecordList, [](const MagicRecord &mr, uint32_t  ){ return static_cast<bool>(mr); });
DBCOM_ASSERT_RECORDS(_inn_MagicRecordList, [](const MagicRecord &mr, uint32_t i){ return DBCOM_MAGICID(mr.name) == i; });
DBCOM_ASSERT_RECORDS(_inn_MagicRecordList, [](const MagicRecord &mr, uint32_t  ){ return mr.flySpeed > 0; });

#undef DBCOM_ASSERT_RECORDS
