// SPDX-License-Identifier: GPL-3.0-or-later
// Tests for the Trial of Courage's Momentum (lichii/hook/coop_rogue_momentum.cpp, design-trial-momentum-0153): what
// gives a level, what takes it, and the clock that stands.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

#include "coop_rogue_momentum.h"

namespace mo = CoopRogueMomentum;

namespace {

// A player at 30 frames a second: each Play steps frames of one command with an enemy at `near`.
struct Player {
    mo::Momentum m;
    std::uint64_t now = 1000;
    std::optional<float> near = 3.0f;
    int asked = 0;

    int Step(mo::Feed f) {
        now += 33;
        f.now_ms = now;
        return m.Step(f, [this] {
            ++asked;
            return near;
        });
    }
    int Play(std::string_view command, int frames) {
        for (int i = 0; i < frames; ++i) {
            mo::Feed f;
            f.command = command;
            f.frame = static_cast<float>(i);
            Step(f);
        }
        return m.Level();
    }
    // A roll and the run after it: about 0.8 s.
    int Roll() {
        Play("Rolling", 15);
        return Play("Run", 10);
    }
};

}  // namespace

TEST_CASE("rogue momentum: the evasive commands, a jump strike's two are one move, the landings none") {
    CHECK(mo::MoveOf("Rolling") == mo::Move::roll);
    CHECK(mo::MoveOf("SideStep") == mo::Move::side_hop);
    CHECK(mo::MoveOf("BackFlip") == mo::Move::back_flip);
    CHECK(mo::MoveOf("CutJumpSt") == mo::Move::jump_strike);
    CHECK(mo::MoveOf("CutJumpEd") == mo::Move::jump_strike);
    for (const char* c : {"SideStepLand", "CutJumpLand", "Run", "Wait", "Jump", "", "rolling"}) {
        CHECK(mo::MoveOf(c) == mo::Move::none);
    }
}

TEST_CASE("rogue momentum: a move near an enemy gives one level, up to the top") {
    Player p;
    CHECK(p.Play("Run", 30) == 0);
    CHECK(p.asked == 0);  // (the enemies are only looked for when a move begins)
    for (int i = 1; i <= 8; ++i) {
        CHECK(p.Roll() == std::min(i, mo::kTop));
    }
    CHECK(p.asked == 8);
}

TEST_CASE("rogue momentum: no enemy within reach gives nothing") {
    Player p;
    p.near = std::nullopt;
    CHECK(p.Roll() == 0);
    p.near = mo::kNearM + 0.1f;
    CHECK(p.Roll() == 0);
    p.near = mo::kNearM;
    CHECK(p.Roll() == 1);
}

TEST_CASE("rogue momentum: each kind of move counts, once each") {
    Player p;
    p.Play("SideStep", 12);
    p.Play("SideStepLand", 5);
    CHECK(p.m.Level() == 1);
    p.Play("BackFlip", 20);
    CHECK(p.m.Level() == 2);
    p.Play("Wait", 5);
    p.Play("CutJumpSt", 10);
    p.Play("CutJumpEd", 15);  // (its frames begin anew: the same strike)
    p.Play("CutJumpLand", 5);
    CHECK(p.m.Level() == 3);
}

TEST_CASE("rogue momentum: a chained roll counts by its frame going back, never faster than the gap") {
    Player p;
    p.Play("Rolling", 15);
    p.Play("Rolling", 15);  // (15 frames: 495 ms after the first)
    CHECK(p.m.Level() == 2);
    p.Play("Rolling", 5);
    CHECK(p.m.Level() == 3);
    p.Play("Rolling", 5);  // 165 ms later: under kMoveGapMs
    CHECK(p.m.Level() == 3);
    // an unread frame is no new move
    mo::Feed f;
    f.command = "Rolling";
    p.Step(f);
    CHECK(p.m.Level() == 3);
}

TEST_CASE("rogue momentum: one level goes every kDecayMs without a move") {
    Player p;
    p.Play("Rolling", 1);
    p.Play("Run", 15);
    p.Play("Rolling", 1);
    REQUIRE(p.m.Level() == 2);
    const std::uint64_t at = p.now;
    while (p.m.Level() == 2) p.Play("Run", 1);
    CHECK(p.now - at >= mo::kDecayMs);
    CHECK(p.now - at < mo::kDecayMs + 40);
    while (p.m.Level() == 1) p.Play("Run", 1);
    CHECK(p.now - at >= 2 * mo::kDecayMs);
    CHECK(p.now - at < 2 * mo::kDecayMs + 40);
    CHECK(p.Play("Run", 300) == 0);
    // from 0 a level starts with its whole time
    p.Play("Rolling", 1);
    CHECK(p.Play("Run", 100) == 1);
}

