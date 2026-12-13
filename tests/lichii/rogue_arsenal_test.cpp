// Tests for the Trial of Courage arsenal table (lichii/hook/coop_rogue_arsenal.h): the table's own rules,
// lookups and levels (design-rogue-arsenal appendix A1 / A2, phase P0a: one live row).
#include <doctest/doctest.h>

#include "coop_rogue_arsenal.h"

namespace ra = CoopRogueArsenal;

TEST_CASE("rogue arsenal: the table keeps its rules, and P0a has bomb_bloom live") {
    CHECK(ra::TableOk());
    const ra::Row* bloom = ra::Find("bomb_bloom");
    REQUIRE(bloom != nullptr);
    CHECK(bloom->live);
    CHECK(bloom->block == ra::Block::make);
    CHECK(bloom->thing == "Item_Bomb");
    CHECK(bloom->set_off);
    CHECK(bloom->ages == ra::Ages::both);
    CHECK(ra::Find("nope") == nullptr);
    CHECK(ra::Find("") == nullptr);
}

TEST_CASE("rogue arsenal: levels clamp to the row's own, values by level") {
    const ra::Row& r = *ra::Find("bomb_bloom");
    CHECK(ra::ClampLevel(r, 0) == 1);
    CHECK(ra::ClampLevel(r, -3) == 1);
    CHECK(ra::ClampLevel(r, 3) == 3);
    CHECK(ra::ClampLevel(r, 9) == ra::kMaxLevel);
    // balance sheet (appendix A5): 5.0/1/150, 4.75/1/200, 4.25/1/250, 3.75/2/150, 3.5/2/200
    CHECK(ra::At(r, r.cooldown_ms, 1) == 5000);
    CHECK(ra::At(r, r.cooldown_ms, 5) == 3500);
    CHECK(ra::At(r, r.count, 1) == 1);
    CHECK(ra::At(r, r.count, 3) == 1);
    CHECK(ra::At(r, r.count, 4) == 2);
    CHECK(ra::At(r, r.count, 5) == 2);
    CHECK(ra::At(r, r.pct, 1) == 150);
    CHECK(ra::At(r, r.pct, 4) == 150);
    CHECK(ra::At(r, r.pct, 7) == 200);
}

TEST_CASE("rogue arsenal: RowOk refuses broken rows") {
    ra::Row good = *ra::Find("bomb_bloom");
    CHECK(ra::RowOk(good));
    ra::Row r = good;
    r.id = "";
    CHECK_FALSE(ra::RowOk(r));
    r = good;
    r.thing = "";
    CHECK_FALSE(ra::RowOk(r));  // a make row names its actor
    r = good;
    r.cooldown_ms[2] = 6000;
    CHECK_FALSE(ra::RowOk(r));  // a cooldown never grows with the level
    r = good;
    r.count[4] = 0;
    CHECK_FALSE(ra::RowOk(r));
    r = good;
    r.pct[1] = 90;
    CHECK_FALSE(ra::RowOk(r));  // same count, smaller percent: the fire shrinks
    r = good;
    r.pct[3] = 120;  // L3 1 x 250 -> L4 2 x 120: the fire shrinks though each bomb is more
    CHECK_FALSE(ra::RowOk(r));
    r = good;
    r.pct[3] = 125;  // 2 x 125 == 1 x 250: a level whose count rises may cut each bomb's percent
    CHECK(ra::RowOk(r));
    r = good;
    r.max_level = 0;
    CHECK_FALSE(ra::RowOk(r));
    r = good;
    r.kind = ra::Kind::combo;
    r.max_level = 1;
    r.partner_a = "bomb_bloom";
    r.partner_b = "missing";
    CHECK_FALSE(ra::RowOk(r));  // a combo's partners are in the table
    r.partner_b = "bomb_bloom";
    CHECK(ra::RowOk(r));
}
