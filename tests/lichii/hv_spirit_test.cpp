// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <vector>

#include "coop_enemy_forms.h"
#include "coop_hv_spirit.h"

namespace {

namespace sp = CoopHvSpirit;
namespace action = CoopEnemyForms::action;

CoopDbno::Teammate Hero(std::uint8_t number, float x) {
    CoopDbno::Teammate t;
    t.number = number;
    t.in_game = true;
    t.scene = "Field";
    t.position = CoopDbno::Vec3{x, 0.0f, 0.0f};
    return t;
}

sp::Input At(std::uint64_t now_ms, const std::vector<CoopDbno::Teammate>& heroes) {
    sp::Input in;
    in.now_ms = now_ms;
    in.villain = true;
    in.free = true;
    in.hop_wait_ms = 3000;
    in.heroes = heroes;
    in.scene = "Field";
    return in;
}

}  // namespace

TEST_CASE("hv spirit: starts beside the nearest Hero, and not again when beside one") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 90.0f), Hero(3, 40.0f)};
    sp::Spirit s;
    CHECK(s.Step(At(0, heroes)).hop_to == 3);
    CHECK(s.Step(At(16, heroes)).hop_to == 0);  // asked once
    auto in = At(100, heroes);
    in.moved = false;  // refused (the Hero is busy): again after a short wait
    CHECK(s.Step(in).hop_to == 0);
    CHECK(s.Step(At(100 + sp::kRetryMs, heroes)).hop_to == 3);
    // Thrown out of an enemy next to a Hero: nothing to move.
    const std::vector<CoopDbno::Teammate> near{Hero(2, 5.0f)};
    auto out_of = At(9000, near);
    out_of.thrown_out = true;
    CHECK(s.Step(out_of).hop_to == 0);
    CHECK(s.At() == 2);
}

TEST_CASE("hv spirit: the button cycles the Heroes, with the host's wait") {
    std::vector<CoopDbno::Teammate> heroes{Hero(4, 2.0f), Hero(2, 50.0f), Hero(3, 60.0f)};
    heroes[2].state = CoopDbno::State::downed;  // a downed Hero is passed over
    sp::Spirit s;
    s.Step(At(0, heroes));
    CHECK(s.At() == 4);
    const auto press = [&](std::uint64_t now) {
        auto in = At(now, heroes);
        in.button = true;
        const sp::Output out = s.Step(in);
        s.Step(At(now + 16, heroes));  // let go
        return out;
    };
    CHECK(press(1000).hop_to == 2);  // wraps to the lowest number
    const sp::Output early = press(2000);
    CHECK(early.hop_to == 0);
    CHECK(early.wait_ms == 2000);
    CHECK(press(4000).hop_to == 4);
    auto zero = At(4100, heroes);
    zero.button = true;
    zero.hop_wait_ms = 0;  // the host set no wait
    CHECK(s.Step(zero).hop_to == 2);
}

TEST_CASE("hv spirit: one press leaves an enemy, held on it hops to the nearest Hero") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 30.0f), Hero(3, 80.0f)};
    sp::Spirit s;
    const auto step = [&](std::uint64_t now, bool button, bool formed) {
        auto in = At(now, heroes);
        in.button = button;
        in.formed = formed;
        return s.Step(in);
    };
    step(0, false, true);
    CHECK(step(100, true, true).release);
    CHECK(step(200, true, false).hop_to == 0);
    CHECK(step(100 + sp::kHoldMs, true, false).hop_to == 2);
    // A short press leaves and stays; the next press hops at once (no wait after leaving).
    step(2000, false, true);
    CHECK(step(2100, true, true).release);
    CHECK(step(2200, false, false).hop_to == 0);
    CHECK(step(2300, true, false).hop_to == 3);
}

TEST_CASE("hv spirit: a fall costs no life and goes back to a Hero") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 4.0f)};
    sp::Spirit s;
    auto in = At(0, heroes);
    in.life = 12;
    s.Step(in);
    const std::vector<CoopDbno::Teammate> far{Hero(2, 70.0f)};
    in = At(500, far);
    in.life = 8;  // the fall's damage
    in.free = false;
    const sp::Output hurt = s.Step(in);
    CHECK(hurt.set_life == 12);
    CHECK(hurt.hop_to == 0);  // not while the game is still putting Link back
    in = At(900, far);
    in.life = 12;
    CHECK(s.Step(in).hop_to == 2);
    // A Hero stays a Hero's business: a player who is not a Villain is never moved.
    in = At(1000, far);
    in.villain = false;
    in.void_out = true;
    CHECK(s.Step(in).hop_to == 0);
}

TEST_CASE("hv spirit: A opens plain doors, climbs and crawls only") {
    CHECK(sp::AReachesGame(action::kOpenDoor, false, false));
    CHECK(sp::AReachesGame(action::kOpenShutter, false, false));
    CHECK(sp::AReachesGame(action::kClimb, false, false));
    CHECK(sp::AReachesGame(action::kCrawl, false, false));
    CHECK_FALSE(sp::AReachesGame(action::kOpenDoor, true, false));   // a lock on it
    CHECK_FALSE(sp::AReachesGame(action::kOpenDoor, false, true));   // a boss door, unlocked or not
    CHECK_FALSE(sp::AReachesGame(action::kTalk, false, false));
    CHECK_FALSE(sp::AReachesGame(action::kOpen, false, false));      // a chest
    CHECK_FALSE(sp::AReachesGame(action::kOpenForEvent, false, false));
    CHECK_FALSE(sp::AReachesGame(action::kNone, false, false));      // a roll
}
