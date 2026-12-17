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

TEST_CASE("boss aim: the bosses with a clean N4 row are steered, the others not") {
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Gohma"));
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Dodongo"));  // phase 3: the clean N4 rows
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Barinade"));
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Volvagia"));
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Ganon"));
    CHECK(CoopBossAim::Steered("Enemy_DungeonBoss_Ganon_SecondHalfBattle"));
    // Phase 1b's rows: steered only with boss_steer_all; the first six either way.
    for (const auto all : CoopBossAim::kSteeredAllBosses) {
        CHECK(CoopBossAim::Steered(all, true));
        CHECK_FALSE(CoopBossAim::Steered(all, false));
        CHECK_FALSE(CoopBossAim::NotSteeredWhy(all).has_value());
    }
    for (const auto first : CoopBossAim::kSteeredBosses) {
        CHECK(CoopBossAim::Steered(first, false));
        CHECK(CoopBossAim::Steered(first, true));
    }
    for (const char* name : {"Enemy_DungeonBoss_PhantomGanon", "Enemy_DungeonBoss_Ganondorf", "Enemy_DungeonBoss_BongoBongo",
                             "Enemy_MiddleBoss_IronKnuckle_Nabooru", "Enemy_MiddleBoss_Lizalfos"}) {
        CHECK(CoopBossAim::Steered(name, true));
    }
    // Failed N4 checks: never steered, each with its reason.
    for (const auto& n : CoopBossAim::kNotSteered) {
        CHECK_FALSE(CoopBossAim::Steered(n.actor, true));
        REQUIRE(CoopBossAim::NotSteeredWhy(n.actor).has_value());
        CHECK_FALSE(CoopBossAim::NotSteeredWhy(n.actor)->empty());
    }
    for (const char* open : {"Enemy_DungeonBoss_Twinrova", "Enemy_DeadHand",
                             "Enemy_DungeonBoss_BongoBongo_LeftHand", "Enemy_MiddleBoss_GerudoThief"}) {
        CHECK_FALSE(CoopBossAim::Steered(open, true));
        CHECK(CoopBossAim::NotSteeredWhy(open).has_value());
    }
    CHECK_FALSE(CoopBossAim::NotSteeredWhy("Enemy_DungeonBoss_Gohma").has_value());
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

TEST_CASE("boss aim P4: a copy keeps the owner's pick for Barinade's slot 0 (her beam's aim)") {
    // The owner's game picks P3 for Barinade; P2's copy of her goes at P3's copy, P3's own copy at P3's Link.
    REQUIRE(CoopBossAim::Steered("Enemy_DungeonBoss_Barinade"));
    Board owner;
    owner.SetSelf(1);
    owner.Own(kBoss, std::uint8_t{3});
    bool fresh = false;
    const auto out = owner.Out(kBoss, 10, &fresh);
    REQUIRE(out);
    CHECK(fresh);
    CHECK(out->player == 3);
    Board two, three;
    two.In(0x2000, *out, 2, {0, 0, 0});
    three.In(0x3000, *out, 3, {0, 0, 0});
    CHECK(two.AimedAt(0x2000) == std::optional<std::uint8_t>(3));
    CHECK(three.AimedAt(0x3000) == std::optional<std::uint8_t>(3));
    // The owner's own Link (player 0 in its policy) goes out as its own number.
    owner.Own(kBoss, std::uint8_t{0});
    CHECK(owner.Out(kBoss, 11, &fresh)->player == 1);
    CHECK(fresh);
}

TEST_CASE("boss aim: quarters are capped at the wire's most") {
    Board b;
    b.SetSelf(1);
    b.Hit(kBoss, 2, 1000, {0, 0, 0}, 0);
    const auto out = b.Out(kBoss, 1, nullptr);
    REQUIRE(out);
    CHECK(out->hits[0].quarters == proto::kMaxBossAimQuarters);
}

TEST_CASE("boss aim P2: the last hitter for 4 s, a stunned boss the nearest") {
    Policy p;
    const proto::Vec3 boss{0, 0, 0};
    std::vector<Candidate> c{At(0, 3.0f), At(2, 12.0f), At(3, 50.0f)};
    // Nearest: our Link.
    auto pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    CHECK(pick->why == CoopBossAim::Why::nearest);
    // P2 hit her: she turns to P2, far as P2 is.
    CoopBossAim::Mood mood;
    mood.hitter = 2;
    pick = p.Choose(kBoss, boss, c, mood);
    REQUIRE(pick);
    CHECK(pick->player == 2);
    CHECK(pick->changed);
    CHECK(pick->why == CoopBossAim::Why::hitter);
    // Stunned: the nearest again, hitter or not.
    mood.stunned = true;
    pick = p.Choose(kBoss, boss, c, mood);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    CHECK(pick->changed);
    CHECK(pick->why == CoopBossAim::Why::stunned);
    // A hitter outside her area (P3, 50 m) or not ok is never chosen.
    mood = {};
    mood.hitter = 3;
    pick = p.Choose(kBoss, boss, c, mood);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    c[1].ok = false;
    mood.hitter = 2;
    pick = p.Choose(kBoss, boss, c, mood);
    REQUIRE(pick);
    CHECK(pick->player == 0);
}

TEST_CASE("boss aim P2: the board keeps the hitter for kHitterUs and the stun as last said") {
    Board b;
    CHECK_FALSE(b.MoodOf(kBoss, 10).hitter);
    b.Stunned(kBoss, false);  // nothing kept for a boss never marked
    b.HitBy(kBoss, 2, 1000);
    CHECK(b.MoodOf(kBoss, 1000).hitter == std::optional<std::uint8_t>(2));
    CHECK(b.MoodOf(kBoss, 1000 + CoopBossAim::kHitterUs - 1).hitter == std::optional<std::uint8_t>(2));
    CHECK_FALSE(b.MoodOf(kBoss, 1000 + CoopBossAim::kHitterUs).hitter);
    b.HitBy(kBoss, 0, 2000);  // our Link
    CHECK(b.MoodOf(kBoss, 2000).hitter == std::optional<std::uint8_t>(0));
    b.Stunned(kBoss, true);
    CHECK(b.MoodOf(kBoss, 2000).stunned);
    b.Stunned(kBoss, false);
    CHECK_FALSE(b.MoodOf(kBoss, 2000).stunned);
    // A boss no longer steered here: forgotten.
    b.KeepOwned({});
    CHECK_FALSE(b.MoodOf(kBoss, 2000).hitter);
}

TEST_CASE("boss aim: a hit after the boss left the reads, or from a new owner, is still taken") {
    // review-0144-ay: an Owned entry is dropped whenever its boss is missing from a frame's reads (KeepOwned); its
    // next hit must not restart at seq 1, or the copy (seq_in already past it) drops every hit until the count
    // catches up. A hand-over to another game (owner down, away, left) starts that game's own count: taken too.
    Board a;
    a.SetSelf(1);
    a.Own(kBoss, std::uint8_t{2});
    a.Hit(kBoss, 2, 4, {0, 0, 0}, 0);
    a.Hit(kBoss, 2, 4, {0, 0, 0}, 0);
    bool fresh = false;
    auto out = a.Out(kBoss, 10, &fresh);
    REQUIRE(out);
    Board two;
    two.In(0x2000, *out, 2, {0, 0, 0}, 1);
    CHECK(two.TakeOurs().size() == 2);
    a.KeepOwned({});  // one frame with no read of it
    a.Own(kBoss, std::uint8_t{2});
    a.Hit(kBoss, 2, 8, {0, 0, 0}, 20);
    out = a.Out(kBoss, 30, &fresh);
    REQUIRE(out);
    two.In(0x2000, *out, 2, {0, 0, 0}, 1);
    auto given = two.TakeOurs();
    REQUIRE(given.size() == 1);
    CHECK(given[0].quarters == 8);

    Board c;  // player 3's game takes the boss over: its own count from 1
    c.SetSelf(3);
    c.Own(kBoss, std::uint8_t{2});
    CHECK(c.Hit(kBoss, 2, 12, {0, 0, 0}, 0) == 1);
    out = c.Out(kBoss, 10, &fresh);
    REQUIRE(out);
    two.In(0x2000, *out, 2, {0, 0, 0}, 3);
    given = two.TakeOurs();
    REQUIRE(given.size() == 1);
    CHECK(given[0].quarters == 12);
}

// design-boss-owner-model-0144 phase 1b: a steered boss keeps someone to go at.
TEST_CASE("boss aim keeper: idle for kIdleUs -> another player for a while, the same one set again when alone") {
    using CoopBossAim::Keeper;
    Keeper k;
    Keeper::Seen seen;
    seen.sign = 7;
    seen.actor_target = true;
    seen.aimed = 2;
    CHECK_FALSE(k.See(kBoss, 0, seen).idle);
    // Acting (a changed sign or a hit) keeps it from idling.
    seen.sign = 8;
    CHECK_FALSE(k.See(kBoss, CoopBossAim::kIdleUs - 1, seen).idle);
    seen.hit = true;
    CHECK_FALSE(k.See(kBoss, 2 * CoopBossAim::kIdleUs - 2, seen).idle);
    seen.hit = false;
    // Its first place is acting; a bob under kMovedM is not (moving kMovedM is: the test below).
    seen.at = coop::protocol::Vec3{0.0f, 0.0f, 0.0f};
    CHECK_FALSE(k.See(kBoss, 2 * CoopBossAim::kIdleUs - 1, seen).idle);
    seen.at = coop::protocol::Vec3{0.5f, 0.2f, 0.0f};
    const std::uint64_t t = 3 * CoopBossAim::kIdleUs;
    const auto said = k.See(kBoss, t, seen);
    REQUIRE(said.idle);
    REQUIRE(said.avoided);
    CHECK(*said.avoided == 2);
    CHECK(k.TakeForce(kBoss));
    CHECK_FALSE(k.TakeForce(kBoss));
    // P2 is avoided while others are ok; with P2 alone it stays ok.
    std::vector<Candidate> c{At(0, 10.0f), At(2, 5.0f)};
    k.Filter(kBoss, t + 1, c);
    CHECK(c[0].ok);
    CHECK_FALSE(c[1].ok);
    Policy p;
    const auto pick = p.Choose(kBoss, {0, 0, 0}, c);
    REQUIRE(pick);
    CHECK(pick->player == 0);  // our Link, P2 being avoided
    std::vector<Candidate> alone{At(2, 5.0f)};
    k.Filter(kBoss, t + 1, alone);
    CHECK(alone[0].ok);
    // The avoid ends after kIdleAvoidUs.
    std::vector<Candidate> later{At(0, 10.0f), At(2, 5.0f)};
    k.Filter(kBoss, t + CoopBossAim::kIdleAvoidUs, later);
    CHECK(later[1].ok);
    // The next idle is a whole kIdleUs after the last.
    CHECK_FALSE(k.See(kBoss, t + CoopBossAim::kIdleUs - 1, seen).idle);
    CHECK(k.See(kBoss, t + CoopBossAim::kIdleUs, seen).idle);
}

TEST_CASE("boss aim keeper: a lost target is said once per loss, only after it held one") {
    using CoopBossAim::Keeper;
    Keeper k;
    Keeper::Seen none;
    none.sign = 1;
    // Never held an actor (an intro): no loss.
    CHECK_FALSE(k.See(kBoss, 0, none).lost);
    CHECK_FALSE(k.See(kBoss, 10 * CoopBossAim::kLostUs, none).lost);
    Keeper::Seen held = none;
    held.actor_target = true;
    k.See(kBoss, 11 * CoopBossAim::kLostUs, held);
    const std::uint64_t t = 12 * CoopBossAim::kLostUs;
    CHECK_FALSE(k.See(kBoss, t, none).lost);
    CHECK_FALSE(k.See(kBoss, t + CoopBossAim::kLostUs - 1, none).lost);
    const auto said = k.See(kBoss, t + CoopBossAim::kLostUs, none);
    CHECK(said.lost);
    CHECK(said.lost_us == CoopBossAim::kLostUs);
    CHECK_FALSE(k.See(kBoss, t + 2 * CoopBossAim::kLostUs, none).lost);  // once
    k.See(kBoss, t + 3 * CoopBossAim::kLostUs, held);                     // held again: a new loss may be said
    k.See(kBoss, t + 4 * CoopBossAim::kLostUs, none);
    CHECK(k.See(kBoss, t + 5 * CoopBossAim::kLostUs, none).lost);
    // A boss that leaves the list is forgotten.
    const std::uint64_t other = 0x2000;
    k.Keep(std::span<const std::uint64_t>(&other, 1));
    CHECK_FALSE(k.TakeForce(kBoss));
}

TEST_CASE("boss aim keeper: a boss that moves kMovedM in one looping animation is acting, not idle") {
    using CoopBossAim::Keeper;
    Keeper k;
    Keeper::Seen seen;
    seen.sign = 1;
    seen.actor_target = true;
    seen.at = coop::protocol::Vec3{0.0f, 0.0f, 0.0f};
    k.See(kBoss, 0, seen);
    seen.at = coop::protocol::Vec3{CoopBossAim::kMovedM, 0.0f, 0.0f};
    CHECK_FALSE(k.See(kBoss, CoopBossAim::kIdleUs, seen).idle);  // it walked: acting
    CHECK(k.See(kBoss, 2 * CoopBossAim::kIdleUs, seen).idle);    // stood there since
}

// design-boss-darklink-morpha-0144 phase C1: Morpha and her tentacles go at every player on land; the grab keeps ours.
TEST_CASE("boss aim C1: Morpha and her tentacles are steered with boss_steer_all, with a land filter") {
    CHECK(CoopBossAim::Steered(CoopBossAim::kMorpha, true));
    CHECK(CoopBossAim::Steered(CoopBossAim::kMorphaTentacle, true));
    CHECK_FALSE(CoopBossAim::Steered(CoopBossAim::kMorpha, false));
    CHECK_FALSE(CoopBossAim::NotSteeredWhy(CoopBossAim::kMorpha).has_value());
    CHECK(CoopBossAim::LandOnly(CoopBossAim::kMorpha));
    CHECK_FALSE(CoopBossAim::LandOnly("Enemy_DungeonBoss_Gohma"));
    CHECK_FALSE(CoopBossAim::LandOnly(CoopBossAim::kMorphaTentacle));  // it follows her pick
    REQUIRE(CoopBossAim::FollowsRoot(CoopBossAim::kMorphaTentacle));
    CHECK(*CoopBossAim::FollowsRoot(CoopBossAim::kMorphaTentacle) == CoopBossAim::kMorpha);
    CHECK_FALSE(CoopBossAim::FollowsRoot(CoopBossAim::kMorpha));
    CHECK_FALSE(CoopBossAim::FollowsRoot("Enemy_DungeonBoss_BongoBongo_LeftHand"));
}

TEST_CASE("boss aim C1: a swimmer is filtered out, nobody on land -> our own Link") {
    Policy p;
    const proto::Vec3 boss{0, 0, 0};
    // P2 swims nearest, P3 on land farther: P3.
    std::vector<Candidate> c{At(0, 20.0f), At(2, 2.0f), At(3, 10.0f)};
    CoopBossAim::FilterLand(c, 1u << 2);
    auto pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 3);
    // Both others swim: our own Link (always a candidate, even in the water: the game reads it itself).
    c = {At(0, 20.0f), At(2, 2.0f), At(3, 10.0f)};
    CoopBossAim::FilterLand(c, (1u << 2) | (1u << 3) | 1u);
    pick = p.Choose(kBoss, boss, c);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    // The sample's InWater bit (kAsVarMoveBools[1]) is what says swimming; the others do not.
    CHECK(CoopBossAim::InWaterBits(1u << 1));
    CHECK_FALSE(CoopBossAim::InWaterBits(1u << 0));  // InAir
    CHECK_FALSE(CoopBossAim::InWaterBits(0));
}

