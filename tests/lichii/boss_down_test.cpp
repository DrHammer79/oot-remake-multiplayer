// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit: one down of a rally boss takes at most its share of his life (coop_boss_down.h).
#include "../../lichii/hook/coop_boss_down.h"
#include "../../lichii/hook/coop_enhance.h"

#include <doctest/doctest.h>

#include <string>
#include <utility>

using CoopBossDown::Budget;

namespace {
constexpr const char* kGanon = "Enemy_DungeonBoss_PhantomGanon";
constexpr std::uint64_t kActor = 0x1000;

struct Fight {
    Budget budget;
    Budget::Look look{kActor, 42, 42, false, true, true, false, false};
    std::uint64_t now = 10'000;

    bool See() { return budget.See(kGanon, look, now += 100); }
    void Down() {
        look.down = true;
        See();
    }
    bool Up() {
        look.down = false;
        See();
        now += CoopBossDown::kDownGapMs;
        return See();
    }
    void Hit(std::int32_t hurt) {
        look.life -= budget.Step(kActor, look.life, hurt);
        See();
    }
};
}  // namespace

TEST_CASE("boss down: many players' hits take one share a down, the last down only after a final volley") {
    Fight f;
    f.look.ball = true;
    f.See();
    f.Hit(8);  // the game's own hit before his first down: no share has begun, so it takes its life
    CHECK(f.look.life == 34);
    int downs = 0;
    while (f.look.life > 14) {
        f.Down();
        ++downs;
        for (int hit = 0; hit < 10; ++hit) {
            f.Hit(8);
        }
        CHECK(f.look.life == 34 - 14 * downs);
        f.look.down = false;
        f.Hit(8);  // a late hit as he gets up: still this down's
        CHECK(f.look.life == 34 - 14 * downs);
        CHECK_FALSE(f.Up());
    }
    CHECK(downs == CoopBossDown::kPhantomGanon.downs - 1);
    CHECK(CoopBossDown::FinalAt(kGanon, f.look.life));
    f.Hit(20);  // between the downs, before the final volley: never his last life
    CHECK(f.look.life == 1);
    // A light arrow's down, no volley completed: he lives.
    f.Down();
    f.Hit(20);
    f.Hit(20);
    CHECK(f.look.life == 1);
    f.Up();
    // The volley is completed: this down may finish him.
    f.look.passed = true;
    f.Down();
    f.Hit(20);
    CHECK(f.look.life < 1);
}

TEST_CASE("boss down: he lives through the last down, so a new final volley is due") {
    Fight f;
    f.look.life = 14;
    f.look.passed = true;
    f.Down();
    f.Hit(5);
    CHECK(f.look.life == 9);
    CHECK(f.Up());
}

TEST_CASE("boss down: a new owner in the middle of a down goes on with its share, who joined in it too") {
    Fight copy;
    copy.look.ours = false;
    copy.look.ball = true;
    copy.See();
    copy.Down();
    copy.look.life = 33;  // the old owner's hits
    copy.See();
    CHECK(copy.budget.Guarded() == 0);
    copy.look.ours = true;
    copy.See();
    CHECK(copy.budget.Guarded() == kActor);
    copy.Hit(30);
    CHECK(copy.look.life == 28);

    Fight joined;
    joined.look.ours = false;
    joined.look.life = 33;
    joined.Down();
    joined.look.ours = true;
    joined.See();
    joined.Hit(30);
    CHECK(joined.look.life == 28);
}

TEST_CASE("boss down: alone he is the game's own, the other player down in a down does not lift the limit") {
    Fight f;
    f.look.others = false;
    f.look.ball = true;
    f.See();
    f.Down();
    CHECK(f.budget.Guarded() == 0);
    f.Hit(30);
    CHECK(f.look.life == 12);

    Fight two;
    two.Down();
    two.look.others = false;  // the other one goes down
    two.See();
    two.Hit(30);
    CHECK(two.look.life == 28);
}

