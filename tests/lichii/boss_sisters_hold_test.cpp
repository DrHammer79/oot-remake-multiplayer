// SPDX-License-Identifier: GPL-3.0-or-later
// boss-group-hits, Koume and Kotake: half have sent a beam back before the first falls, everyone before the last.
// (`up`: who is up AND owns the Mirror Shield; CoopBossShield::Table::Owners makes that mask.)
#include "../../lichii/hook/coop_boss_sisters_hold.h"

#include <doctest/doctest.h>

#include "../../lichii/hook/coop_boss_shield.h"

using CoopBossSistersHold::Hold;
using coop::protocol::BossGroup;

namespace {
constexpr const char* kName[2] = {"Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Kotake"};

struct Fight {
    Hold hold;
    std::int32_t life[2] = {12, 12};
    std::uint64_t actor[2] = {0x100, 0x200};
    std::uint16_t up = 0x000F;  // players 1 to 4
    bool ours = true;
    bool on = true;
    std::uint64_t now = 100'000;

    void See() {
        now += 100;
        for (int i = 0; i < 2; ++i) hold.See(kName[i], {actor[i], life[i], 12, ours, on, up}, now);
    }
    // The Life step first, then the walk sees whose hit it was.
    void Beam(int sister, std::uint8_t player, std::int32_t hurt = 4) {
        const std::int32_t took = hold.Step(actor[sister], life[sister], hurt, now);
        life[sister] -= took;
        hold.Hit(kName[sister], player, took > 0, now);
        See();
    }
};
}  // namespace

TEST_CASE("sisters: each falls once half have sent a beam back, the count starts again for the last") {
    Fight f;
    f.See();
    for (int i = 0; i < 5; ++i) f.Beam(0, 1);  // one player alone
    CHECK(f.life[0] == 1);
    f.Beam(1, 2);  // a beam at the other sister counts too
    f.Beam(0, 1);
    CHECK(f.life[0] <= 0);
    f.hold.Hit(kName[0], 4, true, f.now);  // a late beam at the fallen one
    for (int i = 0; i < 5; ++i) f.Beam(1, 2);
    CHECK(f.life[1] == 1);
    f.Beam(1, 1);  // half of four is not enough for the last one
    CHECK(f.life[1] == 1);
    REQUIRE(f.hold.Out(kName[1]));
    CHECK(f.hold.Out(kName[1])->opening == 2);
    CHECK(f.hold.Out(kName[1])->flags == BossGroup::kTurns);
    CHECK(f.hold.Out(kName[1])->done == 0x0003);
    f.hold.Hit(kName[1], 4, false, f.now + 5'000);  // an arrow: no beam was cut
    CHECK(f.hold.Out(kName[1])->done == 0x0003);
    f.Beam(1, 3);
    CHECK(f.hold.Out(kName[1])->flags == BossGroup::kTurns);
    f.Beam(1, 4);  // the fourth: everyone  // (at 1 life the beam takes nothing and counts all the same: she falls to the next)
    CHECK(f.hold.Out(kName[1])->flags == 0);
    f.Beam(1, 1);
    CHECK(f.life[1] <= 0);
}

TEST_CASE("sisters: alone or with the option off nothing is held") {
    Fight f;
    f.up = 0x0001;
    f.See();
    f.Beam(0, 1, 12);
    CHECK(f.life[0] == 0);
    CHECK_FALSE(f.hold.Out(kName[0]));
    Fight off;
    off.on = false;
    off.See();
    CHECK(off.hold.Guarded(0) == 0);
    off.Beam(0, 1, 12);
    CHECK(off.life[0] == 0);
    CHECK(off.hold.TakeLines().empty());
}

TEST_CASE("sisters: an idle player is waited for, one who left is not") {
    Fight f;
    f.life[0] = 0;  // the last one, 2 of 3
    f.up = 0x0007;
    f.See();
    f.life[1] = 1;
    f.Beam(1, 1);
    CHECK(f.life[1] == 1);
    f.now += 600'000;  // player 3 stands idle for ten minutes
    f.See();
    f.Beam(1, 1);
    CHECK(f.life[1] == 1);
    f.up = 0x0003;  // the host kicks player 3
    f.See();
    f.Beam(1, 1);
    CHECK(f.life[1] == 1);  // the last one still waits for player 2
    f.Beam(1, 2);
    f.Beam(1, 1);
    CHECK(f.life[1] <= 0);
}

TEST_CASE("sisters: a player whose beams never count does not keep her up for good") {
    Fight f;
    f.See();
    f.life[0] = 1;
    for (int i = 0; i < CoopBossSistersHold::kLetOffBeams + 1; ++i) {  // (the first one is player 1's count)
        f.now += 5'000;
        f.Beam(0, 1);
        CHECK(f.life[0] == 1);
    }
    f.now += 5'000;
    f.Beam(0, 1);
    CHECK(f.life[0] <= 0);
    for (int i = 0; i < CoopBossSistersHold::kLetOffBeams + 3; ++i) {  // the last one has no give-up count
        f.now += 5'000;
        f.life[1] = 1;
        f.See();
        f.Beam(1, 1);
        CHECK(f.life[1] == 1);
    }
}

TEST_CASE("sisters: the last one and who counts") {
    Fight f;
    f.up = 0x0003;
    f.life[0] = 0;
    f.See();
    f.life[1] = 1;
    f.Beam(1, 1);
    const auto lines = f.hold.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "Koume and Kotake: 1/2 (everyone)");
    CHECK(lines[1] == "Still to do: P2");
    const auto log = f.hold.TakeLog();
    REQUIRE(log.size() == 2);
    CHECK(log[0].starts_with("sisters: who counts changed (player mask 3: "));
    CHECK(log[1].starts_with("sisters' last step"));
    CHECK(log[1].find("(player mask 3: ") != std::string::npos);

    SUBCASE("the missing one goes down or leaves: the next beam ends it") {
        f.up = 0x0001;
        f.See();
        f.Beam(1, 1);
        CHECK(f.life[1] <= 0);
    }
    SUBCASE("a player without the shield is not in the mask, and counts once they have it") {
        f.up = 0x0007;  // player 3 gets the shield mid-round
        f.See();
        f.Beam(1, 2);
        CHECK(f.life[1] == 1);
        f.Beam(1, 3);
        f.Beam(1, 1);
        CHECK(f.life[1] <= 0);
    }
    SUBCASE("nobody counts: the game's own way") {
        f.up = 0;
        f.See();
        CHECK(f.hold.Guarded(1) == 0);
        CHECK_FALSE(f.hold.Out(kName[1]));
        f.Beam(1, 2);
        CHECK(f.life[1] <= 0);
    }
}

