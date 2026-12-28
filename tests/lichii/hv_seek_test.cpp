// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "coop_hv_seek.h"

namespace proto = coop::protocol;

TEST_CASE("hv seek: the rule runs only in a round, and hides Villains from Heroes alone") {
    proto::HvSettings s;
    s.on = s.rounds = s.seek = true;
    CHECK(CoopHvSeek::Active(s, true));
    CHECK_FALSE(CoopHvSeek::Active(s, false));
    s.seek = false;
    CHECK_FALSE(CoopHvSeek::Active(s, true));
    CHECK(CoopHvSeek::Hides(true, proto::HvSide::hero, proto::HvSide::villain));
    CHECK_FALSE(CoopHvSeek::Hides(true, proto::HvSide::villain, proto::HvSide::villain));
    CHECK_FALSE(CoopHvSeek::Hides(true, proto::HvSide::hero, proto::HvSide::hero));
    CHECK_FALSE(CoopHvSeek::Hides(false, proto::HvSide::hero, proto::HvSide::villain));
}

TEST_CASE("hv seek: the Lens looks once, for two seconds") {
    CoopHvSeek::LensOnce lens;
    CHECK_FALSE(lens.Allow(false, 0));
    CHECK(lens.Allow(true, 1000));
    CHECK(lens.Allow(true, 2999));
    CHECK_FALSE(lens.Allow(true, 3000));
    CHECK_FALSE(lens.Allow(true, 9000));
    lens.Reset();
    CHECK(lens.Allow(true, 10000));
    CHECK_FALSE(lens.Allow(false, 10500));  // put away early: spent
    CHECK_FALSE(lens.Allow(true, 10600));
}

TEST_CASE("hv seek: a Hero's hit on a real enemy of a kind that can be a disguise costs once a swing") {
    CoopHvSeek::Mistake m;
    CHECK_FALSE(m.Costs(false, proto::HvSide::hero, "Enemy_Moblin", 0));
    CHECK_FALSE(m.Costs(true, proto::HvSide::villain, "Enemy_Moblin", 0));
    CHECK_FALSE(m.Costs(true, proto::HvSide::hero, "Enemy_Gohma", 0));
    CHECK(m.Costs(true, proto::HvSide::hero, "Enemy_Moblin", 5000));
    CHECK_FALSE(m.Costs(true, proto::HvSide::hero, "Enemy_Stalfos", 5500));
    CHECK(m.Costs(true, proto::HvSide::hero, "Enemy_Stalfos", 6000));
    m.Spare(10000);  // a find: the enemy let go stands under the same swing
    CHECK_FALSE(m.Costs(true, proto::HvSide::hero, "Enemy_Stalfos", 11999));
    CHECK(m.Costs(true, proto::HvSide::hero, "Enemy_Stalfos", 12000));
}

TEST_CASE("hv seek: a Hero gets no heart gauge for an enemy a Villain could be hiding as") {
    // NEXT2-415: the gauge is already off for a disguise (a player's copy), so a real one showing it gave the hider away.
    CHECK(CoopHvSeek::HidesGauge(true, "Enemy_Dekubaba"));
    CHECK(CoopHvSeek::HidesGauge(true, "CoopForm_Dekubaba"));
    CHECK(CoopHvSeek::HidesGauge(true, "CoopFormFoe_Dekubaba"));
    CHECK_FALSE(CoopHvSeek::HidesGauge(true, "Enemy_Gohma"));
    CHECK_FALSE(CoopHvSeek::HidesGauge(false, "Enemy_Dekubaba"));
}
