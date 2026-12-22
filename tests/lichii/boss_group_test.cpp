// SPDX-License-Identifier: GPL-3.0-or-later
// boss-group-hits: half of the players hit a boss at every opening, everyone at the last (coop_boss_group.h).
#include "../../lichii/hook/coop_boss_group.h"

#include <doctest/doctest.h>

#include <bit>
#include <tuple>

#include "../../lichii/hook/coop_boss_down.h"

using CoopBossGroup::Counter;

namespace {
constexpr const char* kGohma = "Enemy_DungeonBoss_Gohma";
constexpr const char* kDodongo = "Enemy_DungeonBoss_Dodongo";
constexpr std::uint64_t kActor = 0x1000;

// One game's boss, its counter and its down limit, as the object walk runs them.
struct Fight {
    const char* boss = kGohma;
    Counter counter;
    CoopBossDown::Budget budget;
    std::uint16_t up = 0x000F;  // players 1 to 4
    std::int32_t life = 21;
    std::int32_t max = 21;
    bool down = false;
    bool ours = true;
    bool on = true;
    bool caught = false;  // (the rule's: asked for between two downs too, as the walk does)
    std::uint64_t now = 100'000;

    void See() {
        now += 100;
        if (ours) counter.Fit(boss, up, now);
        CoopBossDown::Budget::Look look;
        look.actor = kActor;
        look.life = life;
        look.max = max;
        look.down = down;
        look.ours = ours;
        look.others = on && std::popcount(up) >= 2;
        look.again =
            counter.See(boss, {kActor, life, max, down, false, CoopBossDown::FinalAt(boss, life), ours, on && (down || caught)}, now);
        look.too_few = !counter.Enough(boss, now);
        budget.See(boss, look, now);
    }
    void Down() {
        down = true;
        See();
    }
    void Up() {
        down = false;
        See();
        now += CoopBossDown::kDownGapMs;
        See();
    }
    void Hit(std::uint8_t player, std::int32_t hurt) {
        counter.Hit(boss, player, hurt > 0, now);
        // (the Life step asks the budget only while it guards him)
        life -= budget.Guarded() == kActor ? budget.Step(kActor, life, hurt, counter.Enough(boss, now)) : hurt;
        See();
    }
};

// The fused Twinrova at the start of her fight, `players` up.
constexpr const char* kTwinrova = "Enemy_DungeonBoss_Twinrova";
struct Fused : Fight {
    explicit Fused(int players) {
        boss = kTwinrova;
        life = max = 48;
        up = static_cast<std::uint16_t>(players);
        caught = true;
        See();
        See();
    }
};
// One blast's down with more hits than she has life.
std::int32_t Blast(Fight& f) {
    f.Down();
    for (int i = 0; i < 12; ++i) f.Hit(1, 4);
    if (f.life > 0) f.Up();
    return f.life;
}
}  // namespace

TEST_CASE("boss group: Twinrova, half must catch a shot before each blast counts, everyone before the last") {
    for (const auto& [up, half, all] : {std::tuple{0x03, 1, 2}, std::tuple{0x07, 2, 3}, std::tuple{0x1F, 3, 5}}) {
        CAPTURE(all);
        Fused f(up);
        for (const int left : {34, 20, 6}) {
            for (std::uint8_t p = 1; p <= half; ++p) f.counter.Caught(kTwinrova, p, f.now);
            CHECK(Blast(f) == left);
        }
        for (std::uint8_t p = 1; p < all; ++p) f.counter.Caught(kTwinrova, p, f.now);
        CHECK(Blast(f) == 1);  // one is missing: she stays
        CHECK(Blast(f) == 1);
        f.counter.Caught(kTwinrova, static_cast<std::uint8_t>(all), f.now);
        f.Down();
        f.Hit(1, 4);
        CHECK(f.life <= 0);
    }
}

TEST_CASE("boss group: Twinrova, a blast with too few catches is the same one again, hits are no catches") {
    Fused f(0x07);
    f.counter.Caught(kTwinrova, 1, f.now);
    f.counter.Caught(kTwinrova, 1, f.now);
    CHECK(Blast(f) == 34);
    CHECK(Blast(f) == 34);
    f.counter.Caught(kTwinrova, 3, f.now);
    CHECK(Blast(f) == 34);  // (met in this one: the next takes its share)
    f.counter.Caught(kTwinrova, 2, f.now);
    f.counter.Caught(kTwinrova, 3, f.now);
    CHECK(Blast(f) == 20);
}

