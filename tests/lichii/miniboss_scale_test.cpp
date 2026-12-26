// SPDX-License-Identifier: GPL-3.0-or-later

#include <doctest/doctest.h>

#include <iterator>
#include <map>
#include <optional>
#include <string>

#include "coop_miniboss_fight.h"
#include "coop_miniboss_scale.h"

using namespace CoopMinibossFight;
using namespace CoopMinibossScale;

TEST_CASE("mini-boss scaling: enemies and recovery for one placed enemy, 1 to 16 players") {
    struct Row { unsigned players, enemies, recovery; };
    for (const Row& r : {Row{1, 1, 100}, Row{2, 1, 85}, Row{3, 1, 70}, Row{4, 1, 55}, Row{5, 1, 40}, Row{6, 2, 70},
                         Row{8, 2, 55}, Row{10, 2, 40}, Row{12, 3, 55}, Row{16, 4, 55}}) {
        CAPTURE(r.players);
        CHECK(Enemies(r.players, 1, 16) == r.enemies);
        CHECK(RecoveryPercent(r.players, r.enemies) == r.recovery);
    }
}

TEST_CASE("mini-boss scaling: never fewer than placed, never more than the room holds, Difficulty's not added") {
    CHECK(Enemies(2, 2, 4) == 2);        // a pair stays a pair
    CHECK(RecoveryPercent(1, 2) == 100);
    CHECK(Enemies(16, 1, 2) == 2);       // a small room
    CHECK(RecoveryPercent(16, 2) == 40); // and the floor holds there
    CHECK(Enemies(16, 3, 2) == 3);       // placed wins over the room
    CHECK(Enemies(6, 1, 4, 3) == 3);     // Difficulty's three, not five
    CHECK(Enemies(0, 0, 0) == 1);
}

TEST_CASE("mini-boss scaling: the shortest time to hit back is kept") {
    CHECK(RecoveryFrames(100, 40, 30) == 40);
    CHECK(RecoveryFrames(50, 40, 30) == 30);
    CHECK(RecoveryFrames(20, 40, 30) == 20);  // short in the game itself: unchanged
    CHECK(RecoveryFrames(50, 100, 30) == 50);
}

TEST_CASE("mini-boss scaling: an Iron Knuckle's walking speed, capped") {
    CHECK(KnuckleSpeedPercent(1) == 100);
    CHECK(KnuckleSpeedPercent(2) == 115);
    CHECK(KnuckleSpeedPercent(4) == 145);
    CHECK(KnuckleSpeedPercent(6) == 175);
    CHECK(KnuckleSpeedPercent(8) == 200);
    CHECK(KnuckleSpeedPercent(16) == 200);
}

TEST_CASE("mini-boss fight: scaled from what the game rolled, never under the shortest wait") {
    CHECK(ScaledFrames(210.0f, 40) == doctest::Approx(84.0f));
    CHECK(ScaledFrames(60.0f, 40) == doctest::Approx(30.0f));
    CHECK(ScaledFrames(20.0f, 40) == 20.0f);
    CHECK(ScaledFrames(210.0f, 100) == 210.0f);
    CHECK(ScaledFrames(-1.0f, 40) == -1.0f);
    CHECK(ScaledRatio(2.0f, 55) == doctest::Approx(1.1f));   // (an enemy with a ratio of its own)
    CHECK(ScaledRatio(-1.0f, 55) == -1.0f);
    CHECK_FALSE(ScaledCounter("WaitAfterRepelledFrame"));
    CHECK(Scaled("Enemy_MiddleBoss_Lizalfos"));
    CHECK_FALSE(Scaled("Enemy_Dinolfos_Haribote"));
    // A randomizer seed's custom enemy goes by the enemy it is a copy of.
    CHECK_FALSE(Scaled("Enemy_C_Test"));
    CoopEnemyBase::Set({{"Enemy_C_Test", "Enemy_Lizalfos"}});
    CHECK(Scaled("Enemy_C_Test"));
    CHECK(CoopMinibossFight::AttackAtOnce("Enemy_C_Test"));
    CoopEnemyBase::Set({});
}