TEST_CASE("sisters: a new owner and a joiner go on with the count, a new fight starts at none") {
    Fight owner;
    owner.See();
    owner.Beam(0, 1);
    owner.Beam(0, 2);
    Fight next;
    next.ours = false;
    next.life[0] = owner.life[0];
    next.See();
    next.hold.In(kName[0], *owner.hold.Out(kName[0]));
    next.ours = true;
    next.See();
    CHECK(next.hold.Out(kName[0])->done == 0x0003);
    // The room again: new bodies at full life, and a late sample of the old fight.
    const BossGroup late = *next.hold.Out(kName[0]);
    next.life[0] = next.life[1] = 12;
    next.actor[0] = 0x300;
    next.actor[1] = 0x400;
    next.now += 5'000;  // (the way back in)
    next.See();
    next.hold.In(kName[0], late);
    CHECK(next.hold.Out(kName[0])->done == 0);
}

TEST_CASE("sisters: who joins after the first fell goes on with the last one") {
    Fight f;
    f.ours = false;
    f.now += 100;
    BossGroup in;
    in.flags = BossGroup::kTurns;
    in.opening = 2;
    in.done = 0x0002;
    f.hold.See(kName[1], {f.actor[1], 12, 12, false, true, f.up}, f.now);
    f.hold.In(kName[1], in);
    f.hold.See(kName[1], {f.actor[1], 12, 12, true, true, f.up}, f.now);  // now ours
    CHECK(f.hold.Out(kName[1])->done == 0x0002);
    CHECK(f.hold.Step(f.actor[1], 12, 12, f.now) == 11);
}

TEST_CASE("sisters: Mirror Shield owners among the players up") {
    CoopBossShield::Table t;
    t.SetOwnOwned(true);
    t.SetOwned(2, true);
    t.SetOwned(3, false);
    t.SetOwned(4, std::nullopt);  // an older build
    CHECK(t.Owners(0x000F, 1) == 0x0003);
    CHECK(t.Owners(0x0004, 1) == 0);
    t.Forget(2);
    CHECK(t.Owners(0x000F, 1) == 0x0001);
}

TEST_CASE("sisters: after one has sent a beam back, the other going down, leaving or losing the shield, or 90 s") {
    CoopBossSistersHold::Hold hold;
    std::uint16_t who = 0x0003;
    std::uint64_t now = 1'000;
    bool stopped = false;
    const auto see = [&](std::uint64_t ms) {
        now += ms;
        hold.See("Enemy_DungeonBoss_Koume", {0x100, 0, 12, true, true, who, stopped}, now);
        hold.See("Enemy_DungeonBoss_Kotake", {0x200, 1, 12, true, true, who, stopped}, now);
    };
    see(100);
    CHECK(hold.Step(0x200, 1, 4, now) == 0);
    hold.Hit("Enemy_DungeonBoss_Kotake", 1, false, now);
    see(100);
    CHECK(hold.Guarded(1) == 0x200);
    // Down, gone and no shield all leave the player out of the mask (the shield's table: the blast test).
    SUBCASE("the other one drops out") {
        who = 0x0001;
        see(100);
    }
    SUBCASE("90 s of game time, standing still while paused") {
        stopped = true;
        for (int i = 0; i < 200; ++i) see(1'000);
        CHECK(hold.Guarded(1) == 0x200);
        stopped = false;
        for (int i = 0; i < 91; ++i) see(1'000);
    }
    CHECK(hold.Guarded(1) == 0);
    CHECK(hold.Step(0x200, 1, 4, now) == 4);
}

TEST_CASE("sisters: one who only has a menu up goes on counting") {
    CoopBossSistersHold::Hold hold;
    std::uint64_t now = 1'000;
    CoopBossSistersHold::Hold::Look look{0x200, 1, 12, true, true, 0x0003, false, 0};
    const auto see = [&] { hold.See("Enemy_DungeonBoss_Kotake", look, now += 100); };
    see();
    look.players = 0x0001;  // player 2 pauses
    look.paused = 0x0002;
    see();
    CHECK(hold.Step(0x200, 1, 4, now) == 0);
}
