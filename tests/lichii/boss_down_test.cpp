// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit: one down of a rally boss takes at most its share of his life (coop_boss_down.h).
#include "../../lichii/hook/coop_boss_down.h"

#include <doctest/doctest.h>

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
