// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-rogue-item-upgrades-0144 P2: COND by the enemy's owner (coop_rogue_items_owner.h): the cause a hit sends,
// the picks' rows, the roll of a hitter's cond rows on the owner's enemy, the due queue.
#include <doctest/doctest.h>

#include "../../lichii/hook/coop_rogue_items_owner.h"

namespace ro = CoopRogueItemsOwner;
namespace ri = CoopRogueItems;
namespace ra = CoopRogueArsenal;
namespace lv = CoopRogueLevel;

namespace {
std::uint8_t IdOf(std::string_view id) {
    for (std::size_t i = 0; i < ra::kRows.size(); ++i) {
        if (ra::kRows[i].id == id) return static_cast<std::uint8_t>(i + 1);
    }
    return 0;
}
}  // namespace

TEST_CASE("rogue items owner P2: the cause our hit sends is the item's own DamageCause") {
    ri::Hit shot;
    shot.target_enemy = true;
    shot.shot_cause = std::uint8_t{9};
    CHECK(ro::WireCause(shot, ri::Attribute(shot)) == 9);   // boomerang
    ri::Hit sword;
    sword.target_enemy = true;
    sword.by_our_link = true;
    sword.weapon = ri::kWeaponKokiri;
    CHECK(ro::WireCause(sword, ri::Attribute(sword)) == 1);
    sword.weapon = ri::kWeaponHammer;
    CHECK(ro::WireCause(sword, ri::Attribute(sword)) == 11);
    sword.weapon = ri::kWeaponStick;
    CHECK(ro::WireCause(sword, ri::Attribute(sword)) == 0);   // (no stick cause: its rows act on our own enemies)
    ri::Hit made = shot;
    made.runner_made = true;
    CHECK(ro::WireCause(made, ri::Attribute(made)) == 0);     // (a Runner-made actor's hit is never an item hit)
    ri::Hit player = shot;
    player.target_enemy = false;
    CHECK(ro::WireCause(player, ri::Attribute(player)) == 0); // (nothing acts on a player)
}

TEST_CASE("rogue items owner P2: a cause is sent only for an item a cond row covers") {
    const std::vector<ri::Owned> razor{{ra::Find("razor_boomerang"), 2}};
    CHECK_FALSE(ro::HasCond(razor, ri::Item::boomerang, ri::kWeaponNone));
    const std::vector<ri::Owned> frost{{ra::Find("razor_boomerang"), 2}, {ra::Find("frost_boomerang"), 1}};
    CHECK(ro::HasCond(frost, ri::Item::boomerang, ri::kWeaponNone));
    CHECK_FALSE(ro::HasCond(frost, ri::Item::bow, ri::kWeaponNone));
    const std::vector<ri::Owned> guard{{ra::Find("frost_guard"), 3}};   // (on_attacker: P4)
    CHECK_FALSE(ro::HasCond(guard, ri::Item::shield, ri::kWeaponNone));
}

TEST_CASE("rogue items owner P2: a player's picks own their live item rows only") {
    lv::Picks p;
    p.rows = {{IdOf("razor_boomerang"), 7}, {IdOf("frost_boomerang"), 2}, {IdOf("bomb_bloom"), 3}, {lv::kFillerHeart, 1},
              {0xFF, 1}};
    const auto owned = ro::OwnedOf(p);
    const bool frost_live = ra::Find("frost_boomerang")->live;
    REQUIRE(owned.size() == (frost_live ? 2u : 1u));   // (bomb_bloom: no item row; filler and unknown: left out)
    CHECK(owned[0].row->id == "razor_boomerang");
    CHECK(owned[0].level == 3);   // (clamped to its 3 levels)
    if (frost_live) CHECK(owned[1].row->id == "frost_boomerang");
}

