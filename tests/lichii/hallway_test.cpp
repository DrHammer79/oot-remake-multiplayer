// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "coop/host/flag_watcher.hpp"
#include "coop_hallway.h"

namespace {

using CoopHallway::Other;
using CoopHallway::Vec;

constexpr Vec kWestInside{-56.4f, 124.5f, -30.0f};
constexpr Vec kEastInside{56.6f, 124.5f, -30.0f};
constexpr Vec kWestEye{-56.5f, 124.5f, -6.0f};  // in front of the west door, shooting up at its eye
constexpr Vec kEastEye{56.5f, 124.5f, -6.0f};

Other In(std::uint8_t number, const char* name, const Vec& at, bool can_move = true) {
    Other o;
    o.number = number;
    o.name = name;
    o.position = at;
    o.scene = std::string(CoopHallway::kScene);
    o.can_move = can_move;
    return o;
}

} // namespace

TEST_CASE("hallway: the two hallways' boxes, and nothing outside the Forest Temple") {
    CHECK(CoopHallway::HallwayAt("ForestTemple", kWestInside) == 0);
    CHECK(CoopHallway::HallwayAt("ForestTemple", kEastInside) == 1);
    CHECK(CoopHallway::HallwayAt("ForestTemple", Vec{-56.4f, 127.5f, -50.0f}) == 0);  // turned floor, far end
    CHECK_FALSE(CoopHallway::HallwayAt("ForestTemple", kWestEye));                    // before its door
    CHECK_FALSE(CoopHallway::HallwayAt("ForestTemple", Vec{-56.4f, 124.5f, -60.0f}));  // the room beyond
    CHECK_FALSE(CoopHallway::HallwayAt("ForestTemple", Vec{0.0f, 124.5f, -30.0f}));    // the main hall
    CHECK_FALSE(CoopHallway::HallwayAt("WaterTemple", kWestInside));
    CHECK(CoopHallway::HallwayOfShooter(kWestEye) == 0);
    CHECK(CoopHallway::HallwayOfShooter(kEastEye) == 1);
    CHECK(CoopHallway::IsTurn("ForestTemple_Room11_RoomSpin"));  // what the eye asks
    CHECK(CoopHallway::IsTurn("ForestTemple_Room22_RoomSpin"));
    CHECK(CoopHallway::IsTurn("Dm_ForestTemple_0005"));
    CHECK(CoopHallway::IsTurn("Dm_ForestTemple_0007"));
    CHECK_FALSE(CoopHallway::IsTurn("Dm_ForestTemple_0010"));
}

TEST_CASE("hallway: a turn is refused while a player who can move is in that hallway") {
    const std::vector<Other> saria{In(2, "Saria", kWestInside)};
    auto v = CoopHallway::Decide("ForestTemple_Room11_RoomSpin", "ForestTemple", kWestEye, saria);
    CHECK(v.refuse);
    CHECK(v.hallway == 0);
    REQUIRE(v.who.size() == 1);
    CHECK(v.who[0] == "Saria");
    CHECK(CoopHallway::OurLine(v) == "The west hallway can't turn: Saria is in it.");
    CHECK(CoopHallway::TheirLine(v) == "Saria, step out of the west hallway: I want to turn it.");

    // The other hallway's eye: Saria is not in that one.
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0007", "ForestTemple", kEastEye, saria).refuse);
    // Nobody inside: turns.
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0005", "ForestTemple", kWestEye,
                                    std::vector<Other>{In(2, "Saria", kWestEye)})
                    .refuse);
    // Not a turn, or not the Forest Temple: never refused.
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0010", "ForestTemple", kWestEye, saria).refuse);
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0005", "WaterTemple", kWestEye, saria).refuse);
}

