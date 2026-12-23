// SPDX-License-Identifier: GPL-3.0-or-later
// The down limit (coop_boss_down.h) and the group count (coop_boss_group.h) together: every boss with a limit can die.
// Who never hits holds a last opening (asked for: no idle rule), so "can die" means: as soon as everybody has hit, or the
// one who does not is gone.
#include "../../lichii/hook/coop_boss_down.h"
#include "../../lichii/hook/coop_boss_group.h"

#include <doctest/doctest.h>

#include <bit>
#include <string>
#include <utility>
#include <vector>

namespace {

using CoopBossGroup::Counts;

struct Row {
    const char* boss;
    std::int32_t life;
};
constexpr Row kRows[] = {{"Enemy_DungeonBoss_PhantomGanon", 42}, {"Enemy_DungeonBoss_Ganondorf", 70},
                         {"Enemy_DungeonBoss_Gohma", 21},        {"Enemy_DungeonBoss_Dodongo", 24},
                         {"Enemy_DungeonBoss_Barinade", 15},     {"Enemy_DungeonBoss_Volvagia", 60},
                         {"Enemy_DungeonBoss_Morpha", 48},       {"Enemy_DungeonBoss_BongoBongo", 56},
                         {"Enemy_DungeonBoss_Twinrova", 48},     {"Enemy_DungeonBoss_Ganon", 36},
                         {"Enemy_DungeonBoss_Ganon_SecondHalfBattle", 18}};

// One boss in the games of players 1 and 2, as their object walks and the owner's Life step run him.
struct World {
    struct Game {
        CoopBossGroup::Counter counter;
        CoopBossDown::Budget budget;
    };
    std::string boss;
    std::int32_t life, max;
    int players;
    std::uint16_t up;
    Game games[2];
    int owner = 0;
    std::uint64_t actor = 0x1000;
    std::uint64_t now = 100'000;
    bool down = false, reaction = false;

    World(std::string name, std::int32_t full, int n)
        : boss(std::move(name)), life(full), max(full), players(n), up(static_cast<std::uint16_t>((1u << n) - 1)) {
        See();
        See();
    }
    bool Caught() const {
        const auto* rule = CoopBossGroup::RuleOf(boss);
        return rule != nullptr && rule->counts == Counts::caught;
    }
    void See() {
        now += 100;
        games[owner].counter.Fit(boss, up, now);
        if (Caught()) games[1 - owner].counter.Fit(boss, up, now);
        for (int g = 0; g < 2; ++g) {
            CoopBossDown::Budget::Look look;
            look.actor = actor;
            look.life = life;
            look.max = max;
            look.down = down;
            look.reaction = reaction;
            look.ours = g == owner;
            look.others = std::popcount(up) >= 2;
            look.ball = !down;
            look.passed = CoopBossDown::FinalAt(boss, life);  // (his final volley was sent back by everyone)
            CoopBossGroup::SeeDown(games[g].counter, games[g].budget, boss, look, true, now);
        }
        if (const auto out = games[owner].counter.Out(boss)) games[1 - owner].counter.In(boss, *out);
    }
    void Hit(int player, std::int32_t hurt) {
        const bool took = CoopBossGroup::RuleOf(boss) == nullptr || CoopBossGroup::RuleOf(boss)->counts != Counts::no_life;
        for (int g = 0; g < 2; ++g) {
            if (g != owner && g != player - 1) continue;  // (the owner hears of all, another game knows its own Link's)
            if (Caught()) {
                games[g].counter.Caught(boss, static_cast<std::uint8_t>(player), now);
            } else {
                games[g].counter.Hit(boss, static_cast<std::uint8_t>(player), took, now);
            }
        }
        Game& o = games[owner];
        life -= o.budget.Guarded() == actor ? o.budget.Step(actor, life, hurt, o.counter.Enough(boss, now)) : hurt;
        See();
    }
    // 3 s of hits, each of `hitters` in turn.
    void Hits(const std::vector<int>& hitters) {
        for (int i = 0; i < 30 && life > 0; ++i) {
            if (i % 3 == 0) {
                Hit(hitters[static_cast<std::size_t>(i / 3) % hitters.size()], 4);
            } else {
                See();
            }
        }
    }
    void Opening(const std::vector<int>& hitters) {
        down = true;
        See();
        Hits(hitters);
        down = false;
        for (int i = 0; i < 25 && life > 0; ++i) See();
    }
    std::vector<int> Everyone() const {
        std::vector<int> all;
        for (int p = 1; p <= players; ++p) all.push_back(p);
        return all;
    }
};

enum class Turn { none, hand_over_up, hand_over_down, hand_over_twice, reload_owner, wipe };

void Take(World& w, Turn turn) {
    switch (turn) {
    case Turn::none:
        return;
    case Turn::hand_over_twice:
    case Turn::hand_over_up:
        w.owner = 1 - w.owner;
        break;
    case Turn::hand_over_down:
        w.down = true;
        w.See();
        w.Hit(1, 1);
        w.owner = 1 - w.owner;
        break;
    case Turn::reload_owner:  // the owner loads: its game forgets all of it and the other one has him
        w.games[w.owner].counter.Forget();
        w.games[w.owner].budget.Forget();
        w.owner = 1 - w.owner;
        break;
    case Turn::wipe:  // everyone loads: another body, full life
        for (auto& g : w.games) {
            g.counter.Forget();
            g.budget.Forget();
        }
        w.actor += 0x1000;
        w.life = w.max;
        break;
    }
    w.See();
}

}  // namespace