TEST_CASE("mini-boss fight: Stalfos, White Wolfos and thieves, under all their names") {
    for (const char* name : {"Enemy_Stalfos", "Enemy_Stalfos_Weak", "Enemy_Stalfos_ForChild", "Enemy_Stalfos_AlwaysRespawn",
                             "Enemy_Wolfos_White", "Enemy_MiddleBoss_GerudoThief", "Enemy_MiddleBoss_GerudoThief_04"})
        CHECK(Scaled(name));
    for (const char* name : {"Enemy_Wolfos", "Enemy_Stalfos_Dictionary", "Enemy_MiddleBoss_GerudoThief_Dictionary",
                             "Enemy_MiddleBoss_FlareDancer", "Enemy_IronKnuckle_White"})
        CHECK_FALSE(Scaled(name));
    CHECK(CoopMinibossFight::Kind("Enemy_MiddleBoss_GerudoThief_02") == CoopMinibossFight::Kind("Enemy_MiddleBoss_GerudoThief_03"));
    // Stalfos take turns, so a pair of them is scaled as a pair. Two thieves already leave no break.
    CHECK_FALSE(CoopMinibossFight::AttackAtOnce("Enemy_Stalfos_Weak"));
    CHECK_FALSE(CoopMinibossFight::AttackAtOnce("Enemy_Wolfos_White"));
    CHECK(CoopMinibossFight::AttackAtOnce("Enemy_MiddleBoss_GerudoThief_02"));
    CHECK(ScaledCounter("Stalfos_CoopAttackCooldown"));
    CHECK_FALSE(ScaledCounter("Stalfos_CameraTrackingTimer"));
    CHECK_FALSE(ScaledCounter("Wolfos_NoBackFlipToWithdraw"));   // its dodge
    CHECK_FALSE(ScaledCounter("EscapeKeepTime"));                // the Flare Dancer's core: the time to hit it
    CHECK(CoopMinibossFight::ScaledFrames(3.0f, 40) == 3.0f);     // the turn's change stays
}

TEST_CASE("mini-boss fight: Dead Hand stays under the ground for less time") {
    CHECK(Scaled("Enemy_DeadHand"));
    CHECK_FALSE(Scaled("Enemy_DeadHand_Hand"));   // the hands: the grab and the rescue stay
    CHECK_FALSE(CoopMinibossFight::AttackAtOnce("Enemy_DeadHand"));
    CHECK(ScaledCounter("DeadHand_NotAppearTimer"));
    CHECK_FALSE(ScaledCounter("DeadHand_AppearTimerAfterDive"));
    CHECK(CoopMinibossFight::ScaledFrames(180.0f, CoopMinibossScale::RecoveryPercent(4, 1)) == doctest::Approx(99.0f));
}

TEST_CASE("mini-boss fight: an Iron Knuckle only walks faster") {
    CHECK(CoopMinibossFight::Knuckle("Enemy_MiddleBoss_IronKnuckle_Nabooru"));
    CHECK_FALSE(CoopMinibossFight::Knuckle("Enemy_IronKnuckle_White_Dictionary"));
    CHECK_FALSE(Scaled("Enemy_IronKnuckle_White"));
    Table table;
    Fights fights;
    bool on = true;
    const auto ask = [&](std::uint64_t, unsigned) { return Fights::Values{on, 4}; };
    const auto nothing = [](std::uint64_t) {};
    Fights::Here a{7, 0x1000, 0x2000, 4, 2};
    a.walks = true;
    fights.Frame({a}, table, ask, nothing, nothing);
    CHECK(fights.WalkPercent() == 100);   // sits: no fight yet
    table.Asks(0x1000);
    const auto said = fights.Frame({a}, table, ask, nothing, nothing);
    REQUIRE(said.size() == 1);
    CHECK(said[0].walks);
    CHECK(fights.WalkPercent() == 145);
    CHECK(table.Asks(0x1000) == 100);       // its waits are the game's
    CHECK(table.OfCounters(0x2000) == 100);
    fights.Frame({}, table, ask, nothing, nothing);   // dead
    CHECK(fights.WalkPercent() == 100);
    on = false;
    fights.Frame({a}, table, ask, nothing, nothing);
    table.Asks(0x1000);
    fights.Frame({a}, table, ask, nothing, nothing);
    CHECK(fights.WalkPercent() == 100);
    fights.Clear(table);
    CHECK(fights.WalkPercent() == 100);
}

