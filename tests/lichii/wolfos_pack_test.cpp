// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "coop_wolfos_pack.h"

using namespace CoopWolfosPack;

namespace {

constexpr std::int32_t kWalk = 1, kAttack = 112, kHit = 130;

// Two Wolfos, the player between them; he came from behind, so that ground is known.
struct Fight {
    Pack pack;
    std::vector<Wolf> wolves{{1, 0x100, {0, 0, 8}, 9}, {2, 0x200, {4, 0, 3}, 9}};
    std::optional<Point> player = Point{0, 0, 0};
    bool on = true;
    std::uint64_t now = 1000;

    Fight() {
        const Point at = *player;
        player = Point{0, 0, -2.5f};
        Step(1);
        Step(kSteadyMs);
        player = at;
    }
    void Step(std::uint64_t ms) {
        now += ms;
        pack.Walk(on, wolves, player, now);
    }
    Pack::Answer Ask(std::uint64_t bsa, std::int32_t v = kWalk, bool reaction = false, std::int32_t running = kWalk,
                     bool finished = false) {
        return pack.On(bsa, v, reaction, running, finished, now);
    }
    void Howl() {
        Step(kFirstMs);
        CHECK(Ask(0x100).start);
        wolves[0].howling = true;
        Step(16);
        CHECK(pack.Take() == Said::howl);
    }
};

}  // namespace

TEST_CASE("wolfos pack: one howls and a second later the other jumps behind the player") {
    Fight f;
    f.Step(100);
    CHECK_FALSE(f.Ask(0x100).play);
    f.Howl();
    CHECK(f.pack.Howler() == 1);
    const auto howl = f.Ask(0x100, kAttack, false, verb::kProvoke);
    CHECK(howl.play);
    CHECK_FALSE(howl.start);
    CHECK(howl.verb == verb::kProvoke);
    f.Step(kTellMs - 100);
    CHECK_FALSE(f.Ask(0x200).play);  // the tell is never shorter
    f.Step(200);
    const auto jump = f.Ask(0x200);
    CHECK(jump.start);
    CHECK(jump.verb == verb::kJump);
    CHECK(jump.place == Point{0, 0, -2.5f});
    CHECK(f.pack.Take() == Said::none);  // asked, not yet running
    CHECK(f.Ask(0x200, kWalk, false, verb::kJump).play);
    CHECK(f.pack.Take() == Said::flank);
    CHECK_FALSE(f.Ask(0x200, kWalk, false, verb::kJump, true).play);  // landed
    f.Step(kGapMs - 1);
    CHECK_FALSE(f.Ask(0x100).play);
}

TEST_CASE("wolfos pack: a hit on the howler calls the flank off") {
    Fight by_life;
    by_life.Howl();
    by_life.wolves[0].life = 7;
    by_life.Step(kTellMs);
    CHECK(by_life.pack.Take() == Said::hit);
    CHECK_FALSE(by_life.Ask(0x200).play);

    Fight by_reaction;
    by_reaction.Howl();
    CHECK_FALSE(by_reaction.Ask(0x100, kHit, true).play);
    CHECK(by_reaction.pack.Take() == Said::hit);
    by_reaction.Step(kTellMs);
    CHECK_FALSE(by_reaction.Ask(0x200).play);
}

TEST_CASE("wolfos pack: never with the option off, no player or one Wolfos, and called off when that comes midway") {
    for (int kind = 0; kind < 3; ++kind) {
        CAPTURE(kind);
        const auto spoil = [kind](Fight& f) {
            if (kind == 0) f.on = false;
            if (kind == 1) f.player.reset();
            if (kind == 2) f.wolves.pop_back();
        };
        Fight never;
        spoil(never);
        never.Step(kFirstMs * 2);
        CHECK_FALSE(never.Ask(0x100).play);
        Fight midway;
        midway.Howl();
        spoil(midway);
        midway.Step(kTellMs);
        CHECK(midway.pack.Take() == Said::over);
        CHECK_FALSE(midway.Ask(0x100).play);
        CHECK_FALSE(midway.Ask(0x200).play);
    }
}

