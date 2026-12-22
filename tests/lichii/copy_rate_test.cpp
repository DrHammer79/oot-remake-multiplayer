// SPDX-License-Identifier: GPL-3.0-or-later
// same-feints: an enemy copy's animation runs at its owner's rate in a randomizer seed (coop_copy_rate.h).
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop_copy_rate.h"

namespace {
struct Anim {
    std::string name;
    float frame = 0.0f;
    float rate = 1.0f;
};
struct Sample {
    std::uint64_t time = 0;
    std::optional<Anim> animation;
    std::vector<std::uint8_t> anim_plays;
};
constexpr std::int64_t kRunOn = 150'000;
}  // namespace

TEST_CASE("same feints: a hold begins and ends when its pose is shown, not when its sample arrives") {
    std::vector<Sample> s{{1'000'000, Anim{"Attack", 10.0f, 1.0f}, {3}}, {1'100'000, Anim{"Attack", 13.0f, 0.0f}, {3}}};
    auto at = CoopCopyRate::At(s, 1'050'000, kRunOn);  // the hold is here already, its pose is not
    REQUIRE(at);
    CHECK(at->rate == 1.0f);
    CHECK(at->frame == 10.0f);
    CHECK(at->age_us == 50'000);
    CHECK(at->by_rate);
    at = CoopCopyRate::At(s, 1'500'000, kRunOn);
    REQUIRE(at);
    CHECK(at->rate == 0.0f);
    CHECK(at->frame == 13.0f);
    s.push_back({1'600'000, Anim{"Attack", 13.0f, 1.0f}, {3}});
    CHECK(CoopCopyRate::At(s, 1'590'000, kRunOn)->rate == 0.0f);
    CHECK(CoopCopyRate::At(s, 1'590'000, kRunOn)->age_us == 490'000);  // (known: it held that long)
    CHECK(CoopCopyRate::At(s, 1'610'000, kRunOn)->rate == 1.0f);
    // Another play of the same name, or another animation: never read back into the one before.
    s.push_back({1'700'000, Anim{"Attack", 0.0f, 1.0f}, {4}});
    CHECK(CoopCopyRate::At(s, 1'650'000, kRunOn)->age_us == -50'000);
}

TEST_CASE("same feints: no change of rate keeps the old frame path, a rate that is no number is not used") {
    std::vector<Sample> s{{1'000'000, Anim{"Walk", 1.0f, 1.0f}, {}}, {1'100'000, Anim{"Walk", 4.0f, 1.0f}, {}}};
    REQUIRE(CoopCopyRate::At(s, 1'050'000, kRunOn));
    CHECK_FALSE(CoopCopyRate::At(s, 1'050'000, kRunOn)->by_rate);
    s.back().animation->rate = std::nanf("");
    CHECK_FALSE(CoopCopyRate::At(s, 1'050'000, kRunOn));
    s.back().animation->rate = -50.0f;
    CHECK_FALSE(CoopCopyRate::At(s, 1'050'000, kRunOn));
    CHECK_FALSE(CoopCopyRate::At(std::vector<Sample>{}, 0, kRunOn));
}

TEST_CASE("same feints: the table holds this frame's copies only, and is on in a seed with the wrap") {
    CoopCopyRate::Table t;
    t.Update({{0x1000, 0.0f}, {0x2000, -0.5f}});
    CHECK(t.RateOf(0x1000) == 0.0f);
    CHECK(t.RateOf(0x2000) == -0.5f);
    CHECK_FALSE(t.RateOf(0x3000));
    t.Update({{0x2000, 0.5f}});
    CHECK_FALSE(t.RateOf(0x1000));
    CHECK(t.RateOf(0x2000) == 0.5f);
    t.Clear();
    CHECK_FALSE(t.RateOf(0x2000));

    CoopShopSale::SetPlaysSeed(false);
    t.SetWrapped(true);
    CHECK_FALSE(t.On());
    CoopShopSale::SetPlaysSeed(true);
    CHECK(t.On());
    t.SetWrapped(false);
    CHECK_FALSE(t.On());
    CoopShopSale::SetPlaysSeed(false);
}

TEST_CASE("same feints: the slot's own rate is put back after the advance, once, and not over a new play's") {
    CoopCopyRate::Lent lent;
    CHECK_FALSE(lent.End(0x900));
    REQUIRE(lent.Begin(0x900, 0x50d4, 1.0f, 0.0f));
    CHECK_FALSE(lent.Begin(0x800, 0x60d4, 1.0f, 0.0f));  // an advance inside it
    CHECK_FALSE(lent.End(0x800));
    const auto back = lent.End(0x900);
    REQUIRE(back);
    CHECK(back->at == 0x50d4);
    CHECK(back->own == 1.0f);
    CHECK(back->Over(0.0f));
    CHECK_FALSE(back->Over(1.5f));
    CHECK_FALSE(lent.End(0x900));
    REQUIRE(lent.Begin(0x900, 0x50d4, 1.0f, 0.0f));  // (its end never came: the next call takes over)
    CHECK(lent.Begin(0x900, 0x70d4, 2.0f, 0.5f));
}
