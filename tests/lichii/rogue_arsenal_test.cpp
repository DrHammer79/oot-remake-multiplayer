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

TEST_CASE("rogue arsenal: P0b's make rows are trial rows (armable for their proof, never live), appendix A2 / sheet values") {
    struct Want {
        const char* id;
        const char* thing;
        ra::Aim aim;
        std::uint32_t cd1, cd5, n1, n5, p1, p5, lift, stagger;
    };
    for (const Want w : {Want{"megaton_tremor", "PlayerShockWave", ra::Aim::at_link, 4000, 2400, 1, 2, 100, 200, 0, 400},
                         Want{"dins_ember", "ExpandFireField", ra::Aim::at_link, 9000, 5500, 1, 1, 67, 133, 0, 0},  // sheet
                         Want{"nut_burst", "Item_DekuNut", ra::Aim::ring, 7000, 5000, 1, 5, 100, 100, 10, 0},
                         Want{"chu_pack", "Item_Bombchu", ra::Aim::toward_foe, 8000, 5000, 1, 3, 300, 200, 0, 0}}) {  // sheet
        CAPTURE(w.id);
        const ra::Row* r = ra::Find(w.id);
        REQUIRE(r != nullptr);
        CHECK(r->trial);
        CHECK_FALSE(r->live);
        CHECK_FALSE(r->set_off);  // each runs and ends by itself (design N1 / N2)
        CHECK(r->block == ra::Block::make);
        CHECK(r->thing == w.thing);
        CHECK(r->aim == w.aim);
        CHECK(ra::At(*r, r->cooldown_ms, 1) == w.cd1);
        CHECK(ra::At(*r, r->cooldown_ms, 5) == w.cd5);
        CHECK(ra::At(*r, r->count, 1) == w.n1);
        CHECK(ra::At(*r, r->count, 5) == w.n5);
        CHECK(ra::At(*r, r->pct, 1) == w.p1);
        CHECK(ra::At(*r, r->pct, 5) == w.p5);
        CHECK(r->lift_dm == w.lift);
        CHECK(r->stagger_ms == w.stagger);
    }
    const ra::Row& bloom = *ra::Find("bomb_bloom");
    CHECK(bloom.aim == ra::Aim::at_foe);  // P0a's row unchanged
    CHECK_FALSE(bloom.trial);
    CHECK(bloom.lift_dm == 0);
    CHECK(bloom.stagger_ms == 0);
    ra::Row both = bloom;
    both.trial = true;
    CHECK_FALSE(ra::RowOk(both));  // never live and trial at once
}

TEST_CASE("rogue arsenal: rows of every phase read back by field name (P0a, P0b, P1a, P1c sheet)") {
    // A field added to Row must never shift another field's numbers (rows are filled by designated initializers).
    const ra::Row& bomb = *ra::Find("bomb_bloom");  // P0a, P1c sheet levels
    CHECK(bomb.set_off);
    CHECK(bomb.aim == ra::Aim::at_foe);
    CHECK(bomb.cooldown_ms[1] == 4750);
    CHECK(bomb.pct[2] == 250);
    CHECK(bomb.amount[0] == 0);
    CHECK_FALSE(bomb.trial);
    const ra::Row& tremor = *ra::Find("megaton_tremor");  // P0b
    CHECK(tremor.aim == ra::Aim::at_link);
    CHECK(tremor.stagger_ms == 400);
    CHECK(tremor.lift_dm == 0);
    CHECK(tremor.trial);
    CHECK_FALSE(tremor.live);
    CHECK(tremor.pct[4] == 200);
    const ra::Row& nut = *ra::Find("nut_burst");  // P0b
    CHECK(nut.aim == ra::Aim::ring);
    CHECK(nut.lift_dm == 10);
    CHECK(nut.count[4] == 5);
    const ra::Row& ember = *ra::Find("dins_ember");  // P0b row, P1c sheet levels
    CHECK(ember.cooldown_ms[4] == 5500);
    CHECK(ember.pct[0] == 67);
    CHECK(ember.trial);
    const ra::Row& chu = *ra::Find("chu_pack");  // P0b row, P1c sheet levels
    CHECK(chu.aim == ra::Aim::toward_foe);
    CHECK(chu.pct[1] == 350);
    CHECK(chu.count[4] == 3);
    const ra::Row& ward = *ra::Find("nayrus_ward");  // P1a, sheet levels
    CHECK(ward.block == ra::Block::key);
    CHECK(ward.thing == "NayruLove");
    CHECK(ward.cooldown_ms[4] == 12000);
    CHECK(ward.amount[4] == 3000);
    CHECK(ward.pct[4] == 0);
    CHECK_FALSE(ward.trial);
    CHECK(ward.stagger_ms == 0);
    const ra::Row& gift = *ra::Find("great_fairys_gift");  // P1a
    CHECK(gift.amount[4] == 100);
    CHECK(gift.ward_ms[2] == 1000);
    CHECK(gift.cooldown_ms[0] == 0);
    const ra::Row& favor = *ra::Find("fairys_favor");  // P1a
    CHECK(favor.cooldown_ms[3] == 8000);
    CHECK(favor.amount[4] == 3);
    CHECK(ra::Find("might")->pct[0] == 115);    // P1a, appendix A3
    CHECK(ra::Find("haste")->amount[0] == 920);  // P1a, appendix A3
    CHECK(ra::Find("bloom")->count[0] == 1);     // P1a row, sheet levels
    CHECK(ra::Find("bloom")->amount[4] == 850);
    CHECK(ra::Find("fortitude")->amount[3] == 62);
    CHECK(ra::Find("heart_vessel")->amount[4] == 6);
    CHECK(ra::Find("magic_font")->cooldown_ms[0] == 2000);
    CHECK(ra::Find("magic_font")->ward_ms[0] == 0);
}