TEST_CASE("a fight's multiplayer changes are asked from its start on and end with its body") {
    using CoopBossDown::Fights;
    constexpr auto kDorf = CoopBossDown::kGanondorf.boss;
    const Fights::Body seen[] = {{kDorf, 0x1000, false}};
    const Fights::Body begun[] = {{kDorf, 0x1000, true}};
    const Fights::Body next[] = {{kDorf, 0x2000, false}};
    Fights fights;
    CHECK_FALSE(fights.On(kDorf));
    CHECK(fights.Walk(seen).empty());
    CHECK_FALSE(fights.Begun(kDorf));  // in the room, his fight not started: not asked yet
    fights.Told(kDorf, true);
    CHECK_FALSE(fights.On(kDorf));
    fights.Walk(begun);
    CHECK(fights.Begun(kDorf));
    CHECK_FALSE(fights.On(kDorf));  // the answer is not here yet: the original fight
    fights.Told(kDorf, true);
    CHECK(fights.Walk(seen).empty());  // begun once is enough
    CHECK(fights.Begun(kDorf));
    CHECK(fights.On(kDorf));
    CHECK(fights.Walk(next) == std::vector<std::string>{std::string(kDorf)});  // another body: that fight is over
    CHECK_FALSE(fights.Begun(kDorf));
    CHECK_FALSE(fights.On(kDorf));
    CHECK(fights.Forget().empty());  // (never begun)
    fights.Walk(begun);
    CHECK(fights.Forget().size() == 1);
}

// boss-down-limit-rest: the other main bosses. No rally: outside his downs a fight is the game's own.
namespace {
struct Main {
    std::string boss;
    Budget budget;
    Budget::Look look;
    std::uint64_t now = 10'000;

    Main(std::string name, std::int32_t max) : boss(std::move(name)) {
        look.actor = kActor;
        look.life = look.max = max;
        look.ours = look.others = true;
    }
    bool See(std::uint64_t ms = 100) { return budget.See(boss, look, now += ms); }
    void Down() {
        look.down = true;
        See();
    }
    void Up() {
        look.down = look.reaction = false;
        See();
        See(CoopBossDown::kDownGapMs + 1);
    }
    void Hit(std::int32_t hurt) {
        look.life -= budget.Step(kActor, look.life, hurt);
        See();
    }
};
}  // namespace

TEST_CASE("boss down: every main boss dies after its solo count of downs, however many hit") {
    const struct {
        const char* boss;
        std::int32_t life;
        int downs;
    } rows[] = {{"Enemy_DungeonBoss_Gohma", 21, 3},      {"Enemy_DungeonBoss_Dodongo", 24, 3},
                {"Enemy_DungeonBoss_Barinade", 15, 4},   {"Enemy_DungeonBoss_Volvagia", 60, 5},
                {"Enemy_DungeonBoss_Morpha", 48, 5},     {"Enemy_DungeonBoss_BongoBongo", 56, 4},
                {"Enemy_DungeonBoss_Twinrova", 48, 4},   {"Enemy_DungeonBoss_Ganon", 36, 3},
                {"Enemy_DungeonBoss_Ganon_SecondHalfBattle", 18, 2}};
    for (const auto& row : rows) {
        CAPTURE(row.boss);
        const CoopBossDown::Limit* limit = CoopBossDown::LimitOf(row.boss);
        REQUIRE(limit != nullptr);
        CHECK(limit->downs == row.downs);
        Main f(row.boss, row.life);
        f.See();
        int downs = 0;
        while (f.look.life > 0 && downs < 20) {
            f.Down();
            ++downs;
            for (int hit = 0; hit < 40 && f.look.life > 0; ++hit) {
                f.Hit(4);
            }
            CHECK_FALSE(f.budget.See(f.boss, f.look, f.now));  // (no final volley is ever due)
            f.Up();
        }
        CHECK(downs == row.downs);
    }
    CHECK(CoopBossDown::LimitOf("Enemy_DungeonBoss_Koume") == nullptr);  // the sisters: the game's own
}

