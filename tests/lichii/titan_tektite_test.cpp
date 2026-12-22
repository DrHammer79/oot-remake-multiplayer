// Titan Tektite's growth, size and damage (lichii/hook/coop_titan_tektite.h).
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "coop_titan_tektite.h"

namespace tt = CoopTitanTektite;

namespace {
constexpr std::uint64_t kActor = 0x9000;
tt::Tektite One(std::int32_t life, std::int32_t most, bool ours = true, float nearest = 5.0f, bool on = true) {
    return {7, kActor, life, most, nearest, ours, on};
}
}  // namespace

TEST_CASE("titan tektite: only the placed ones, sizes by life") {
    CHECK(tt::Takes("Enemy_Tektite_Red", tt::kPlaced[0]));
    CHECK_FALSE(tt::Takes("Enemy_Tektite_Red", 1));
    CHECK_FALSE(tt::Takes("Enemy_C_TitanTektite", tt::kPlaced[0]));  // a seed's own
    CHECK(tt::TierOf(1) == 0);
    CHECK(tt::TierOf(10) == 0);
    CHECK(tt::TierOf(11) == 1);
    CHECK(tt::TierOf(40) == 3);
    CHECK(tt::TierOf(50) == 4);
}

TEST_CASE("titan tektite: grows only near a player, one step per wait, never past its most") {
    tt::Table t;
    CHECK(t.Walk({One(4, 4, true, 5.0f, false)}, 1000).empty());  // the option off, solo: the game's own
    CHECK(t.Walk({One(4, 4, true, 21.0f)}, 1000).empty());
    auto out = t.Walk({One(4, 4)}, 1000);
    REQUIRE(out.size() == 1);
    CHECK(out[0].most == 50);
    CHECK(out[0].life == 10);
    CHECK(t.Walk({One(10, 50)}, 1000 + tt::kGrowMs - 1).empty());
    out = t.Walk({One(10, 50)}, 1000 + tt::kGrowMs);
    REQUIRE(out.size() == 1);
    CHECK(out[0].most == 0);
    CHECK(out[0].life == 20);
    CHECK(t.Walk({One(20, 50)}, 1001 + tt::kGrowMs).empty());
    out = t.Walk({One(45, 50)}, 1000 + 2 * tt::kGrowMs);
    REQUIRE(out.size() == 1);
    CHECK(out[0].life == 50);
    CHECK(t.DamagePct(kActor) == 200);
    CHECK(t.Walk({One(50, 50)}, 1000 + 3 * tt::kGrowMs).empty());
}

TEST_CASE("titan tektite: a most life its game puts back is asked three times, then left") {
    tt::Table t;
    int asked = 0;
    for (std::uint64_t ms = 1000; ms < 9000; ms += 100) {
        asked += static_cast<int>(t.Walk({One(4, 4)}, ms).size());
    }
    CHECK(asked == tt::kMostTries);
}

TEST_CASE("titan tektite: a copy is sized and hits by its life but never grows, a hand-over waits a whole time") {
    tt::Table t;
    CHECK(t.Walk({One(4, 4, false)}, 1000).empty());
    CHECK(t.DamagePct(kActor) == 100);
    CHECK(t.Walk({One(25, 50, false)}, 90000).empty());
    CHECK(t.DamagePct(kActor) == 150);
    CHECK(t.Walk({One(25, 50)}, 91000).empty());  // ours now: not a second growth beside its old owner's
    CHECK(t.Walk({One(25, 50)}, 91000 + tt::kGrowMs - 1).empty());
    CHECK(t.Walk({One(25, 50)}, 91000 + tt::kGrowMs).size() == 1);
    t.Walk({}, 200000);
    CHECK(t.DamagePct(kActor) == 100);
}