TEST_CASE("boss group: Twinrova, a player who leaves or goes down is not waited for") {
    Fused f(0x07);
    f.life = 6;
    f.counter.Caught(kTwinrova, 1, f.now);
    CHECK(Blast(f) == 1);
    f.up = 0x03;  // the third goes
    f.See();
    f.counter.Caught(kTwinrova, 2, f.now);
    f.See();
    f.Down();
    f.Hit(1, 4);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: Twinrova, a new owner goes on with the catches") {
    Fused a(0x07);
    Fight b;
    b.boss = kTwinrova;
    b.life = b.max = 48;
    b.up = 0x07;
    b.caught = true;
    b.ours = false;
    b.See();
    a.counter.Caught(kTwinrova, 1, a.now);
    REQUIRE(a.counter.Out(kTwinrova));
    b.counter.In(kTwinrova, *a.counter.Out(kTwinrova));
    b.See();
    b.counter.Caught(kTwinrova, 2, b.now);  // sent as the boss changed hands
    b.ours = true;
    b.See();
    CHECK(b.counter.Enough(kTwinrova, b.now));
    CHECK(b.counter.Out(kTwinrova)->opening == a.counter.Out(kTwinrova)->opening);
}

TEST_CASE("boss group: our Mirror Shield's charge going up is a shot caught") {
    using Charge = coop::host::mirror_shield::Charge;
    CoopBossGroup::ShieldWatch w;
    CHECK_FALSE(w.Step(Charge{2, 1}));  // charged before we looked
    CHECK_FALSE(w.Step(Charge{2, 1}));
    CHECK(w.Step(Charge{3, 1}));
    CHECK_FALSE(w.Step(std::nullopt));
    CHECK_FALSE(w.Step(Charge{3, 1}));
    CHECK(w.Step(Charge{2, 0}));        // the other element: it starts again
    CHECK_FALSE(w.Step(Charge{0, 9}));  // spent
    CHECK(w.Step(Charge{2, 0}));
}

TEST_CASE("boss group: half rounded up, everyone at the last opening") {
    CHECK(CoopBossGroup::Need(2, false) == 1);
    CHECK(CoopBossGroup::Need(3, false) == 2);
    CHECK(CoopBossGroup::Need(5, false) == 3);
    CHECK(CoopBossGroup::Need(16, false) == 8);
    CHECK(CoopBossGroup::Need(5, true) == 5);
}

TEST_CASE("boss group: too few hits, the opening comes again and the hits stay counted") {
    Fight f;
    f.See();
    f.Down();
    f.Hit(1, 30);
    CHECK(f.life == 14);
    f.Up();
    f.Down();  // 1/2 only: nothing more is taken
    f.Hit(1, 30);
    CHECK(f.life == 14);
    f.Hit(2, 1);  // 2/2
    f.Up();
    f.Down();  // the next share
    f.Hit(3, 30);
    f.Hit(4, 30);
    CHECK(f.life == 7);
    f.Up();
    f.Down();  // the last one: everyone
    for (const std::uint8_t p : {1, 2, 3}) f.Hit(p, 30);
    CHECK(f.life == 1);
    f.Up();
    f.Hit(1, 30);  // a stray hit between two downs
    CHECK(f.life == 1);
    f.Down();
    f.Hit(1, 30);
    CHECK(f.life == 1);
    f.Hit(4, 30);  // only who missed has to
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: downed and gone players are not waited for") {
    Fight f;
    f.life = 7;
    f.Down();
    for (const std::uint8_t p : {1, 2, 3}) f.Hit(p, 30);
    CHECK(f.life == 1);
    f.up = 0x0007;
    f.See();
    f.Hit(1, 30);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: King Dodongo counts the bombs he ate, not the swords") {
    Fight f;
    f.boss = kDodongo;
    f.life = f.max = 24;
    f.up = 0x0003;
    f.See();
    f.counter.Hit(kDodongo, 2, false, f.now);  // the bomb that brings him down comes first
    f.Down();
    CHECK(f.counter.Out(kDodongo)->done == 0x0002);
    f.life = 4;
    f.Up();
    f.Down();
    f.Hit(1, 30);
    CHECK(f.life == 1);
    f.Up();
    for (const std::uint8_t p : {1, 2}) {
        f.counter.Hit(kDodongo, p, false, f.now);
        f.Down();
        if (p == 1) f.Up();
    }
    f.Hit(1, 30);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: alone, and with the option off, he is the game's own") {
    Fight alone;
    alone.up = 0x0001;
    alone.Down();
    alone.Hit(1, 30);
    CHECK(alone.life <= 0);
    CHECK_FALSE(alone.counter.Out(kGohma));
    Fight off;
    off.on = false;
    off.Down();
    off.Hit(1, 30);
    CHECK(off.life <= 0);
    CHECK_FALSE(off.counter.Out(kGohma));
    CHECK(off.counter.TakeLines().empty());
}

