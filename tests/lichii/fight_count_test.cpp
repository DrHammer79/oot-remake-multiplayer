// SPDX-License-Identifier: GPL-3.0-or-later
// Tests for the fight's player count (lichii/hook/coop_fight_count.h).
#include <doctest/doctest.h>

#include <cstdint>
#include <optional>

#include "coop/protocol/messages.hpp"
#include "coop_fight_count.h"

using CoopFightCount::Counter;
using CoopFightCount::Input;
using CoopFightCount::Other;
using CoopFightCount::Writer;

namespace {

constexpr std::uint64_t kS = 1'000'000;

Other Near(std::uint8_t number, float x) {
    Other o;
    o.number = number;
    o.up = true;
    o.at = coop::protocol::Vec3{x, 0.0f, 0.0f};
    return o;
}

// Our Link up, one fight at the origin, player 2 beside it.
Input Two(std::uint64_t now_us = 10 * kS) {
    Input in;
    in.now_us = now_us;
    in.self_up = true;
    in.fights = {coop::protocol::Vec3{0.0f, 0.0f, 0.0f}};
    in.others = {Near(2, 5.0f)};
    return in;
}

}  // namespace

TEST_CASE("fight count: a player beside the enemy we fight counts, each condition alone brings it back to 1") {
    CHECK(Counter{}.Count(Two()) == 2);

    Counter c;
    const auto back = [&c](const Input& in) {
        REQUIRE(c.Count(Two()) == 2);
        return c.Count(in);  // at once: the 3 s keep is for the other player only
    };
    Input in = Two();
    in.others.clear();  // alone in the session
    CHECK(back(in) == 1);
    in = Two();
    in.multiplayer = false;
    CHECK(back(in) == 1);
    in = Two();
    in.self_up = false;  // our death or down
    CHECK(back(in) == 1);
    in = Two();
    in.fights.clear();
    CHECK(back(in) == 1);
    CHECK(Counter{}.Count(Input{}) == 1);
}

TEST_CASE("fight count: only players up in our scene and within 40 m of one of the enemies") {
    Input in = Two();
    in.others = {Near(2, 40.0f), Near(3, 40.5f), Near(4, 5.0f), Near(5, 5.0f)};
    in.others[2].up = false;             // downed, dead or in a load
    in.others[3].at = std::nullopt;      // another scene
    CHECK(Counter{}.Count(in) == 2);
    in.fights.push_back({80.0f, 0.0f, 0.0f});  // player 3 is at the second enemy
    CHECK(Counter{}.Count(in) == 3);
}

TEST_CASE("fight count: in a boss room whose boss is alive its players count, with no fight on yet") {
    Input in = Two();
    in.fights.clear();
    in.in_boss_room = true;
    CHECK(Counter{}.Count(in) == 1);  // player 2 is at the door
    in.others[0].in_boss_room = true;
    CHECK(Counter{}.Count(in) == 2);
    in.in_boss_room = false;  // we are not in it
    CHECK(Counter{}.Count(in) == 1);
}

TEST_CASE("fight count: a player who stops counting is kept 3 s, also one who left the session") {
    Counter c;
    REQUIRE(c.Count(Two(10 * kS)) == 2);
    Input off = Two(12 * kS);
    off.others[0].at = coop::protocol::Vec3{60.0f, 0.0f, 0.0f};
    CHECK(c.Count(off) == 2);
    off.now_us = 13 * kS;
    CHECK(c.Count(off) == 1);

    REQUIRE(c.Count(Two(20 * kS)) == 2);
    Input left = Two(21 * kS);
    left.others = {Near(3, 200.0f)};
    CHECK(c.Count(left) == 2);
    left.now_us = 23 * kS;
    CHECK(c.Count(left) == 1);

    // Another scene: nobody is kept.
    REQUIRE(c.Count(Two(30 * kS)) == 2);
    c.Reset();
    off.now_us = 30 * kS;
    CHECK(c.Count(off) == 1);
}

TEST_CASE("fight count: never over the session's most players, a bad number never counts") {
    Input in = Two();
    in.others.clear();
    for (int n = 0; n <= 255; ++n) {
        in.others.push_back(Near(static_cast<std::uint8_t>(n), 1.0f));
    }
    CHECK(Counter{}.Count(in) == coop::protocol::kMaxPlayers);
}

TEST_CASE("fight count: the multiplayer switch is on until it is set off") {
    CHECK(CoopFightCount::Multiplayer());
    CoopFightCount::SetMultiplayer(false);
    CHECK_FALSE(CoopFightCount::Multiplayer());
    CoopFightCount::SetMultiplayer(true);
}

TEST_CASE("fight count: a race and a Trial of Courage keep the game's own moves") {
    CHECK(CoopFightCount::GroupFights(false, false));
    CHECK_FALSE(CoopFightCount::GroupFights(true, false));
    CHECK_FALSE(CoopFightCount::GroupFights(false, true));
}

TEST_CASE("fight count: a fight keeps the host's option it began with, a change counts from the next") {
    CoopFightCount::FightOption o;
    CHECK(o.Keep(true, true, false));
    CHECK(o.Keep(false, true, true));         // turned off in the fight
    CHECK(o.Keep(false, false, false));       // our Link down: still that fight
    CHECK_FALSE(o.Keep(false, true, false));  // over
    CHECK_FALSE(o.Keep(true, true, true));    // turned on in the next
    o.Reset();
    CHECK(o.Keep(true, true, true));          // another scene, right into a fight
}

TEST_CASE("fight count: the flag is written only when it differs, never where it does not exist") {
    std::optional<std::int32_t> flag;
    bool busy = false;
    int sets = 0;
    const auto get = [&] { return flag; };
    const auto set = [&](std::int32_t n) {
        ++sets;
        if (!busy) {
            flag = n;
        }
        return !busy;
    };
    Writer w;
    CHECK(w.Write(2, get, set) == Writer::Did::absent);
    CHECK(sets == 0);
    CHECK_FALSE(w.Raised());

    flag = 1;
    CHECK(w.Write(1, get, set) == Writer::Did::nothing);
    CHECK(sets == 0);
    CHECK(w.Write(2, get, set) == Writer::Did::wrote);
    CHECK(flag == 2);
    CHECK(w.Raised());
    CHECK(w.Write(2, get, set) == Writer::Did::nothing);
    CHECK(sets == 1);

    // Not to be read in a load at the session's end: a 1 is still owed.
    flag.reset();
    CHECK(w.Write(1, get, set) == Writer::Did::absent);
    CHECK(w.Raised());
    flag = 2;

    // Busy at the session's end: a 1 is still owed, and tried again.
    busy = true;
    CHECK(w.Write(1, get, set) == Writer::Did::busy);
    CHECK(w.Raised());
    busy = false;
    CHECK(w.Write(1, get, set) == Writer::Did::wrote);
    CHECK_FALSE(w.Raised());
    CHECK(flag == 1);
}