TEST_CASE("wolfos pack: no jump where nobody has stood, and a hitch does not leave the howler standing") {
    Fight f;
    f.player = Point{0, 0, 2};  // behind him now: ground nobody was on
    f.wolves[0].at = {-6, 0, 2};
    f.Howl();
    f.Step(kTellMs);
    CHECK_FALSE(f.Ask(0x200).play);
    f.Step(kFindMs + 1);
    CHECK(f.pack.Take() == Said::no_flank);

    Fight late;
    late.Step(kFirstMs);
    CHECK(late.Ask(0x100).play);
    late.Step(kHowlWaitMs + 1);
    CHECK(late.pack.Take() == Said::no_howl);
    CHECK_FALSE(late.Ask(0x100).play);
}

TEST_CASE("wolfos pack: a move that is not of the fight goes on as asked") {
    CHECK(Is("Enemy_Wolfos_White"));
    CHECK_FALSE(Is("Enemy_Wolfos_Dictionary"));
    Fight f;
    f.Howl();
    CHECK_FALSE(f.Ask(0x100, 95).play);  // Appear
    CHECK(f.pack.Take() == Said::over);
}

TEST_CASE("wolfos pack: a place somebody passed in the air is no ground") {
    Pack pack;
    std::vector<Wolf> wolves{{1, 0x100, {0, 0, 8}, 9}, {2, 0x200, {4, 0, 3}, 9}};
    std::uint64_t now = 1000;
    for (int i = 0; i <= 40; ++i) {  // he jumps over the gap behind him: up and down at 4 m/s, 16 ms a step
        const float up = 0.064f * static_cast<float>(i % 10 < 5 ? i % 10 : 10 - i % 10);
        pack.Walk(true, wolves, Point{0, up, -2.5f}, now += 16);
    }
    pack.Walk(true, wolves, Point{}, now += kFirstMs);
    CHECK(pack.On(0x100, kWalk, false, kWalk, false, now).start);
    wolves[0].howling = true;
    pack.Walk(true, wolves, Point{}, now += 16);
    CHECK(pack.Take() == Said::howl);
    pack.Walk(true, wolves, Point{}, now += kTellMs);
    CHECK_FALSE(pack.On(0x200, kWalk, false, kWalk, false, now).play);
    pack.Walk(true, wolves, Point{}, now += kFindMs + 1);
    CHECK(pack.Take() == Said::no_flank);
}

TEST_CASE("wolfos pack: a jump the game did not take is not said to have come") {
    Fight f;
    f.Howl();
    f.Step(kTellMs);
    CHECK(f.Ask(0x200).start);
    CHECK_FALSE(f.Ask(0x200, kWalk, false, kWalk).play);
    CHECK(f.pack.Take() == Said::no_flank);
}

TEST_CASE("wolfos pack: a howler that is gone was not hit, a dead one was") {
    for (const bool dead : {false, true}) {
        CAPTURE(dead);
        Fight f;
        f.wolves.push_back({3, 0x300, {-4, 0, 3}, 9});
        f.Howl();
        if (dead) {
            f.wolves[0].life = 0;
        } else {
            f.wolves.erase(f.wolves.begin());
        }
        f.Step(100);
        CHECK(f.pack.Take() == (dead ? Said::hit : Said::over));
        CHECK_FALSE(f.Ask(0x200).play);
    }
}

TEST_CASE("wolfos pack: a howl that is over leaves the howler to its own moves, and the flank still comes") {
    Fight f;
    f.Howl();
    CHECK(f.Ask(0x100, kWalk, false, verb::kProvoke).play);
    CHECK_FALSE(f.Ask(0x100, kWalk, false, verb::kProvoke, true).play);
    CHECK_FALSE(f.Ask(0x100).play);
    f.Step(kTellMs);
    CHECK(f.Ask(0x200).start);
}
