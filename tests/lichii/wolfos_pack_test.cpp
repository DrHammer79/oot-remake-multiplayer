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
    CHECK(f.pack.Take() == Said::flank);
    CHECK(f.Ask(0x200, kWalk, false, verb::kJump).play);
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
