// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <algorithm>

#include "coop_enhance.h"

using namespace CoopEnhance;
namespace proto = coop::protocol;

TEST_CASE("multiplayer fights: /enhance") {
    CHECK_FALSE(Parse("/enhanced"));
    CHECK_FALSE(Parse("enhance on"));
    CHECK(Parse(" /enhance ") == Command::show);
    CHECK(Parse("/Enhance ON") == Command::on);
    CHECK(Parse("/enhance off") == Command::off);
    CHECK(Parse("/enhance maybe") == Command::bad);
}

TEST_CASE("multiplayer fights: a fight is the original until the answer, then keeps the first one to its end") {
    Fights f;
    const Key boss{Kind::boss_room, 3}, enemy{Kind::enemy, 77};
    CHECK(f.Ask(boss, 1) == Fight{});
    CHECK(f.Ask(boss, 1) == Fight{});
    CHECK(f.Ask(enemy, 40) == Fight{});
    const auto asked = f.TakeOut();
    REQUIRE(asked.size() == 4);   // (once a fight; not open: fixed at once)
    CHECK(asked[1].state == proto::EnhanceState::hurt);
    CHECK(asked[2] == proto::EnhanceFight{Kind::enemy, 77, proto::EnhanceState::start, false, proto::kMaxPlayers});
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, true, 4});
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, false, 2});   // (a second answer changes nothing)
    CHECK(f.Ask(boss, 1) == Fight{true, 4});
    CHECK(f.Ask(enemy, 2) == Fight{});
    f.End(boss);
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, true, 4});   // (late: no such fight)
    CHECK(f.size() == 1);
    CHECK(f.TakeOut() == std::vector{proto::EnhanceFight{Kind::boss_room, 3, proto::EnhanceState::over, false, 0}});
    f.Clear(true);
    CHECK(f.TakeOut().size() == 1);
    f.Ask(boss, 1);
    f.Clear(false);   // (the connection went: nothing to tell)
    CHECK(f.TakeOut().empty());
}

TEST_CASE("multiplayer fights: clearing two fights tells each one over with its own kind and id") {
    Fights f;
    f.Ask({Kind::boss_room, 3}, 2);
    f.Ask({Kind::enemy, 77}, 2);
    f.TakeOut();
    f.Clear(true);
    const auto told = f.TakeOut();
    REQUIRE(told.size() == 2);
    for (const auto& over : {proto::EnhanceFight{Kind::boss_room, 3, proto::EnhanceState::over, false, 0},
                             proto::EnhanceFight{Kind::enemy, 77, proto::EnhanceState::over, false, 0}})
        CHECK(std::count(told.begin(), told.end(), over) == 1);
    CHECK(f.size() == 0);
}

TEST_CASE("multiplayer fights: an open fight tells its first damage once and may turn from off to on") {
    Fights f;
    const Key boss{Kind::boss_room, 3};
    f.Hurt(boss);   // (not asked for)
    f.Ask(boss, 1, true);
    CHECK(f.TakeOut().size() == 1);
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, false, 1});
    CHECK(f.Ask(boss, 1, true) == Fight{false, 1});
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, true, 2});   // the next player is in
    CHECK(f.Ask(boss, 1, true) == Fight{true, 2});
    f.Hurt(boss);
    f.Hurt(boss);
    CHECK(f.TakeOut() == std::vector{proto::EnhanceFight{Kind::boss_room, 3, proto::EnhanceState::hurt, false, 0}});
}

TEST_CASE("multiplayer fights: a lost connection keeps a fight's values and asks for it again") {
    Fights f;
    const Key boss{Kind::boss_room, 3}, enemy{Kind::enemy, 77};
    f.Ask(boss, 1, true);
    f.Ask(enemy, 5, true);
    f.Hurt(boss);
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, true, 4});
    f.TakeOut();
    f.Reconnected();
    CHECK(f.TakeOut() == std::vector{proto::EnhanceFight{Kind::boss_room, 3, proto::EnhanceState::start, true, 4},
                                     proto::EnhanceFight{Kind::boss_room, 3, proto::EnhanceState::hurt, false, 0},
                                     proto::EnhanceFight{Kind::enemy, 77, proto::EnhanceState::start, false, 5}});
    f.Answer({Kind::boss_room, 3, proto::EnhanceState::start, false, 1});   // (on never goes back to off)
    CHECK(f.Ask(boss, 1, true) == Fight{true, 4});
}

TEST_CASE("multiplayer fights: a load ends a hurt fight, so a retry in the same scene asks anew") {
    Fights fights;
    const Key key{Kind::enemy, 7};
    fights.Scene(std::string("Temple"));
    fights.Ask(key, 1, true);
    fights.Hurt(key);
    fights.Scene(std::string("Temple"));
    CHECK(fights.size() == 1);
    fights.TakeOut();

    // A short miss: 29 frames without a scene, then the same name, keep the fight.
    for (int i = 1; i < Fights::kNoSceneFrames; ++i) fights.Scene(std::nullopt);
    fights.Scene(std::string("Temple"));
    CHECK(fights.size() == 1);
    CHECK(fights.TakeOut().empty());

    // Try Again: no scene while it loads. The 30th such frame ends the fight, once.
    for (int i = 0; i < 2 * Fights::kNoSceneFrames; ++i) fights.Scene(std::nullopt);
    const auto ended = fights.TakeOut();
    REQUIRE(ended.size() == 1);
    CHECK(ended[0].state == coop::protocol::EnhanceState::over);

    fights.Scene(std::string("Temple"));
    CHECK_FALSE(fights.Ask(key, 2, true).on);
    const auto again = fights.TakeOut();
    REQUIRE(again.size() == 1);
    CHECK(again[0].state == coop::protocol::EnhanceState::start);
    CHECK(again[0].players == 2);

    // A fight asked in the frame the name comes back is kept.
    for (int i = 0; i < Fights::kNoSceneFrames; ++i) fights.Scene(std::nullopt);
    fights.Ask(key, 2, true);
    fights.Scene(std::string("Temple"));
    CHECK(fights.size() == 1);
}
