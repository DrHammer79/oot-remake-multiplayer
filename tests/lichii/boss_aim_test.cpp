// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-target-steer-0142 phase 1: the boss aim rules (coop_boss_aim.h).
#include <doctest/doctest.h>

#include <vector>

#include "coop_boss_aim.h"

using CoopBossAim::Board;
using CoopBossAim::Candidate;
using CoopBossAim::Policy;
namespace proto = coop::protocol;

namespace {
constexpr std::uint64_t kBoss = 0x1000;
Candidate At(std::uint8_t player, float x, bool ok = true) { return Candidate{player, {x, 0.0f, 0.0f}, ok}; }
}  // namespace

TEST_CASE("boss aim: Gohma is steered, the others not yet") {
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Gohma"));
    CHECK_FALSE(CoopBossAim::Steered("Enemy_DungeonBoss_Dodongo"));
    CHECK_FALSE(CoopBossAim::Steered("Enemy_DungeonBoss_PhantomGanon"));
}

TEST_CASE("boss aim: the nearest, kept until another is 2 m nearer") {
    Policy p;
    const proto::Vec3 boss{0, 0, 0};
    std::vector<Candidate> c{At(0, 10.0f), At(2, 5.0f)};
    auto pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 2);
    CHECK(pick->changed);
    // Our Link walks to 4 m: 1 m nearer than P2 only: she stays on P2.
    c[0].at[0] = 4.0f;
    pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 2);
    CHECK_FALSE(pick->changed);
    // 2.5 m nearer: she turns.
    c[0].at[0] = 2.5f;
    pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    CHECK(pick->changed);
}

TEST_CASE("boss aim: a player not ok or outside the area is never chosen") {
    Policy p;
    const proto::Vec3 boss{0, 0, 0};
    std::vector<Candidate> c{At(0, 30.0f), At(2, 1.0f, false), At(3, CoopBossAim::kAreaM + 1.0f)};
    auto pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    // The chosen one leaves (downed, parked, left): the next nearest the same frame.
    c = {At(0, 30.0f, false), At(3, 10.0f)};
    pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 3);
    CHECK(pick->changed);
    // Nobody: no pick, the game's own target stays.
    c = {At(3, 100.0f)};
    CHECK_FALSE(p.Choose(kBoss, boss, c));
}

TEST_CASE("boss aim: the board carries the pick and each hit once, to its player only") {
    Board owner;
    owner.SetSelf(1);
    bool fresh = false;
    CHECK_FALSE(owner.Out(kBoss, 0, &fresh));  // not steered: no component
    owner.Own(kBoss, std::uint8_t{0});         // our own Link: sent as our number
    auto out = owner.Out(kBoss, 0, &fresh);
    REQUIRE(out);
    CHECK(out->player == 1);
    CHECK(fresh);
    out = owner.Out(kBoss, 10, &fresh);
    CHECK_FALSE(fresh);  // nothing new
    owner.Own(kBoss, std::uint8_t{2});
    CHECK(owner.Hit(kBoss, 2, 4, {1.0f, 2.0f, 3.0f}, 100) == 1);
    out = owner.Out(kBoss, 200, &fresh);
    REQUIRE(out);
    CHECK(fresh);
    CHECK(out->player == 2);
    REQUIRE(out->hits.size() == 1);
    CHECK(out->hits[0].quarters == 4);

    Board two, three;
    two.In(0x2000, *out, 2, {9.0f, 0.0f, 0.0f});
    two.In(0x2000, *out, 2, {9.0f, 0.0f, 0.0f});  // the same sample again: taken once
    three.In(0x3000, *out, 3, {9.0f, 0.0f, 0.0f});
    const auto given = two.TakeOurs();
    REQUIRE(given.size() == 1);
    CHECK(given[0].quarters == 4);
    CHECK(given[0].from[0] == 9.0f);
    CHECK(three.TakeOurs().empty());
    CHECK(two.AimedAt(0x2000) == std::optional<std::uint8_t>(2));
    // The hit rides the samples for kHitShowUs, then is dropped.
    out = owner.Out(kBoss, 100 + CoopBossAim::kHitShowUs, &fresh);
    REQUIRE(out);
    CHECK(out->hits.empty());
    // A boss we no longer own: forgotten.
    owner.KeepOwned({});
    CHECK_FALSE(owner.Out(kBoss, 0, &fresh));
}

TEST_CASE("boss aim: quarters are capped at the wire's most") {
    Board b;
    b.SetSelf(1);
    b.Hit(kBoss, 2, 1000, {0, 0, 0}, 0);
    const auto out = b.Out(kBoss, 1, nullptr);
    REQUIRE(out);
    CHECK(out->hits[0].quarters == proto::kMaxBossAimQuarters);
}