TEST_CASE("boss down and group: every boss can die, one hitter first, 2 and 4 players, hand-over and reload") {
    for (const Row& row : kRows) {
        for (const std::int32_t life : {row.life, row.life * 5 / 4, row.life * 3 / 2, row.life * 2}) {
            for (const int players : {2, 4}) {
                for (const Turn turn : {Turn::none, Turn::hand_over_up, Turn::hand_over_down, Turn::hand_over_twice,
                                        Turn::reload_owner, Turn::wipe}) {
                    for (int at = 0; at < 9; ++at) {
                        for (const bool leave : {false, true}) {
                            CAPTURE(row.boss);
                            CAPTURE(life);
                            CAPTURE(players);
                            CAPTURE(static_cast<int>(turn));
                            CAPTURE(at);
                            CAPTURE(leave);
                            World w(row.boss, life, players);
                            // Only player 1 hits. Nobody else is let off: what he may not finish alone lives on.
                            for (int i = 0; i < 12 && w.life > 0; ++i) {
                                if (i == at || (turn == Turn::hand_over_twice && i == at + 1)) Take(w, turn);
                                w.Opening({1});
                            }
                            const auto* rule = CoopBossGroup::RuleOf(row.boss);
                            if (rule != nullptr && rule->last != CoopBossGroup::Last::none && turn == Turn::none) {
                                CHECK(w.life > 0);
                            }
                            // Then the others hit too, or leave him alone with the boss.
                            if (leave) w.up = 1;
                            int more = 0;
                            while (w.life > 0 && more < 14) {
                                w.Opening(leave ? std::vector<int>{1} : w.Everyone());
                                ++more;
                            }
                            CHECK(w.life <= 0);
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("boss down and group: a boss who is never let up can die, and only by everyone") {
    for (const Row& row : kRows) {
        for (const int players : {2, 4}) {
            for (const bool reaction : {false, true}) {
                CAPTURE(row.boss);
                CAPTURE(players);
                CAPTURE(reaction);
                World w(row.boss, row.life, players);
                w.down = true;
                w.See();
                w.down = !reaction;
                w.reaction = reaction;
                const auto* rule = CoopBossGroup::RuleOf(row.boss);
                for (int i = 0; i < 100 && w.life > 0; ++i) w.Hits({1});  // 5 min
                if (rule != nullptr && rule->last != CoopBossGroup::Last::none && !w.Caught() && !reaction) {
                    CHECK(w.life > 0);  // (flinching with no down for 40 s: the game's own again)
                }
                w.down = true;  // (at last a down is read again)
                for (int i = 0; i < 200 && w.life > 0; ++i) w.Hits(w.Everyone());
                CHECK(w.life <= 0);
            }
        }
    }
}

TEST_CASE("boss down and group: down and flinching by turns without end, only everyone finishes him") {
    for (const Row& row : kRows) {
        const auto* rule = CoopBossGroup::RuleOf(row.boss);
        for (const bool reaction : {false, true}) {  // (between two downs: a flinch, or no animation read)
            for (const int half : {6, 8, 10, 12, 14, 18}) {  // walks of 100 ms
                CAPTURE(row.boss);
                CAPTURE(reaction);
                CAPTURE(half);
                World w(row.boss, row.life, 2);
                const auto run = [&](const std::vector<int>& hitters, int walks) {
                    for (int i = 0; i < walks && w.life > 0; ++i) {
                        w.down = i / half % 2 == 0;
                        w.reaction = !w.down && reaction;
                        if (i % 3 == 0) {
                            w.Hit(hitters[static_cast<std::size_t>(i / 3) % hitters.size()], 4);
                        } else {
                            w.See();
                        }
                    }
                };
                run({1}, 4000);
                if (rule != nullptr && rule->last != CoopBossGroup::Last::none && !w.Caught()) CHECK(w.life > 0);
                run({1, 2}, 6000);
                CHECK(w.life <= 0);
            }
        }
    }
}

TEST_CASE("boss down and group: alone there is neither, one hit in any down may finish him") {
    for (const Row& row : kRows) {
        CAPTURE(row.boss);
        World w(row.boss, row.life, 1);
        w.down = true;
        w.See();
        w.Hit(1, row.life);
        CHECK(w.life == 0);
    }
}

TEST_CASE("boss down and group: the next opening's down seen before its count, then we own him: he can die") {
    // Player 1's game had the opening before the last one, and has him back for the last one.
    World w("Enemy_DungeonBoss_Gohma", 21, 2);
    w.Opening({1});
    w.Opening({1});
    CHECK(w.life == 7);
    w.owner = 1;
    w.See();
    w.Opening({1});
    CHECK(w.life == 1);
    w.owner = 0;
    w.See();
    w.Opening({1, 2});
    CHECK(w.life <= 0);
}

TEST_CASE("boss down and group: the log names the group when that is what cuts the hit") {
    CoopBossDown::Budget budget;
    CoopBossDown::Budget::Look look;
    look.actor = 0x1000;
    look.life = 7;
    look.max = 21;
    look.down = look.ours = look.others = true;
    budget.See("Enemy_DungeonBoss_Gohma", look, 1000);
    CHECK(budget.Why(0x1000, false) == "not enough players have hit at this opening yet");
    CHECK(budget.Why(0x1000, true) == "this down's share is used up");
}