TEST_CASE("hallway: a player who cannot move never blocks it, two inside are both named") {
    // Down, spectating or away (paused, in a menu, loading...): the turn goes on.
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0005", "ForestTemple", kWestEye,
                                    std::vector<Other>{In(2, "Saria", kWestInside, false)})
                    .refuse);
    // Another scene's player with the same coordinates: not in this hallway.
    Other far = In(3, "Mido", kWestInside);
    far.scene = "KokiriForest";
    CHECK_FALSE(CoopHallway::Decide("Dm_ForestTemple_0005", "ForestTemple", kWestEye, std::vector<Other>{far}).refuse);
    // Two inside, by number; one with no name yet.
    const auto v = CoopHallway::Decide("Dm_ForestTemple_0005", "ForestTemple", kWestEye,
                                       std::vector<Other>{In(4, "", kWestInside), In(2, "Saria", kWestInside)});
    REQUIRE(v.refuse);
    CHECK(CoopHallway::OurLine(v) == "The west hallway can't turn: Saria and player 4 are in it.");
}

TEST_CASE("hallway: the lines are said once every 4 s per hallway") {
    CoopHallway::Lines lines;
    const auto v = CoopHallway::Decide("Dm_ForestTemple_0005", "ForestTemple", kWestEye,
                                       std::vector<Other>{In(2, "Saria", kWestInside)});
    lines.Refused(v, 1'000'000);
    lines.Refused(v, 2'000'000);  // shot again at once: not said again
    CHECK(lines.TakeOurs().size() == 1);
    CHECK(lines.TakeChats().size() == 1);
    lines.Refused(v, 5'100'000);
    CHECK(lines.TakeOurs().size() == 1);
    CoopHallway::Verdict open;  // no refusal: nothing said
    lines.Refused(open, 20'000'000);
    CHECK(lines.TakeOurs().empty());
}

TEST_CASE("hallway: another player's turn waits only under our Link or in our event (A368)") {
    using CoopHallway::Here;
    const auto flag = [](const char* n) {
        return CoopHallway::HallwayOfFlag(
            coop::host::flag_hash(std::string("ForestTemple_SageOfForest_TwistedCorridor_") + n));
    };
    // The room graphs: the west corridor (actor A_01) reads flag A_02, the east one (actor A_02) flag A_01.
    CHECK(flag("A_02") == 0);
    CHECK(flag("A_03") == 0);
    CHECK(flag("A_04") == 0);
    CHECK(flag("A_01") == 1);
    CHECK(CoopHallway::HallwayOfFlag(CoopHallway::kTurnFlags[0]) == 0);
    CHECK(CoopHallway::HallwayOfFlag(CoopHallway::kTurnFlags[1]) == 1);
    for (const char* own : {"ForestTemple_TwistCorridor_IsReverse", "ForestTemple_TwistCorridor01_IsConstraint",
                            "ForestTemple_TwistCorridor02_IsConstraint"}) {
        CHECK_FALSE(CoopHallway::HallwayOfFlag(coop::host::flag_hash(own)).has_value());
    }
    CHECK_FALSE(CoopHallway::TurnWaits(0, Here{"ForestTemple", kWestEye, false}));  // beside the shooter: at once
    CHECK(CoopHallway::TurnWaits(0, Here{"ForestTemple", kWestInside, false}));     // never round our Link
    CHECK_FALSE(CoopHallway::TurnWaits(1, Here{"ForestTemple", kWestInside, false}));  // the other hallway may turn
    CHECK(CoopHallway::TurnWaits(1, Here{"ForestTemple", kEastInside, false}));
    CHECK(CoopHallway::TurnWaits(0, Here{"ForestTemple", std::nullopt, false}));  // our place not read
    CHECK(CoopHallway::TurnWaits(0, Here{"ForestTemple", kWestEye, true}));
    CHECK_FALSE(CoopHallway::TurnWaits(0, Here{"KokiriForest", kWestInside, false}));
}