TEST_CASE("boss aim C1: in the Spin (grab) Morpha and her tentacles keep our Link") {
    CHECK(CoopBossAim::KeepsOurLink(CoopBossAim::kMorpha, CoopBossAim::kMorphaSpin));
    CHECK(CoopBossAim::KeepsOurLink(CoopBossAim::kMorphaTentacle, CoopBossAim::kMorphaSpin));
    CHECK_FALSE(CoopBossAim::KeepsOurLink(CoopBossAim::kMorpha, 0));  // Slam
    CHECK_FALSE(CoopBossAim::KeepsOurLink(CoopBossAim::kMorpha, 4));  // Swarm
    CHECK_FALSE(CoopBossAim::KeepsOurLink(CoopBossAim::kMorpha, std::nullopt));  // not read: steered
    CHECK_FALSE(CoopBossAim::KeepsOurLink("Enemy_DungeonBoss_Gohma", CoopBossAim::kMorphaSpin));
    Policy p;
    const proto::Vec3 boss{0, 0, 0};
    std::vector<Candidate> c{At(0, 30.0f), At(2, 1.0f)};
    CoopBossAim::FilterOurLink(c);
    const auto pick = p.Choose(kBoss, boss, c, {}, true);  // even held, the grab takes our Link
    REQUIRE(pick);
    CHECK(pick->player == 0);
}

