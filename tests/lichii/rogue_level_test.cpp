// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage: the level rules (lichii/hook/coop_rogue_level.h; reports/design-rogue-levelup.md 4.0, phase P0).
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <set>
#include <vector>

#include "coop_rogue_level.h"

namespace {

namespace lv = CoopRogueLevel;
using lv::Kind;

// A 6-row fake table (P0 only; the real one is coop_rogue_arsenal.h + P3's grant rows) and its 3 fillers.
constexpr std::array<lv::Row, 9> kTable{{
    {1, Kind::weapon, 5, lv::kAgesBoth, 0, 0, 0, false, "Bomb Bloom"},
    {2, Kind::weapon, 5, lv::kAgeAdult, 0, 0, 0, false, "Fire Arrow"},
    {3, Kind::ability, 3, lv::kAgesBoth, 0, 0, 0, false, "Nayru Shell"},
    {4, Kind::combo, 1, lv::kAgesBoth, 0, 1, 3, false, "Bomb Shell"},
    {5, Kind::grant, 1, lv::kAgesBoth, 2, 0, 0, false, "Heart Container"},
    {6, Kind::grant, 1, lv::kAgeChild, 1, 0, 0, false, "Slingshot"},
    {7, Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Heart Refill"},
    {8, Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Magic Refill"},
    {9, Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Ammo Refill"},
}};

std::uint32_t Formula(int l, int p) {
    const int b = 6 + 5 * (l - 1) + ((l - 1) * (l - 1)) / 2;
    return static_cast<std::uint32_t>(b * (10 + 6 * (p - 1)) / 10);
}

std::vector<std::uint8_t> Ids(const std::vector<lv::Offer>& o) {
    std::vector<std::uint8_t> v;
    for (const auto& x : o) v.push_back(x.id);
    return v;
}

}  // namespace

TEST_CASE("rogue level: the curve L1..30 for 1, 2, 4 and 16 players") {
    CHECK(lv::NeedFor(1, 1) == 6);
    CHECK(lv::NeedFor(2, 1) == 11);
    CHECK(lv::NeedFor(3, 1) == 18);
    CHECK(lv::NeedFor(10, 1) == 91);
    CHECK(lv::NeedFor(30, 1) == 571);
    CHECK(lv::NeedFor(1, 2) == 9);
    CHECK(lv::NeedFor(1, 4) == 16);
    CHECK(lv::NeedFor(1, 16) == 60);
    CHECK(lv::NeedFor(30, 16) == 5710);
    for (int p : {1, 2, 4, 16}) {
        for (int l = 1; l <= 30; ++l) {
            CHECK(lv::NeedFor(l, p) == Formula(l, p));
            if (l > 1) CHECK(lv::NeedFor(l, p) > lv::NeedFor(l - 1, p));
        }
    }
    CHECK(lv::NeedFor(0, 0) == lv::NeedFor(1, 1));     // (clamped)
    CHECK(lv::NeedFor(1, 99) == lv::NeedFor(1, 16));
}

TEST_CASE("rogue level: XP carries over and several levels fall due at once") {
    lv::Progress p;
    CHECK(lv::AddXp(p, 5, 1) == 0);
    CHECK(p.level == 1);
    CHECK(p.xp_into == 5);
    CHECK(lv::AddXp(p, 1 + 11 + 18 + 3, 1) == 3);      // 6, 11, 18 needed
    CHECK(p.level == 4);
    CHECK(p.xp_into == 3);
    // the party size taken when a level begins
    lv::Progress q;
    CHECK(lv::AddXp(q, 6, 2) == 1);
    CHECK(q.party == 2);
    CHECK(lv::AddXp(q, lv::NeedFor(2, 2) - 1, 1) == 0);   // (level 2 began with 2 players: its need is the 2-player one)
    CHECK(lv::AddXp(q, 1, 1) == 1);
    CHECK(q.party == 1);
}

TEST_CASE("rogue level: the same seed gives the same offers, another player, level or reroll others") {
    lv::Me me;
    const auto a = lv::Roll(42, 1, 3, 0, me, kTable);
    CHECK(a == lv::Roll(42, 1, 3, 0, me, kTable));
    REQUIRE(a.size() == 3);
    const std::set<std::uint8_t> distinct{a[0].id, a[1].id, a[2].id};
    CHECK(distinct.size() == 3);
    int differ = 0;
    for (std::uint64_t seed = 1; seed < 40; ++seed) {
        if (Ids(lv::Roll(seed, 1, 3, 0, me, kTable)) != Ids(lv::Roll(seed, 2, 3, 0, me, kTable))) ++differ;
        if (Ids(lv::Roll(seed, 1, 3, 0, me, kTable)) != Ids(lv::Roll(seed, 1, 3, 1, me, kTable))) ++differ;
    }
    CHECK(differ > 20);
    CHECK(lv::Seed(7, 2, 3, 1) == (7ull ^ (2ull * lv::kGolden) ^ (3ull << 8) ^ 1ull));
}

TEST_CASE("rogue level: slot, age, cap and max-level rules") {
    lv::Me child;
    CHECK(lv::Weight(kTable[1], child, kTable) == 0);   // Fire Arrow: adult only
    CHECK(lv::Weight(kTable[5], child, kTable) == 10);  // Slingshot: child
    lv::Me adult;
    adult.age = lv::kAgeAdult;
    CHECK(lv::Weight(kTable[1], adult, kTable) == 10);
    CHECK(lv::Weight(kTable[5], adult, kTable) == 0);
    lv::Me full;
    full.weapon_slots = 1;
    full.owned = {{1, 2}};
    CHECK(lv::Weight(kTable[1], full, kTable) == 0);    // no free weapon slot for a new one
    full.age = lv::kAgeAdult;
    CHECK(lv::Weight(kTable[1], full, kTable) == 0);
    CHECK(lv::Weight(kTable[0], full, kTable) == 20);   // an upgrade of mine: x2
    lv::Me maxed;
    maxed.owned = {{1, 5}, {5, 2}};
    CHECK(lv::Weight(kTable[0], maxed, kTable) == 0);   // at max level
    CHECK(lv::Weight(kTable[4], maxed, kTable) == 0);   // grant at its cap
    lv::Me low;
    low.hearts_low = true;
    CHECK(lv::Weight(kTable[4], low, kTable) == 20);    // grant x2 at or below half hearts
    CHECK(lv::Weight(kTable[0], low, kTable) == 10);
    for (int i = 6; i < 9; ++i) CHECK(lv::Weight(kTable[i], low, kTable) == 0);   // fillers never drawn
}

TEST_CASE("rogue level: combo weight and the combo row itself") {
    lv::Me me;
    me.owned = {{1, 1}};
    CHECK(lv::Weight(kTable[2], me, kTable) == 30);     // Nayru Shell pairs with my Bomb Bloom: x3
    CHECK(lv::Weight(kTable[0], me, kTable) == 20);     // owned x2 (its partner is not mine)
    CHECK(lv::Weight(kTable[3], me, kTable) == 0);      // the combo needs both partners
    me.owned = {{1, 1}, {3, 1}};
    CHECK(lv::Weight(kTable[0], me, kTable) == 60);     // owned x2, pairs with my Nayru Shell x3
    CHECK(lv::Weight(kTable[3], me, kTable) == 10);
}

TEST_CASE("rogue level: fillers fill a short roll in table order, auto-pick takes the highest weight") {
    lv::Me me;
    me.age = lv::kAgeAdult;
    me.owned = {{1, 5}, {2, 5}, {3, 3}, {5, 2}};       // only the combo is left
    const auto o = lv::Roll(9, 1, 2, 0, me, kTable);
    REQUIRE(o.size() == 3);
    CHECK(o[0] == lv::Offer{4, 10});
    CHECK(o[1] == lv::Offer{7, 0});
    CHECK(o[2] == lv::Offer{8, 0});
    me.owned = {{1, 5}, {2, 5}, {3, 3}, {4, 1}, {5, 2}};
    CHECK(Ids(lv::Roll(9, 1, 2, 0, me, kTable)) == std::vector<std::uint8_t>{7, 8, 9});
    const std::vector<lv::Offer> ties{{1, 10}, {2, 30}, {3, 30}};
    CHECK(lv::AutoPick(ties) == 1);
    CHECK(lv::AutoPick(std::vector<lv::Offer>{}) == -1);
    CHECK(lv::AutoPick(std::vector<lv::Offer>{{7, 0}, {8, 0}}) == 0);
}