TEST_CASE("boss down: every main boss is asked for at the fight's start, so a late second player counts") {
    using coop::protocol::EnhanceState;
    for (const CoopBossDown::Limit& limit : CoopBossDown::kRest) {
        CAPTURE(limit.boss);
        CoopBossDown::Fights fights;
        CoopEnhance::Fights option;
        const CoopEnhance::Key key{CoopEnhance::Kind::enemy, 7};
        Main f(std::string(limit.boss), 60);
        // One walk, in WalkFights' order: the fights, the option of a begun one, then his lost life.
        const auto walk = [&](bool begun) {
            const CoopBossDown::Fights::Body here[] = {{limit.boss, kActor, begun}};
            fights.Walk(here);
            if (fights.Begun(limit.boss)) {
                fights.Told(limit.boss, option.Ask(key, 16, true).on);
            }
            if (f.look.life < f.look.max) {
                option.Hurt(key);
            }
            f.look.others = fights.On(limit.boss);
            f.See();
        };
        walk(false);
        CHECK(option.TakeOut().empty());  // he only stands there
        walk(true);
        const auto asked = option.TakeOut();  // no down and no damage yet
        REQUIRE(asked.size() == 1);
        CHECK(asked[0].state == EnhanceState::start);
        option.Answer({key.kind, key.id, EnhanceState::start, false, 1});  // one player is in
        walk(true);
        CHECK_FALSE(fights.On(limit.boss));
        option.Answer({key.kind, key.id, EnhanceState::start, true, 2});  // the second one comes
        walk(true);
        CHECK(fights.On(limit.boss));
        f.look.down = true;
        walk(true);
        f.look.life -= f.budget.Step(kActor, f.look.life, 1000);  // the first damage of the fight, everyone's at once
        CHECK(f.look.life == 60 - limit.down_life);
        walk(true);
        const auto hurt = option.TakeOut();
        REQUIRE(hurt.size() == 1);
        CHECK(hurt[0].state == EnhanceState::hurt);  // fixed only now
        CHECK(fights.On(limit.boss));
    }
}

TEST_CASE("boss down: the fight with Koume and Kotake goes on with Twinrova and is over with the last of them") {
    using CoopBossDown::Fights;
    constexpr std::string_view kKoume = "Enemy_DungeonBoss_Koume";
    constexpr std::string_view kKotake = "Enemy_DungeonBoss_Kotake";
    constexpr std::string_view kTwinrova = "Enemy_DungeonBoss_Twinrova";
    Fights fights;
    const Fights::Body sisters[] = {{kKoume, 0x1000, true, 7}, {kKotake, 0x2000, true, 7}};
    CHECK(fights.Walk(sisters).empty());
    CHECK(fights.Begun(kKoume));  // the option is asked with them, not at the fused one's first down
    const Fights::Body one[] = {{kKotake, 0x2000, true, 7}};
    CHECK(fights.Walk(one).empty());
    const Fights::Body fused[] = {{kTwinrova, 0x3000, true, 7}};
    CHECK(fights.Walk(fused).empty());
    CHECK(fights.Walk({}) == std::vector<std::string>{std::string(kTwinrova)});
}

TEST_CASE("boss down: a main boss takes the game's own damage before, between and without downs") {
    Main f("Enemy_DungeonBoss_Gohma", 21);
    f.See();
    CHECK(f.budget.Guarded() == 0);
    f.Hit(2);  // the shot that brings her down
    CHECK(f.look.life == 19);
    f.Down();
    f.Hit(30);
    CHECK(f.look.life == 12);
    f.look.down = false;
    f.Hit(30);  // a late hit just after
    CHECK(f.look.life == 12);
    f.Up();
    CHECK(f.budget.Guarded() == 0);
    f.Hit(3);
    CHECK(f.look.life == 9);
    f.Hit(30);  // no down read at all: never unkillable
    CHECK(f.look.life < 1);
}

TEST_CASE("boss down: a chain of hit reactions stays one down, and starts none") {
    Main f("Enemy_DungeonBoss_BongoBongo", 56);
    f.look.reaction = true;
    f.See();
    CHECK(f.budget.Guarded() == 0);
    f.look.reaction = false;
    f.Down();
    f.look.down = false;
    f.look.reaction = true;
    for (int i = 0; i < 60; ++i) {  // 6 s of hits, one after the other
        f.Hit(4);
    }
    f.Down();
    f.Hit(4);
    CHECK(f.look.life == 42);
}