TEST_CASE("rogue momentum: a hit that took life takes it all, also while frozen, no hit takes nothing") {
    Player p;
    p.Roll();
    REQUIRE(p.Roll() == 2);
    mo::Feed f;
    f.command = "Damage";
    f.hits = 0;  // (a warded or dodged hit is not counted by the caller)
    CHECK(p.Step(f) == 2);
    f.hits = 1;
    CHECK(p.Step(f) == 0);
    REQUIRE(p.Roll() == 1);
    f.frozen = true;
    f.hits = 3;
    CHECK(p.Step(f) == 0);
}

TEST_CASE("rogue momentum: the clock stands while frozen, and a move that lasts through it is no new one") {
    Player p;
    p.Roll();
    REQUIRE(p.Roll() == 2);
    p.Play("Rolling", 5);
    REQUIRE(p.m.Level() == 3);
    mo::Feed held;
    held.frozen = true;
    for (int i = 0; i < 600; ++i) p.Step(held);  // 20 s of a pick screen
    CHECK(p.m.Level() == 3);
    mo::Feed on;
    on.command = "Rolling";
    on.frame = 5.0f;
    CHECK(p.Step(on) == 3);
    // a stall between two steps is not 4 s of standing still
    p.now += 60000;
    CHECK(p.Step(on) == 3);
}

TEST_CASE("rogue momentum: off (a form, downed) is 0, and Reset forgets everything") {
    Player p;
    p.Roll();
    REQUIRE(p.Roll() == 2);
    mo::Feed off;
    off.off = true;
    off.command = "Rolling";
    CHECK(p.Step(off) == 0);
    CHECK(p.Roll() == 1);
    CHECK_FALSE(p.m.TopReached());
    for (int i = 0; i < 4; ++i) p.Roll();
    CHECK(p.m.TopReached());
    p.Step(off);
    CHECK(p.m.TopReached());  // (of this run)
    p.m.Reset();
    CHECK_FALSE(p.m.TopReached());
    CHECK(p.m.Level() == 0);
    CHECK(p.Roll() == 1);
}

TEST_CASE("rogue momentum: Sure Footing, a hit takes some levels only, each hit of the frame") {
    Player p;
    for (int i = 0; i < 5; ++i) p.Roll();
    REQUIRE(p.m.Level() == 5);
    mo::Feed f;
    f.hits = 1;
    f.hit_levels = 2;
    CHECK(p.Step(f) == 3);
    f.hits = 2;
    CHECK(p.Step(f) == 0);
    p.Roll();
    f.hits = 4000000000u;
    CHECK(p.Step(f) == 0);
}

TEST_CASE("rogue momentum: Full Stride, a time after reaching the top, not longer by staying there, over at a hit") {
    Player p;
    const auto roll = [&p](std::uint32_t burst) {
        for (int i = 0; i < 25; ++i) {
            mo::Feed f;
            f.command = i < 15 ? "Rolling" : "Run";
            f.frame = static_cast<float>(i);
            f.burst_ms = burst;
            p.Step(f);
        }
        return p.m.Level();
    };
    while (roll(3000) < mo::kTop) CHECK_FALSE(p.m.Bursting());
    CHECK(p.m.Bursting());
    roll(3000);
    roll(3000);
    CHECK(p.m.Bursting());   // 2.5 s after the top
    roll(3000);
    CHECK(p.m.Level() == mo::kTop);
    CHECK_FALSE(p.m.Bursting());   // (still at the top: not started again)
    mo::Feed hit;
    hit.hits = 1;
    hit.hit_levels = 2;
    p.Step(hit);
    CHECK(roll(3000) == 4);
    CHECK(roll(3000) == 5);
    CHECK(p.m.Bursting());         // (left and reached again)
    p.Step(hit);
    CHECK_FALSE(p.m.Bursting());
    // not owned: nothing
    roll(0);
    CHECK(roll(0) == 5);
    CHECK_FALSE(p.m.Bursting());
}

TEST_CASE("rogue momentum: the timers' factor by level") {
    CHECK(mo::PermilleOf(0) == 1000);
    CHECK(mo::PermilleOf(1) == 970);
    CHECK(mo::PermilleOf(mo::kTop) == 850);
    CHECK(mo::PermilleOf(-1) == 1000);
    CHECK(mo::PermilleOf(9) == 850);
}
