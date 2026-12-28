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
    std::uint8_t self = 0;
    bool stopped = false;

    void See(std::uint64_t ms = 100) {
        now += ms;
        round.See({actor, life, 48, down, ours, on, who, self, stopped}, now);
    }
    void Blast(std::uint8_t player) {  // their shield shoots and the hit lands
        round.Fired(player == self ? 0 : player, now);
        round.Blast(player, now);
    }
    bool Held() { return round.Held(now); }
    std::int32_t Step(std::int32_t at, std::int32_t hurt) { return round.Step(at, hurt, now); }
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
    CHECK(f.Held());
    f.Blast(1);
    f.Blast(1);  // one count per player
    CHECK(f.Held());
    CHECK(f.Step(48, 4) == 0);
    f.Blast(2);
    CHECK_FALSE(f.Held());
    CHECK(f.Step(48, 4) == 4);
    CHECK(f.Step(4, 4) == 3);  // never her last
    f.DownAndUp(34);
    CHECK(f.Held());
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
    f.Blast(3);  // not one who counts
    f.Blast(1);
    CHECK(f.Held());
    const auto lines = f.round.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "Twinrova: 1/2 (everyone)");
    CHECK(lines[1] == "Still to do: P2");
    f.Blast(2);
    CHECK_FALSE(f.Held());
}

TEST_CASE("blast: down or gone, no shield, the shield mid-round, nobody") {
    Fight f;
    f.who = 0x0003;
    f.See();
    f.DownAndUp(6);
    f.Blast(1);
    f.See();
    CHECK_FALSE(f.round.TakeFall(f.now));

    SUBCASE("the last missing one goes down or leaves: the owner asks for the fall") {
        f.who = 0x0001;
        f.See();
        CHECK_FALSE(f.Held());
        CHECK(f.round.TakeFall(f.now));
        CHECK_FALSE(f.round.TakeFall(f.now));
    }
    SUBCASE("a player without the shield is not waited for, and counts once they have it") {
        f.who = 0x0007;  // player 3 gets it now
        f.See();
        f.Blast(2);
        CHECK(f.Held());
        f.Blast(3);
        CHECK_FALSE(f.Held());
    }
    SUBCASE("nobody counts: the game's own way, and no fall is asked") {
        f.who = 0;
        f.See();
        CHECK_FALSE(f.Held());
        CHECK(f.Step(6, 2) == 2);
        f.See(kFallGraceMs);
        CHECK_FALSE(f.round.TakeFall(f.now));
    }
}

TEST_CASE("blast: option off holds nothing and says nothing") {
    Fight f;
    f.on = false;
    f.See();
    f.Blast(1);
    CHECK_FALSE(f.Held());
    CHECK(f.Step(48, 4) == 4);
    CHECK_FALSE(f.round.Out());
    CHECK(f.round.TakeLines().empty());
    CHECK(f.round.TakeLog().empty());
}

TEST_CASE("blast: a new owner goes on with the count, a new fight starts at none") {
    Fight owner;
    owner.See();
    owner.Blast(1);
    Fight next;
    next.ours = false;
    next.See();
    next.round.In(*owner.round.Out());
    next.ours = true;
    next.See();
    CHECK(next.round.Out()->done == 0x0001);
    next.Blast(2);
    CHECK_FALSE(next.Held());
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
    f.Blast(2);  // the guest's machine, whichever of its Links shot
    const auto lines = f.round.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[1] == "Still to do: P1");
    f.Blast(1);
    CHECK_FALSE(f.Held());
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

TEST_CASE("blast: only a player whose own shield shot counts, so a replayed hit credits nobody") {
    Fight f;
    f.self = 1;  // the owner
    f.who = 0x0007;
    f.See();
    f.round.Fired(0, f.now);        // our shield shoots
    CHECK(f.Step(48, 3) == 0);      // a life-taking hit credits nobody: a replay could be one
    CHECK(f.round.Out()->done == 0);
    f.round.Hit(1, 1u << 3, f.now);  // another kind of hit is no blast
    CHECK(f.round.Out()->done == 0);
    f.round.Hit(1, 1u << CoopBossBlast::kTypeBeam, f.now);  // our beam on her guard: counted, 1 of 2, held
    CHECK(f.round.Out()->done == 0x0001);
    f.round.Blast(2, f.now);        // the other game sends the replay back as its player's: they shot nothing
    CHECK(f.round.Out()->done == 0x0001);
    CHECK(f.Held());
    f.round.Fired(2, f.now);        // now player 2's shield shoots: one short, the shot in the air is not held
    CHECK_FALSE(f.Held());
    f.round.Blast(2, f.now);
    CHECK(f.round.Out()->done == 0x0003);
    CHECK_FALSE(f.Held());
}

