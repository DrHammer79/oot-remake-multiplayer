// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit: one down of a rally boss takes at most its share of his life (coop_boss_down.h).
#include "../../lichii/hook/coop_boss_down.h"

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
    f.Hit(8);  // an arrow before his first down
    CHECK(f.look.life == 42);
    int downs = 0;
    while (f.look.life > 14) {
        f.Down();
        ++downs;
        for (int hit = 0; hit < 10; ++hit) {
            f.Hit(8);
        }
        CHECK_FALSE(f.Up());
        f.Hit(8);  // a late hit after he got up
        CHECK(f.look.life == 42 - 14 * downs);
    }
    CHECK(downs == CoopBossDown::kPhantomGanon.downs - 1);
    CHECK(CoopBossDown::FinalAt(kGanon, f.look.life));
    f.Hit(20);  // between the downs, before the final volley
    CHECK(f.look.life == 14);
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