TEST_CASE("boss aim C1: the pick is kept through an attack, chosen anew between attacks") {
    Policy p;
    CoopBossAim::AttackHold hold;
    const proto::Vec3 boss{0, 0, 0};
    constexpr std::uint64_t kSlam = 0, kSwarm = std::uint64_t{4} << 32;
    std::uint64_t t = 1'000'000;
    std::vector<Candidate> c{At(0, 10.0f), At(2, 5.0f)};
    CHECK_FALSE(hold.Held(kBoss, t, kSlam));  // her first attack keys: a boundary
    auto pick = p.Choose(kBoss, boss, c, {}, hold.Held(kBoss, t, kSlam));
    REQUIRE(pick);
    CHECK(pick->player == 2);
    // In the attack: our Link walks right up to her, and hits her: she stays on P2.
    t += CoopBossAim::kAttackWindowUs;
    c[0].at[0] = 1.0f;
    CoopBossAim::Mood hit;
    hit.hitter = 0;
    REQUIRE(hold.Held(kBoss, t, kSlam));
    pick = p.Choose(kBoss, boss, c, hit, hold.Held(kBoss, t, kSlam));
    REQUIRE(pick);
    CHECK(pick->player == 2);
    CHECK_FALSE(pick->changed);
    // P2 goes into the water in the attack: no longer a candidate, so the hold lets go (never a swimmer).
    {
        auto w = c;
        CoopBossAim::FilterLand(w, 1u << 2);
        pick = p.Choose(kBoss, boss, w, {}, true);
        REQUIRE(pick);
        CHECK(pick->player == 0);
        pick = p.Choose(kBoss, boss, c, {}, false);  // back on land, nearer rule again: our Link (1 m)
        REQUIRE(pick);
        CHECK(pick->player == 0);
        c[0].at[0] = 10.0f;
        c[1].at[0] = 5.0f;
        pick = p.Choose(kBoss, boss, c, {}, false);
        REQUIRE(pick);
        CHECK(pick->player == 2);
    }
    // The next attack (her keys change): the pick is chosen anew.
    t += 1'000'000;
    c[0].at[0] = 1.0f;
    CHECK_FALSE(hold.Held(kBoss, t, kSwarm));
    pick = p.Choose(kBoss, boss, c, {}, false);
    REQUIRE(pick);
    CHECK(pick->player == 0);
    CHECK(pick->changed);
    // Keys that never move: held at most kAttackHoldMaxUs, then the plain rule.
    CHECK(hold.Held(kBoss, t + CoopBossAim::kAttackWindowUs, kSwarm));
    CHECK_FALSE(hold.Held(kBoss, t + CoopBossAim::kAttackHoldMaxUs, kSwarm));
    // Keys not read: never held, and the state is dropped.
    CHECK_FALSE(hold.Held(kBoss, t + 1, std::nullopt));
    CHECK_FALSE(hold.Held(kBoss, t + 2, kSwarm));  // fresh again: a boundary
}