TEST_CASE("boss group: a new owner goes on with the count, a new body starts anew") {
    Fight a, b;
    b.ours = false;
    a.life = b.life = 7;
    a.Down();
    a.Hit(1, 30);
    a.Hit(3, 30);
    b.counter.In(kGohma, *a.counter.Out(kGohma));
    b.Down();
    b.life = a.life;
    b.counter.Hit(kGohma, 2, true, b.now);  // our own hit on the copy, just before he is ours
    b.ours = true;
    b.See();
    CHECK(b.counter.Out(kGohma)->done == 0x0007);
    b.Hit(4, 30);
    CHECK(b.life <= 0);
    b.down = false;
    b.life = 21;
    b.See();
    CHECK_FALSE(b.counter.Out(kGohma));
}

TEST_CASE("boss group: a player who never hits is never let off, only not waited for once gone") {
    Fight f;
    f.life = 7;
    f.Down();
    for (int downs = 0; downs < 20; ++downs) {
        for (const std::uint8_t p : {1, 2, 3}) f.Hit(p, 30);
        CHECK(f.life == 1);
        f.Up();
        f.Down();
    }
    f.up = 0x0007;  // the host kicks player 4
    f.See();
    f.Hit(1, 30);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: Ganon's last opening is all in the same down, one miss and all go again") {
    Fight f;
    f.boss = "Enemy_DungeonBoss_Ganon_SecondHalfBattle";
    f.up = 0x0007;
    f.life = 14;
    f.max = 18;
    f.Down();
    f.Hit(1, 30);
    f.Hit(2, 30);
    f.Up();
    f.Down();
    CHECK(f.counter.Out(f.boss)->done == 0);
    f.Hit(3, 30);
    CHECK(f.life == 1);
    for (int i = 0; i < 6; ++i) {  // everyone can hit: never let through
        f.Up();
        f.Down();
        f.Hit(1, 30);
        f.Hit(2, 30);
        CHECK(f.life == 1);
    }
    f.Hit(3, 30);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: the first Ganon has no last opening, half is enough") {
    Fight f;
    f.boss = "Enemy_DungeonBoss_Ganon";
    f.life = 10;
    f.max = 36;
    f.Down();
    CHECK_FALSE(f.counter.Out(f.boss)->last());
    f.Hit(1, 30);
    CHECK(f.life == 1);
    f.Hit(2, 30);
    CHECK(f.life <= 0);
}

TEST_CASE("boss group: the ball sent back at Ganondorf is no hit of his opening, an arrow in it is") {
    Fight f;
    const char* boss = "Enemy_DungeonBoss_Ganondorf";
    f.counter.Fit(boss, 0x0003, f.now);
    f.counter.Hit(boss, 1, false, f.now);
    const auto see = [&] { f.counter.See(boss, {kActor, 40, 70, true, false, false, true, true}, f.now); };
    see();
    f.counter.Hit(boss, 1, false, f.now + 100);
    CHECK(f.counter.Out(boss)->done == 0);
    f.now += CoopBossGroup::kSettleMs;
    see();
    f.counter.Hit(boss, 2, false, f.now);
    CHECK(f.counter.Out(boss)->done == 0x0002);
}

TEST_CASE("boss group: who joined between two downs and takes him over keeps the count") {
    Fight f;
    f.life = 7;  // the last opening
    f.ours = false;
    f.See();
    f.counter.In(kGohma, {coop::protocol::BossGroup::kLast, 3, 0x0007, 0x000F});
    f.See();
    f.ours = true;
    f.See();
    f.Down();
    CHECK_FALSE(f.counter.Enough(kGohma, f.now));
    f.Hit(4, 1);
    CHECK(f.counter.Enough(kGohma, f.now));
}

TEST_CASE("boss group: the banner says how many have hit") {
    Fight f;
    f.life = 7;
    f.Down();
    f.Hit(1, 1);
    f.Hit(1, 1);
    f.Hit(2, 1);
    const auto lines = f.counter.TakeLines();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "Queen Gohma: 1/4 (everyone must hit)");
    CHECK(lines[1] == "Queen Gohma: 2/4 (everyone must hit)");
}
