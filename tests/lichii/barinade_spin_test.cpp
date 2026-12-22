// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "coop_barinade_spin.h"

using namespace CoopBarinadeSpin;

TEST_CASE("Barinade's jellyfish: dealt round the players in turn, by number") {
    Spin s;
    s.Set({{3, 0.0f, 5.0f, -4.0f}, {1, 10.0f, 0.0f, 0.0f}});
    REQUIRE(s.On());
    const auto first = s.For(0, 0.0f, 0.0f);
    REQUIRE(first);
    CHECK(first->x == doctest::Approx(1.0f));
    CHECK(first->z == doctest::Approx(0.0f));
    CHECK(first->distance == doctest::Approx(10.0f));
    const auto second = s.For(1, 0.0f, 0.0f);
    REQUIRE(second);
    CHECK(second->z == doctest::Approx(-1.0f));
    CHECK(second->y == 0.0f);  // level, whatever the player's height
    CHECK(second->distance == doctest::Approx(4.0f));
    CHECK(s.For(2, 0.0f, 0.0f)->x == doctest::Approx(1.0f));
    CHECK(s.For(1, 0.0f, -8.0f)->z == doctest::Approx(1.0f));  // from where he stands
}

TEST_CASE("Barinade's jellyfish: the game's own aim with one player, none, or one right on him") {
    Spin s;
    CHECK_FALSE(s.For(0, 0.0f, 0.0f));
    s.Set({{1, 10.0f, 0.0f, 0.0f}});
    CHECK_FALSE(s.On());
    CHECK_FALSE(s.For(0, 0.0f, 0.0f));
    s.Set({{1, 10.0f, 0.0f, 0.0f}, {2, 0.0f, 0.0f, 4.0f}});
    CHECK(s.For(0, 0.0f, 0.0f));
    CHECK_FALSE(s.For(-1, 0.0f, 0.0f));
    CHECK_FALSE(s.For(0, 10.0f, 0.0f));
    s.Set({{2, 0.0f, 0.0f, 4.0f}});  // the other went down
    CHECK_FALSE(s.On());
    CHECK_FALSE(s.For(0, 0.0f, 0.0f));
}