TEST_CASE("blast: a shot that missed stops counting") {
    Fight f;
    f.who = 0x0003;
    f.See();
    f.DownAndUp(14);  // everyone
    f.round.Fired(1, f.now);
    f.See(CoopBossBlast::kFiredMs + 1);
    f.round.Blast(1, f.now);
    CHECK(f.round.Out()->done == 0);
    CHECK(f.round.Guarded() == 0x100);
    f.down = true;
    f.See();
    CHECK(f.round.Guarded() == 0);
}

// The others are done, then the last missing one drops out: the wait ends at that moment, with no further blast.
TEST_CASE("blast: after the others are done, the last one goes down, leaves or loses the shield") {
    CoopBossShield::Table t;
    t.SetOwnOwned(true);
    t.SetOwned(2, true);
    Fight f;
    f.self = 1;
    std::uint16_t up = 0x0003;
    f.who = t.Owners(up, 1);
    f.See();
    f.DownAndUp(14);
    f.Blast(1);
    f.See();
    CHECK(f.Held());
    SUBCASE("goes down") { up = 0x0001; }
    SUBCASE("leaves") { t.Forget(2); }
    SUBCASE("no Mirror Shield") { t.SetOwned(2, false); }
    f.who = t.Owners(up, 1);
    f.See();
    CHECK_FALSE(f.Held());
    CHECK(f.round.TakeFall(f.now));
}