TEST_CASE("mini-boss fight: counted at the first attack, the same to the end") {
    Table table;
    Fights fights;
    int over = 0;
    bool on = true;
    std::optional<unsigned> first;
    const auto ask = [&](std::uint64_t, unsigned players) {
        if (!first) first = players;
        return Fights::Values{on, *first};
    };
    int hurts = 0;
    const auto hurt = [&](std::uint64_t) { ++hurts; };
    const auto end = [&](std::uint64_t) { ++over; };
    Fights::Here a{7, 0x1000, 0x2000, 1, 1};
    CHECK(fights.Frame({a}, table, ask, hurt, end).empty());
    CHECK(table.Any());
    CHECK_FALSE(first);   // here, but no fight yet: nobody counted
    a.players = 4;
    CHECK(table.Asks(0x1000) == 100);
    CHECK(table.Asks(0x9999) == 100);
    const auto said = fights.Frame({a}, table, ask, hurt, end);
    REQUIRE(said.size() == 1);
    CHECK(said[0].percent == 55);
    CHECK(table.Asks(0x1000) == 55);
    CHECK(table.OfCounters(0x2000) == 55);
    a.players = 2;   // two leave: nothing changes
    CHECK(fights.Frame({a}, table, ask, hurt, end).empty());
    CHECK(table.Asks(0x1000) == 55);
    CHECK(fights.Frame({}, table, ask, hurt, end).empty());   // dead or gone
    CHECK(over == 1);
    CHECK_FALSE(table.Any());
    CHECK(table.Asks(0x1000) == 100);
    // Another enemy at the same address starts anew, and the option off leaves it as it is.
    on = false;
    a.id = 8;
    fights.Frame({a}, table, ask, hurt, end);
    CHECK_FALSE(table.Asked(0x1000));
    table.Asks(0x1000);
    fights.Frame({a}, table, ask, hurt, end);
    CHECK(table.Asks(0x1000) == 100);
    fights.Clear(table);
    CHECK_FALSE(table.Any());
    // Two that attack at once keep the game's own waits, also when one falls. Others are scaled as a pair.
    on = true;
    CHECK(CoopMinibossFight::AttackAtOnce("Enemy_Lizalfos"));
    Fights::Here b{9, 0x3000, 0x4000, 4, 2, true}, c{10, 0x5000, 0x6000, 4, 2, false};
    fights.Frame({b, c}, table, ask, hurt, end);
    table.Asks(0x3000);
    table.Asks(0x5000);
    fights.Frame({b, c}, table, ask, hurt, end);
    CHECK(table.Asks(0x3000) == 100);
    CHECK(table.Asks(0x5000) == 85);
    b.enemies = 1;
    fights.Frame({b}, table, ask, hurt, end);
    CHECK(table.Asks(0x3000) == 100);
}

TEST_CASE("mini-boss fight: one player ahead, the next one turns it on before the first life is lost") {
    Table table;
    Fights fights;
    Fights::Values values{false, 1};
    int asked = 0, hurts = 0;
    const auto ask = [&](std::uint64_t, unsigned) { ++asked; return values; };
    const auto hurt = [&](std::uint64_t) { ++hurts; };
    const auto end = [](std::uint64_t) {};
    // A game that does not run its AI asks once it attacks near its Link.
    Fights::Here a{7, 0x1000, 0x2000, 1, 1};
    fights.Frame({a}, table, ask, hurt, end);
    CHECK(asked == 0);
    a.attacks_us = true;
    CHECK(fights.Frame({a}, table, ask, hurt, end).empty());
    CHECK(asked == 1);
    CHECK(table.Asks(0x1000) == 100);
    a.attacks_us = false;
    values = {true, 2};   // the server's later answer
    CHECK(fights.Frame({a}, table, ask, hurt, end).size() == 1);
    CHECK(table.Asks(0x1000) == 85);
    CHECK(hurts == 0);
    a.hurt = true;
    fights.Frame({a}, table, ask, hurt, end);
    CHECK(hurts == 1);
}

TEST_CASE("mini-boss fight: a counter is found by its key in the game's two trees") {
    std::map<std::uint64_t, std::uint64_t> words{{0x120, 0x1000}, {0x140, 0x3000}, {0x1000, 0},      {0x1008, 0x2000},
                                                 {0x1018, 0x8000}, {0x2000, 0},    {0x2008, 0},      {0x2018, 0x8100},
                                                 {0x3000, 0},      {0x3008, 0},    {0x3018, 0x8200}};
    const std::map<std::uint64_t, std::string> names{{0x8000, "Dinolfos_CoopAttackCooldown"}, {0x8100, "JumpAttackInterval"},
                                                     {0x8200, "Other"}};
    const auto read = [&](std::uint64_t at, void* out, std::size_t size) {
        if (size == 1) {
            const auto name = std::prev(names.upper_bound(at));
            *static_cast<unsigned char*>(out) = static_cast<unsigned char>(name->second.c_str()[at - name->first]);
            return true;
        }
        const auto word = words.find(at);
        if (word == words.end()) return false;
        *static_cast<std::uint64_t*>(out) = word->second;
        return true;
    };
    CHECK(FindCounter(0x100, "Dinolfos_CoopAttackCooldown", read) == 0x1000);
    CHECK(FindCounter(0x100, "JumpAttackInterval", read) == 0x2000);
    CHECK(FindCounter(0x100, "Other", read) == 0x3000);
    CHECK(FindCounter(0x100, "Jump", read) == 0);
}
