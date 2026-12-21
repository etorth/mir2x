#include <catch2/catch_test_macros.hpp>
#include "dbcomid.hpp"
#include "protocoldef.hpp"
#include "combatnode.hpp"

TEST_CASE("Equip requirement checks level and max DC/MC/SC", "[equipreq]")
{
    const auto fnItem = [](const char8_t *name)
    {
        return SDItem
        {
            .itemID = DBCOM_ITEMID(name),
            .seqID = 1,
        };
    };

    // new character starts at level 0 with these items
    for(const auto name: {u8"木剑", u8"布衣（男）", u8"布衣（女）"}){
        REQUIRE(CombatNode{}.checkEquip(fnItem(name), JOB_WARRIOR, 0) == EQWERR_NONE);
    }

    REQUIRE(CombatNode{}.checkEquip(fnItem(u8"八荒"), JOB_WARRIOR, 14) == EQWERR_LEVEL);
    REQUIRE(CombatNode{}.checkEquip(fnItem(u8"八荒"), JOB_WARRIOR, 15) == EQWERR_NONE);

    CombatNode node;
    node.dc[1] = 29;
    REQUIRE(node.checkEquip(fnItem(u8"骷髅头盔"), JOB_WARRIOR, 60) == EQWERR_DC);

    node.dc[1] = 30;
    REQUIRE(node.checkEquip(fnItem(u8"骷髅头盔"), JOB_WARRIOR, 60) == EQWERR_NONE);
    REQUIRE(node.checkEquip(fnItem(u8"红宝石戒指"), JOB_WARRIOR, 60) == EQWERR_MC);
}