TEST_CASE("rogue items owner P2: the hitter's cond rows are rolled by the hit's cause, once per row") {
    // (a trial row armed by the dev command acts here as a live one would: the owner rolls what the hitter owns)
    const std::vector<ri::Owned> owned{{ra::Find("frost_boomerang"), 3}, {ra::Find("razor_boomerang"), 3},
                                       {ra::Find("frost_hammer"), 3}, {ra::Find("frost_blade"), 3},
                                       {ra::Find("frost_guard"), 3}};
    const auto boomerang = ro::Conds(owned, 9, 1234);
    REQUIRE(boomerang.size() == 1);   // (L3 100 %: always; razor is no cond row)
    CHECK(boomerang[0].row->id == "frost_boomerang");
    CHECK(boomerang[0].type == 1);
    const auto hammer = ro::Conds(owned, 11, 99);
    REQUIRE(hammer.size() == 1);
    CHECK(hammer[0].row->id == "frost_hammer");
    CHECK(ro::Conds(owned, 2, 5).empty());     // (an arrow: no bow cond row owned)
    CHECK(ro::Conds(owned, 0, 5).empty());     // (unknown: an older game, or no cond row of the hitter's)
    CHECK(ro::Conds(owned, 13, 5).empty());    // (killed)
    int frozen = 0;
    for (std::uint64_t seed = 1; seed <= 200; ++seed) frozen += ro::Conds(owned, 1, seed).empty() ? 0 : 1;
    CHECK(frozen > 30);    // frost_blade L3 30 %: some, not all
    CHECK(frozen < 100);
    // the same seed, the same answer (one roll per hit)
    CHECK(ro::Conds(owned, 1, 77).size() == ro::Conds(owned, 1, 77).size());
}

TEST_CASE("rogue items owner W3: Bomb Bloom's element rows by its made actor (ours only, no cause)") {
    const std::vector<ri::Owned> owned{{ra::Find("frost_bloom"), 3}, {ra::Find("frost_bombs"), 3}};
    int frozen = 0;
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        const auto c = ro::Conds(owned, 0, seed, "bomb_bloom");
        if (c.empty()) continue;
        ++frozen;
        REQUIRE(c.size() == 1);
        CHECK(c[0].row->id == "frost_bloom");   // (never the player's own bombs' row)
        CHECK(c[0].type == 1);
    }
    CHECK(frozen > 100);   // L3 70 %
    CHECK(frozen < 200);
    CHECK(ro::Conds(owned, 0, 3, "dins_ember").empty());   // (no row of that weapon)
    CHECK(ro::Conds(owned, 7, 3).size() == 1);             // (our own bomb: frost_bombs, L3 100 %)
    CHECK(ro::Conds(owned, 7, 3)[0].row->id == "frost_bombs");
    CHECK(ro::HasCond(owned, ri::Item::effect, ri::kWeaponNone, "bomb_bloom"));
    CHECK_FALSE(ro::HasCond(owned, ri::Item::effect, ri::kWeaponNone, "chu_pack"));
    ro::Clear();
    ro::Note(1, 0, 0x4000, false, "bomb_bloom");   // (another player's made hit: never)
    ro::Note(1, 0, 0x4000, true, "no_such_row");
    CHECK_FALSE(ro::Pending());
    ro::Note(1, 0, 0x4000, true, "bomb_bloom");
    const auto due = ro::Take(0);
    REQUIRE(due.size() == 1);
    CHECK(due[0].of == "bomb_bloom");
    CHECK(due[0].ours);
}

TEST_CASE("rogue items owner P2: the due queue: item causes only, taken once, old ones dropped") {
    ro::Clear();
    CHECK_FALSE(ro::Pending());
    ro::Note(2, 0, 0x1000, false);     // (unknown cause)
    ro::Note(2, 13, 0x1000, false);    // (killed)
    ro::Note(2, 9, 0, false);          // (no actor)
    CHECK_FALSE(ro::Pending());
    ro::Note(2, 9, 0x1000, false);
    ro::Note(1, 1, 0x2000, true);
    CHECK(ro::Pending());
    const auto now = ro::Take(~0ull >> 1);   // (far later: all dropped)
    CHECK(now.empty());
    CHECK_FALSE(ro::Pending());
    for (int i = 0; i < 40; ++i) ro::Note(3, 7, 0x3000 + static_cast<std::uint64_t>(i), false);
    const auto due = ro::Take(0);   // (a clock before them: kept)
    REQUIRE(due.size() == ro::kMaxDue);
    CHECK(due.front().actor == 0x3000 + 8);   // (the oldest dropped)
    CHECK(due.back().player == 3);
    CHECK_FALSE(due.back().ours);
    CHECK(ro::Take(0).empty());
}