TEST_CASE("hallway: each game says once whose turn it was, and nothing for a load") {
    using CoopHallway::Here;
    CoopHallway::TurnWatch watch;
    const Here out{"ForestTemple", kWestEye, false};
    CHECK(watch.Frame(out, {true, false}).empty());  // what the room loaded with
    const auto theirs = watch.Frame(out, {false, false});
    REQUIRE(theirs.size() == 1);
    CHECK(theirs[0] == "the west hallway's turn taken over from another player (turn flag now 0)");
    CHECK(watch.Frame(out, {false, false}).empty());
    const auto ours = watch.Frame(Here{"ForestTemple", kEastEye, true}, {false, true});
    REQUIRE(ours.size() == 1);
    CHECK(ours[0] == "our turn of the east hallway (turn flag now 1): the others take it over");
    CHECK(watch.Frame(Here{"ForestTemple", std::nullopt, false}, {false, false}).empty());  // a load
    CHECK(watch.Frame(out, {true, false}).empty());
}

TEST_CASE("hallway: our eye's answer to another player's turn is not run, a real hit later is (A368)") {
    using CoopHallway::Follow;
    CHECK(CoopHallway::HallwayOfTurn("ForestTemple_Room11_RoomSpin") == 0);
    CHECK(CoopHallway::HallwayOfTurn("Dm_ForestTemple_0005") == 0);
    CHECK(CoopHallway::HallwayOfTurn("ForestTemple_Room22_RoomSpin") == 1);
    CHECK(CoopHallway::HallwayOfTurn("Dm_ForestTemple_0007") == 1);
    CHECK_FALSE(CoopHallway::HallwayOfTurn("Dm_ForestTemple_0010").has_value());
    for (const int side : {0, 1}) {
        CAPTURE(side);
        Follow follow;
        const auto run = [&follow](std::uint64_t frames) {
            std::vector<std::string> said;
            for (std::uint64_t f = 0; f < frames; ++f) {
                for (auto& line : follow.Frame(true)) said.push_back(std::move(line));
            }
            return said;
        };
        CHECK_FALSE(follow.Refuses(side));  // solo, or our own shot: never refused
        // Run NEXT2-279: the flag lands, and the eye asks the turn from the next frames on, for 2.5 s.
        follow.Written(side);
        CHECK_FALSE(follow.Refuses(1 - side));  // the other hallway's eye is a real hit
        for (int f = 0; f < 150; ++f) {
            CHECK(run(1).empty());
            CHECK(follow.Refuses(side));
        }
        const auto said = run(Follow::kQuiet + 1);
        REQUIRE(said.size() == 1);
        CHECK(said[0] == std::string("our ") + (side == 0 ? "west" : "east") +
                             " eye asked the turn after another player's (150 asks): not run");
        CHECK_FALSE(follow.Refuses(side));  // our arrow: turns
        // A write our eye never answers (it had that state already) does not swallow a later arrow.
        follow.Written(side);
        CHECK(run(Follow::kFirstAsk + 1).empty());
        CHECK_FALSE(follow.Refuses(side));
        // Asks that never stop: the window still ends.
        follow.Written(side);
        for (std::uint64_t f = 0; f < Follow::kLongest; ++f) {
            CHECK(run(1).empty());
            CHECK(follow.Refuses(side));
        }
        run(1);
        CHECK_FALSE(follow.Refuses(side));
        // Turned again by the other player meanwhile: a new window.
        follow.Written(side);
        run(100);
        follow.Written(side);
        run(Follow::kFirstAsk);
        CHECK(follow.Refuses(side));
        run(Follow::kLongest);
        // Written while our pause menu has the world standing: the eye asks only after the menu shuts.
        follow.Written(side);
        for (int f = 0; f < 1000; ++f) {
            CHECK(follow.Frame(false).empty());
        }
        run(3);
        CHECK(follow.Refuses(side));
        run(Follow::kLongest);
        // A write our game does not take, tried again each frame: no window, so our arrow turns.
        for (int f = 0; f < 10; ++f) {
            follow.Written(side);
            follow.NotTaken(side);
            run(1);
        }
        CHECK_FALSE(follow.Refuses(side));
    }
}