TEST_CASE("boss down: the option's answer in the middle of a down, and a new owner who joined in it") {
    Main f("Enemy_DungeonBoss_Volvagia", 60);
    f.look.others = false;  // not answered yet
    f.Down();
    f.Hit(4);
    CHECK(f.look.life == 56);
    f.look.others = true;
    f.See();
    f.Hit(30);
    CHECK(f.look.life == 48);

    Main joined("Enemy_DungeonBoss_Barinade", 15);  // his downs begin at 15, 11, 7 and 3
    joined.look.life = 10;
    joined.look.ours = false;
    joined.Down();
    joined.look.ours = true;
    joined.See();
    joined.Hit(30);
    CHECK(joined.look.life == 7);
}

TEST_CASE("boss down: solo or the option off, a main boss is the game's own") {
    Main f("Enemy_DungeonBoss_Dodongo", 24);
    f.look.others = false;
    f.Down();
    CHECK(f.budget.Guarded() == 0);
    f.Hit(30);
    CHECK(f.look.life < 1);
}

// down-limit-4: a hit outside a down belongs to no share, and nothing may leave a boss who cannot die.
TEST_CASE("boss down: hits outside the downs take life, but never one of a rally boss's downs") {
    for (const CoopBossDown::Limit* limit : {&CoopBossDown::kPhantomGanon, &CoopBossDown::kGanondorf}) {
        CAPTURE(limit->boss);
        const std::int32_t full = limit->down_life * limit->downs;
        for (const std::int32_t between : {0, 1, 5, 100}) {
            for (const std::int32_t in_down : {1, 5, 100}) {
                CAPTURE(between);
                CAPTURE(in_down);
                Main f(std::string(limit->boss), full);
                f.look.ball = true;
                f.See();
                int downs = 0;
                while (f.look.life > 0 && downs < 100) {
                    f.Hit(between);
                    REQUIRE(f.look.life > 0);  // never dead outside a down
                    f.look.passed = CoopBossDown::FinalAt(limit->boss, f.look.life);
                    f.Down();
                    ++downs;
                    f.Hit(in_down);
                    f.Up();
                }
                CHECK(f.look.life <= 0);  // he can always die
                CHECK(downs >= limit->downs);
                if (in_down == 100) {
                    CHECK(downs == limit->downs);
                }
            }
        }
    }
    // The hit of the play-test: 1 at life 39, while he flew before his first down.
    Main seen(std::string(CoopBossDown::kPhantomGanon.boss), 42);
    seen.look.life = 39;
    seen.look.ball = true;
    seen.See();
    seen.Hit(1);
    CHECK(seen.look.life == 38);
}

TEST_CASE("boss down: a group that never lets him up gets a new share, so no boss stays undying") {
    for (const CoopBossDown::Limit& limit : CoopBossDown::kRest) {
        for (const bool reaction : {false, true}) {  // down again at once, or flinching at every hit
            CAPTURE(limit.boss);
            CAPTURE(reaction);
            Main f(std::string(limit.boss), 60);
            f.Down();
            f.look.down = !reaction;
            f.look.reaction = reaction;
            int tenths = 0;
            while (f.look.life > 0 && tenths < 6000) {
                f.Hit(4);
                ++tenths;
            }
            CHECK(f.look.life <= 0);
        }
    }
    Main f("Enemy_DungeonBoss_Gohma", 21);  // the walk stands still in a menu: that time is none of his down's
    f.Down();
    f.Hit(30);
    f.See(120'000);
    f.Hit(30);
    CHECK(f.look.life == 14);
}

TEST_CASE("boss down: the log's reason for a cut hit is the one that holds") {
    Fight f;
    f.look.ball = true;
    f.See();
    CHECK(f.budget.Why(kActor) == "he is up: the rest is kept for the downs to come");
    f.Down();
    CHECK(f.budget.Why(kActor) == "this down's share is used up");
    f.Hit(30);
    f.look.down = false;
    f.See();
    CHECK(f.budget.Why(kActor) == "he just got up: the last down's share is used up");
    f.Up();
    f.look.life = 14;
    f.Down();
    CHECK(f.budget.Why(kActor) == "no final volley is completed yet: he keeps 1");
    CHECK(f.budget.Why(0x2000).empty());
}