TEST_CASE("blast: a player who never fires counts after 90 s of game time, not while the game stands") {
    Fight f;
    f.who = 0x0003;
    f.See();
    f.DownAndUp(14);
    for (int i = 0; i < 200; ++i) f.See(1'000);  // nobody has tried: no clock
    CHECK(f.Held());
    f.Blast(1);
    for (int i = 0; i < 89; ++i) f.See(1'000);
    f.stopped = true;
    for (int i = 0; i < 200; ++i) f.See(1'000);
    f.stopped = false;
    CHECK(f.Held());
    f.See(1'000);
    f.See(1'000);
    CHECK_FALSE(f.Held());
    CHECK(f.round.TakeFall(f.now));
}

TEST_CASE("blast: fewer than two who count is never a hold") {
    Fight f;
    f.who = 0x0003;
    f.self = 1;
    f.See();
    f.DownAndUp(14);
    CHECK(f.Held());
    f.who = 0x0001;  // alone: no shot of ours is ever seen
    f.See();
    CHECK_FALSE(f.Held());
    CHECK(f.Step(14, 20) == 20);
}

TEST_CASE("blast: a held hit nobody is credited for starts the 90 s clock, and 0 switches it off") {
    SUBCASE("a hit of ours") {
        Fight f;
        f.who = 0x0003;
        f.self = 1;
        f.See();
        CHECK(f.Step(48, 4) == 0);  // no shot was seen
        for (int i = 0; i < 91; ++i) f.See(1'000);
        CHECK_FALSE(f.Held());
    }
    SUBCASE("the game asks for her fall") {
        Fight f;
        f.who = 0x0003;
        f.See();
        CHECK(f.round.HoldFall(f.now));
        for (int i = 0; i < 91; ++i) f.See(1'000);
        CHECK_FALSE(f.Held());
    }
    SUBCASE("no limit") {
        CoopBossGroup::IdleClock clock;
        clock.limit_ms = 0;
        std::uint64_t now = 1'000;
        bool expired = false;
        for (int i = 0; i < 200; ++i) expired = expired || clock.Tick(now += 1'000, true, false);
        CHECK_FALSE(expired);
    }
}

TEST_CASE("blast: one who only has a menu up goes on counting") {
    Round r;
    std::uint64_t now = 100'000;
    Round::Look look{0x100, 48, 48, false, true, true, 0x0003, 1, false, 0};
    r.See(look, now);
    look.eligible = 0x0001;  // player 2 pauses
    look.paused = 0x0002;
    r.See(look, now += 100);
    CHECK(r.Held(now));
    CHECK_FALSE(r.TakeFall(now));
    look.paused = 0;  // gone for another reason
    r.See(look, now += 100);
    CHECK_FALSE(r.Held(now));
}

TEST_CASE("blast: two limits on one hit raise her once, never past the hit") {
    CHECK(CoopBossBlast::OneLimit(20, std::nullopt, std::nullopt) == 20);
    CHECK(CoopBossBlast::OneLimit(20, 6, 0) == 0);
    CHECK(CoopBossBlast::OneLimit(20, 3, 13) == 3);
    CHECK(CoopBossBlast::OneLimit(20, 25, std::nullopt) == 20);
}

TEST_CASE("blast: another player's count of shots, and who only has a menu up") {
    CoopBossShield::Table t;
    CHECK_FALSE(t.SetShots(2, 4));  // the first one seen
    CHECK_FALSE(t.SetShots(2, 4));
    CHECK(t.SetShots(2, 5));
    t.Forget(2);
    CHECK_FALSE(t.SetShots(2, 6));
    namespace st = coop::protocol::status;
    CHECK(CoopBossShield::MenuOnly(st::paused));
    CHECK(CoopBossShield::MenuOnly(st::in_menu));
    CHECK_FALSE(CoopBossShield::MenuOnly(st::in_menu | st::dead));
    CHECK_FALSE(CoopBossShield::MenuOnly(st::loading));
    CHECK_FALSE(CoopBossShield::MenuOnly(0));
}

TEST_CASE("blast: the completing blast is counted on her guard, before any fall, and she may fall") {
    Fight f;
    f.who = 0x0003;
    f.self = 1;
    f.See();
    f.DownAndUp(14);
    f.round.Fired(0, f.now);
    f.round.Hit(1, 0x1000, f.now);  // the owner's, amount 0
    CHECK(f.round.HoldFall(f.now));
    f.round.Fired(2, f.now);
    f.round.Hit(2, 0x1000, f.now);  // the guest's amount-0 DAMAGE
    CHECK_FALSE(f.round.HoldFall(f.now));
    CHECK(f.Step(14, 3) == 3);  // the stored hit that pays it
}

// NEXT458: every mask held one player and no line said why the other was left out.
TEST_CASE("blast: every line with a mask says why each player counts or not") {
    CoopBossShield::Table t;
    t.SetOwnOwned(true);
    CHECK(t.Why("P1 near, P2 near", 0x0003, 1) == "P1 near, P2 near; P2 has no Mirror Shield");
    t.SetOwned(2, true);
    CHECK(t.Why("P1 near, P2 near", 0x0003, 1) == "P1 near, P2 near");
    Round round;
    const auto see = [&](std::uint16_t who, const char* why, std::uint64_t now) {
        Round::Look look;
        look.actor = 0x100;
        look.life = look.max = 48;
        look.ours = look.on = true;
        look.eligible = who;
        look.self = 1;
        look.who = why;
        round.See(look, now);
        return round.TakeLog();
    };
    auto log = see(0x0001, "P1 near, P2 down or away", 1'000);  // (the sisters' merging scene still plays)
    REQUIRE(log.size() == 1);
    CHECK(log[0].ends_with("(player mask 1: P1 near, P2 down or away)"));
    log = see(0x0003, "P1 near, P2 near", 1'100);
    REQUIRE(log.size() == 1);
    CHECK(log[0] == "Twinrova: who counts changed (player mask 3: P1 near, P2 near)");
    CHECK(see(0x0003, "P1 near, P2 near", 1'200).empty());
    round.Fired(2, 1'300);
    round.Blast(2, 1'300);
    log = round.TakeLog();
    REQUIRE(log.size() == 1);
    CHECK(log[0] == "Twinrova: P2's blast counts (landed mask 2, of 3: P1 near, P2 near)");
}
