// SPDX-License-Identifier: GPL-3.0-or-later
// twinrova-everyone: the fused Twinrova stays up until half (last round: all) of who counts have landed a blast.
#include "../../lichii/hook/coop_boss_blast.h"

#include <doctest/doctest.h>

#include "../../lichii/hook/coop_boss_shield.h"
#include "../../lichii/hook/coop_boss_sisters_hold.h"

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

TEST_CASE("blast: a split-screen seat, another room or loading, and an older build are never waited for") {
    CoopBossShield::Table t;
    t.SetOwnOwned(true);      // player 1, the owner
    t.SetOwned(2, true);      // a guest
    t.SetOwned(3, false);     // the guest's split-screen seat (its samples say so)
    t.SetOwned(4, true);      // up, but in another room or still loading: not in the up mask
    t.SetOwned(5, std::nullopt);  // an older build
    Fight f;
    f.who = t.Owners(0x0017, 1);  // up in her room: 1, 2, 3, 5
    CHECK(f.who == 0x0003);
    f.See();
    f.DownAndUp(14);
    f.round.TakeLines();
    f.round.Blast(2);  // the guest's machine, whichever of its Links shot
    const auto lines = f.round.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[1] == "Still to do: P1");
    f.round.Blast(1);
    CHECK_FALSE(f.round.Held());
}

TEST_CASE("sisters: the same players are the only ones waited for") {
    CoopBossSistersHold::Hold hold;
    CoopBossShield::Table t;
    t.SetOwnOwned(true);
    t.SetOwned(2, true);
    t.SetOwned(3, false);  // a seat
    const std::uint16_t who = t.Owners(0x0007, 1);
    hold.See("Enemy_DungeonBoss_Koume", {0x100, 0, 12, true, true, who}, 1'000);
    hold.See("Enemy_DungeonBoss_Kotake", {0x200, 1, 12, true, true, who}, 1'000);
    CHECK(hold.Step(0x200, 1, 4, 1'100) == 0);
    hold.Hit("Enemy_DungeonBoss_Kotake", 2, false, 1'100);  // the guest's machine
    CHECK(hold.Step(0x200, 1, 4, 3'000) == 0);
    hold.Hit("Enemy_DungeonBoss_Kotake", 1, false, 3'000);
    CHECK(hold.Step(0x200, 1, 4, 5'000) == 4);
}
