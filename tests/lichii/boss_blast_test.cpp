// SPDX-License-Identifier: GPL-3.0-or-later
// twinrova-everyone: the fused Twinrova stays up until half (last round: all) of who counts have landed a blast.
#include "../../lichii/hook/coop_boss_blast.h"

#include <doctest/doctest.h>

using CoopBossBlast::kFallGraceMs;
using CoopBossBlast::Round;

namespace {
struct Fight {
    Round round;
    std::int32_t life = 48;
    std::uint16_t who = 0x000F;  // players 1 to 4 count
    bool down = false;
    bool ours = true;
    bool on = true;
    std::uint64_t now = 100'000;
    std::uint64_t actor = 0x100;

    void See(std::uint64_t ms = 100) {
        now += ms;
        round.See({actor, life, 48, down, ours, on, who}, now);
    }
    void DownAndUp(std::int32_t to) {
        down = true;
        See();
        life = to;
        down = false;
        See();
    }
};
}  // namespace

TEST_CASE("blast: half in a round, a held blast takes nothing, the count starts again when she gets up") {
    Fight f;
    f.See();
    CHECK(f.round.Held());
    f.round.Blast(1);
    f.round.Blast(1);  // one count per player
    CHECK(f.round.Held());
    CHECK(f.round.Step(48, 4) == 0);
    f.round.Blast(2);
    CHECK_FALSE(f.round.Held());
    CHECK(f.round.Step(48, 4) == 4);
    CHECK(f.round.Step(4, 4) == 3);  // never her last
    f.DownAndUp(34);
    CHECK(f.round.Held());
    CHECK(f.round.Out()->done == 0);
    CHECK(f.round.Out()->opening == 2);
    CHECK_FALSE(f.round.Out()->last());
}

TEST_CASE("blast: the last round needs everyone, by player, with the banner") {
    Fight f;
    f.who = 0x0003;
    f.See();
    f.DownAndUp(14);
    CHECK(f.round.Out()->last());
    f.round.TakeLines();
    f.round.Blast(3);  // not one who counts
    f.round.Blast(1);
    CHECK(f.round.Held());
    const auto lines = f.round.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "Twinrova: 1/2 (everyone)");
    CHECK(lines[1] == "Still to do: P2");
    f.round.Blast(2);
    CHECK_FALSE(f.round.Held());
}

TEST_CASE("blast: down or gone, no shield, the shield mid-round, nobody") {
    Fight f;
    f.who = 0x0003;
    f.See();
    f.DownAndUp(6);
    f.round.Blast(1);
    f.See();
    CHECK_FALSE(f.round.TakeFall(f.now));

    SUBCASE("the last missing one goes down or leaves: the owner asks for the fall") {
        f.who = 0x0001;
        f.See();
        CHECK_FALSE(f.round.Held());
        CHECK_FALSE(f.round.TakeFall(f.now));  // the grace first
        f.See(kFallGraceMs);
        CHECK(f.round.TakeFall(f.now));
        CHECK_FALSE(f.round.TakeFall(f.now));
    }
    SUBCASE("a player without the shield is not waited for, and counts once they have it") {
        f.who = 0x0007;  // player 3 gets it now
        f.See();
        f.round.Blast(2);
        CHECK(f.round.Held());
        f.round.Blast(3);
        CHECK_FALSE(f.round.Held());
    }
    SUBCASE("nobody counts: the game's own way, and no fall is asked") {
        f.who = 0;
        f.See();
        CHECK_FALSE(f.round.Held());
        CHECK(f.round.Step(6, 2) == 2);
        f.See(kFallGraceMs);
        CHECK_FALSE(f.round.TakeFall(f.now));
    }
}

TEST_CASE("blast: option off holds nothing and says nothing") {
    Fight f;
    f.on = false;
    f.See();
    f.round.Blast(1);
    CHECK_FALSE(f.round.Held());
    CHECK(f.round.Step(48, 4) == 4);
    CHECK_FALSE(f.round.Out());
    CHECK(f.round.TakeLines().empty());
    CHECK(f.round.TakeLog().empty());
}

TEST_CASE("blast: a new owner goes on with the count, a new fight starts at none") {
    Fight owner;
    owner.See();
    owner.round.Blast(1);
    Fight next;
    next.ours = false;
    next.See();
    next.round.In(*owner.round.Out());
    next.ours = true;
    next.See();
    CHECK(next.round.Out()->done == 0x0001);
    next.round.Blast(2);
    CHECK_FALSE(next.round.Held());
    next.actor = 0x200;  // Try Again
    next.See();
    CHECK(next.round.Out()->done == 0);
    CHECK(next.round.Out()->opening == 1);
}
