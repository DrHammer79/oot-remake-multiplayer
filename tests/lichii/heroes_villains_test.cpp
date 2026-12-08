// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <limits>

#include "coop_heroes_villains.h"

namespace hv = CoopHeroesVillains;

TEST_CASE("heroes villains: touch reach is the kind's radius plus half a metre, height within 2 m") {
    const hv::Place enemy{10.0f, 0.0f, 10.0f};
    CHECK(hv::Touching({12.7f, 0.0f, 10.0f}, enemy, 2.3f));    // 2.7 m flat: in (2.3 + 0.5)
    CHECK_FALSE(hv::Touching({12.9f, 0.0f, 10.0f}, enemy, 2.3f));
    CHECK(hv::Touching({10.0f, 1.9f, 10.4f}, enemy, 0.0f));    // no radius: 0.5 m
    CHECK_FALSE(hv::Touching({10.0f, 2.1f, 10.0f}, enemy, 2.3f));  // too high
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(hv::Touching({nan, 0.0f, 10.0f}, enemy, 2.3f));
}

TEST_CASE("heroes villains: the leash is 20 m from the take place") {
    CHECK_FALSE(hv::OverLeash({0, 0, 0}, {19.9f, 0, 0}));
    CHECK(hv::OverLeash({0, 0, 0}, {12.0f, 0, 16.1f}));
    CHECK(hv::OverLeash({0, 0, 0}, {std::numeric_limits<float>::infinity(), 0, 0}));
}

TEST_CASE("heroes villains: the touch fires once after 0.2 s on the same enemy") {
    hv::TouchHold t;
    CHECK_FALSE(t.Step(7u, 1000));
    CHECK_FALSE(t.Step(7u, 1199));
    CHECK(t.Step(7u, 1200) == 7u);
    CHECK_FALSE(t.Step(7u, 1500));      // held on: not again
    CHECK_FALSE(t.Step(9u, 1600));      // another enemy starts again
    CHECK_FALSE(t.Step(std::nullopt, 1700));
    CHECK_FALSE(t.Step(9u, 1800));
    CHECK(t.Step(9u, 2000) == 9u);
}
