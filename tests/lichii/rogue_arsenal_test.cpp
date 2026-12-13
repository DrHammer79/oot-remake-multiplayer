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
    // appendix A2: 5.0/1/100, 4.5/1/125, 4.0/2/125, 3.5/2/150, 3.0/3/175
    CHECK(ra::At(r, r.cooldown_ms, 1) == 5000);
    CHECK(ra::At(r, r.cooldown_ms, 5) == 3000);
    CHECK(ra::At(r, r.count, 1) == 1);
    CHECK(ra::At(r, r.count, 3) == 2);
    CHECK(ra::At(r, r.count, 5) == 3);
    CHECK(ra::At(r, r.pct, 1) == 100);
    CHECK(ra::At(r, r.pct, 4) == 150);
    CHECK(ra::At(r, r.pct, 7) == 175);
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
    CHECK_FALSE(ra::RowOk(r));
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

TEST_CASE("rogue arsenal: P0b's make rows are trial rows (armable for their proof, never live), appendix A2 values") {
    struct Want {
        const char* id;
        const char* thing;
        ra::Aim aim;
        std::uint32_t cd1, cd5, n1, n5, p1, p5, lift, stagger;
    };
    for (const Want w : {Want{"megaton_tremor", "PlayerShockWave", ra::Aim::at_link, 4000, 2400, 1, 2, 100, 200, 0, 400},
                         Want{"dins_ember", "ExpandFireField", ra::Aim::at_link, 9000, 5000, 1, 1, 100, 200, 0, 0},
                         Want{"nut_burst", "Item_DekuNut", ra::Aim::ring, 7000, 5000, 1, 5, 100, 100, 10, 0},
                         Want{"chu_pack", "Item_Bombchu", ra::Aim::toward_foe, 8000, 5000, 1, 3, 100, 150, 0, 0}}) {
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
