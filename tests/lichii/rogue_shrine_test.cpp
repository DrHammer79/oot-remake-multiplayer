// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage, the arena shrines' rules (coop_rogue_shrine.h; design-trial-arena-shrines-0153).
#include <doctest/doctest.h>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <vector>

#include "coop_rogue_shrine.h"
#include "coop_rogue_wire.h"

namespace {
namespace sh = CoopRogueShrine;
using sh::Boon;
using sh::Marker;
using sh::Point;

Marker M(float x, float z, float y = 0.0f) {
    Marker m{};
    m.at = {x, y, z};
    return m;
}
const std::vector<Marker> kRoom{M(0, 0), M(10, 0), M(18, 0)};

// One shrine in a room, its place the far end from a player at the middle's left.
sh::Shrines One(unsigned wave = 3, std::uint64_t seed = 7) {
    sh::Shrines s;
    const std::vector<Point> players{{0, 0, 0}};
    CHECK(s.Up(seed, wave, 1, {.floor = kRoom, .players = players}) == 1);
    return s;
}
void Inside(sh::Shrines& s, std::size_t n) {
    s.Count(std::vector<Point>(n, s.Standing().front().at));
}
}  // namespace

TEST_CASE("rogue shrine: waves 3, 6, 9, never a boss wave, how many") {
    std::vector<unsigned> waves;
    for (unsigned w = 0; w <= 33; ++w) {
        if (sh::ShrineWave(w)) waves.push_back(w);
    }
    CHECK(waves == std::vector<unsigned>{3, 6, 9, 12, 15, 18, 21, 24, 27, 33});
    CHECK(sh::HowMany(false, 8) == 1);
    CHECK(sh::HowMany(true, 1) == 1);
    CHECK(sh::HowMany(true, 2) == 1);
    CHECK(sh::HowMany(true, 3) == 2);
    CHECK(sh::HowMany(true, 5) == 3);
    std::set<unsigned> serials;
    for (unsigned w = 3; w <= 150; w += 3) {
        for (unsigned i = 0; i < 3; ++i) serials.insert(sh::SerialOf(w, i));
    }
    CHECK(serials.size() == 150);
    CHECK(serials.count(0) == 0);
}

TEST_CASE("rogue shrine: the place is the farthest from everyone, by the arena's rules") {
    const std::vector<Point> left{{0, 0, 0}};
    const std::vector<Point> both{{0, 0, 0}, {18, 0, 0}};
    CHECK((*sh::PickPlace({.floor = kRoom, .players = left}, {}))[0] == 18.0f);
    CHECK((*sh::PickPlace({.floor = kRoom, .players = both}, {}))[0] == 10.0f);
    const std::vector<Point> close{{5, 0, 0}, {14, 0, 0}};
    CHECK_FALSE(sh::PickPlace({.floor = kRoom, .players = close}, {}));   // (all within 6 m)
    CHECK((*sh::PickPlace({.floor = kRoom, .players = left, .free = [](const Point& p) { return p[0] < 15.0f; }},
                          {}))[0] == 10.0f);
    // A circle: 25 m from everyone, 8 m inside the edge, 20 m from another shrine.
    const std::vector<Marker> field{M(100, 0), M(155, 0), M(145, 0), M(70, 0), M(58, 0)};
    const std::vector<Point> middle{{100, 0, 0}};
    const sh::Ground at{.floor = field, .players = middle, .centre_x = 100, .centre_z = 0, .r_m = 60};
    const auto first = sh::PickPlace(at, {});
    REQUIRE(first);
    CHECK((*first)[0] == 145.0f);
    sh::Shrine s;
    s.at = *first;
    CHECK((*sh::PickPlace(at, std::vector<sh::Shrine>{s}))[0] == 58.0f);
    CHECK_FALSE(sh::PickPlace({}, {}));
}

TEST_CASE("rogue shrine: a set has different boons, the same in every game with the seed") {
    std::vector<Marker> field;
    for (int x = 50; x <= 150; x += 10) field.push_back(M(static_cast<float>(x), 0));
    const std::vector<Point> players{{100, 0, 45}};
    const sh::Ground at{.floor = field, .players = players, .centre_x = 100, .centre_z = 0, .r_m = 60};
    for (std::uint64_t seed = 1; seed < 40; ++seed) {
        sh::Shrines a, b;
        REQUIRE(a.Up(seed, 3, 5, at) == 3);
        b.Up(seed, 3, 5, at);
        std::set<Boon> boons;
        for (std::size_t i = 0; i < 3; ++i) {
            boons.insert(a.Standing()[i].boon);
            CHECK(a.Standing()[i].boon == b.Standing()[i].boon);
        }
        CHECK(boons.size() == 3);
        CHECK(boons.count(Boon::stride) == 0);   // (out of this version)
    }
}

TEST_CASE("rogue shrine: 8 seconds alone, faster together, never past 2.5 times") {
    CHECK(sh::RateOf(0) == 0);
    CHECK(sh::RateOf(1) == 1000);
    CHECK(sh::RateOf(2) == 1500);
    CHECK(sh::RateOf(4) == 2500);
    CHECK(sh::RateOf(8) == 2500);
    sh::Shrines s = One();
    const Boon boon = s.Standing().front().boon;
    Inside(s, 1);
    s.Step(1000, true);
    for (std::uint32_t t = 1100; t < 9000; t += 100) CHECK(s.Step(t, true).empty());
    CHECK(sh::PercentOf(s.Standing().front()) == 98);
    const auto done = s.Step(9000, true);
    REQUIRE(done.size() == 1);
    CHECK(done[0].shrine.boon == boon);
    CHECK(done[0].players == 1);
    CHECK(done[0].level == 1);
    CHECK(s.Standing().empty());
    CHECK(s.Total() == 1);
    CHECK(s.Step(20000, true).empty());   // (once)
}

TEST_CASE("rogue shrine: inside is 3.5 m flat and 3 m up or down") {
    sh::Shrines s = One();
    const Point at = s.Standing().front().at;
    s.Count(std::vector<Point>{{at[0] + 3.4f, at[1], at[2]}, {at[0] + 3.6f, at[1], at[2]},
                               {at[0], at[1] + 2.9f, at[2]}, {at[0], at[1] + 3.1f, at[2]}});
    CHECK(s.Standing().front().inside == 2);
}

TEST_CASE("rogue shrine: left alone it holds 3 seconds, then falls, a standing clock moves nothing") {
    sh::Shrines s = One();
    Inside(s, 1);
    s.Step(0, true);
    for (std::uint32_t t = 100; t <= 4000; t += 100) s.Step(t, true);
    CHECK(s.Standing().front().charge_ms == 4000);
    s.Step(4000, true);   // (a pick's pause: the run's clock stands)
    CHECK(s.Standing().front().charge_ms == 4000);
    s.Count({});
    for (std::uint32_t t = 4100; t <= 7000; t += 100) s.Step(t, true);
    CHECK(s.Standing().front().charge_ms == 4000);
    for (std::uint32_t t = 7100; t <= 8000; t += 100) s.Step(t, true);
    CHECK(s.Standing().front().charge_ms == 3000);
    s.Step(7000, true);   // (a mirror's clock put back)
    CHECK(s.Standing().front().charge_ms == 3000);
    Inside(s, 1);
    s.Step(8000, true);
    s.Count({});
    s.Step(9000, true);
    CHECK(s.Standing().front().charge_ms == 4000);   // (the hold is new)
    for (std::uint32_t t = 10000; t <= 30000; t += 1000) s.Step(t, true);
    CHECK(s.Standing().front().charge_ms == 0);
}

TEST_CASE("rogue shrine: every boon stops at its cap, then none comes up") {
    sh::Shrines s;
    const std::vector<Point> players{{0, 0, 0}};
    std::uint32_t clock = 0;
    unsigned wave = 0, sets = 0;
    s.Step(clock, true);
    while (s.Up(99, wave += 3, 1, {.floor = kRoom, .players = players}) == 1 && sets < 100) {
        ++sets;
        Inside(s, 1);
        while (!s.Standing().empty()) s.Step(clock += 1000, true);
    }
    CHECK(sets == 18);
    CHECK(s.Given() == sh::Levels{5, 5, 5, 0, 3});
    const auto b = sh::BonusOf(s.Given());
    CHECK(b.might_pct == 130);
    CHECK(b.fortitude_pct == 75);
    CHECK(b.haste_permille == 800);
    CHECK(b.stride_pct == 100);
    CHECK(b.vessel_quarters == 12);
    // More than the caps from a newer game, and its stride: ours stop at what this version knows.
    CHECK(sh::BonusOf({9, 9, 9, 9, 9}).might_pct == 130);
    CHECK(sh::BonusOf({9, 9, 9, 9, 9}).stride_pct == 100);
    CHECK(sh::BonusOf({}).might_pct == 100);
}

TEST_CASE("rogue shrine: the wire, there and back") {
    CHECK(sh::Shrines{}.Pack().empty());   // (nothing said before the first shrine)
    sh::Shrines s = One();
    Inside(s, 2);
    s.Step(0, true);
    s.Step(1000, true);
    const auto body = s.Pack();
    CHECK(body.size() == sh::kLeastBody + sh::kShrineBytes);
    CHECK(sh::kLeastBody + sh::kMost * sh::kShrineBytes == 36);
    CHECK(sh::kLeastBody + sh::kMost * sh::kShrineBytes <= CoopRogueWire::kMostBody);
    sh::Shrines r;
    CHECK(r.Take(body).empty());
    REQUIRE(r.Standing().size() == 1);
    const sh::Shrine& a = s.Standing().front();
    const sh::Shrine& b = r.Standing().front();
    CHECK(b.serial == a.serial);
    CHECK(b.boon == a.boon);
    CHECK(b.inside == 2);
    CHECK(b.at[0] == doctest::Approx(a.at[0]));
    CHECK(b.charge_ms <= a.charge_ms);
    CHECK(a.charge_ms - b.charge_ms <= sh::kFullMs / 16);
    CHECK(r.Pack() == body);   // (a new owner says the same)
    // Below sea level, and too short a body changes nothing.
    sh::Shrines low;
    const std::vector<Marker> cellar{M(-120.5f, 33.3f, -42.7f)};
    low.Up(1, 3, 1, {.floor = cellar});
    sh::Shrines r2;
    r2.Take(low.Pack());
    REQUIRE(r2.Standing().size() == 1);
    CHECK(r2.Standing()[0].at[0] == doctest::Approx(-120.5f));
    CHECK(r2.Standing()[0].at[1] == doctest::Approx(-42.7f));
    CHECK(r2.Take(std::vector<std::uint8_t>{1, 2, 3}).empty());
    CHECK(r2.Standing().size() == 1);
}

TEST_CASE("rogue shrine: a value sent only as its charge crosses a step") {
    sh::Shrines s = One();
    Inside(s, 1);
    s.Step(0, true);
    std::set<unsigned> charges;   // (the only byte that moves: the rest is the same shrine)
    for (std::uint32_t t = 16; t < 8000; t += 16) {
        s.Step(t, true);
        const std::vector<std::uint8_t> body = s.Pack();
        REQUIRE(body.size() == sh::kLeastBody + sh::kShrineBytes);
        charges.insert(body[sh::kLeastBody + 3]);
    }
    CHECK(charges.size() == 16);
}

TEST_CASE("rogue shrine: a reader runs the charge on, never ends it, the owner's word does") {
    sh::Shrines s = One();
    Inside(s, 1);
    s.Step(0, true);
    s.Step(1000, true);
    sh::Shrines r;
    r.Take(s.Pack());
    r.Step(1000, false);
    for (std::uint32_t t = 2000; t <= 20000; t += 1000) CHECK(r.Step(t, false).empty());
    REQUIRE(r.Standing().size() == 1);
    CHECK(sh::PercentOf(r.Standing().front()) == 99);
    for (std::uint32_t t = 2000; t <= 8000; t += 1000) s.Step(t, true);
    CHECK(s.Total() == 1);
    const auto grew = r.Take(s.Pack());
    REQUIRE(grew.size() == 1);
    CHECK(grew[0].level == 1);
    CHECK(grew[0].players == 1);
    CHECK(r.Standing().empty());
    CHECK(r.Given() == s.Given());
    CHECK(r.Take(s.Pack()).empty());
    // A joiner has the blessing from the first value, with no news of it.
    sh::Shrines late;
    CHECK(late.Take(s.Pack()).empty());
    CHECK(late.Total() == 1);
}

TEST_CASE("rogue shrine: a new owner goes on from the charge it heard") {
    sh::Shrines s = One();
    Inside(s, 1);
    s.Step(0, true);
    for (std::uint32_t t = 1000; t <= 4000; t += 1000) s.Step(t, true);
    sh::Shrines n;
    n.Take(s.Pack());
    n.Step(4000, false);
    Inside(n, 1);
    std::uint32_t t = 4000;
    while (n.Step(t += 100, true).empty() && t < 20000) {}
    CHECK(t <= 8600);
    CHECK(t >= 8000);
    CHECK(n.Total() == 1);
}

TEST_CASE("rogue shrine: a falling charge does not hold again at each value a reader hears") {
    sh::Shrines s = One();
    Inside(s, 1);
    std::uint32_t t = 0;
    s.Step(t, true);
    while (t < 6000) s.Step(t += 100, true);
    s.Count({});
    sh::Shrines r;
    r.Take(s.Pack());
    r.Step(t, false);
    while (t < 12000) {
        s.Step(t += 100, true);
        r.Step(t, false);
        if (t % 1000 == 0) r.Take(s.Pack());
        const auto a = static_cast<std::int64_t>(s.Standing().front().charge_ms);
        const auto b = static_cast<std::int64_t>(r.Standing().front().charge_ms);
        CHECK(std::abs(a - b) <= 1500);
    }
}

TEST_CASE("rogue shrine: a newer game's kind is left out, the rest is read") {
    sh::Shrines s = One();
    auto body = s.Pack();
    auto odd = std::vector<std::uint8_t>(body.begin() + 6, body.end());
    odd[1] = 0x80;   // ("fight first", kept for later)
    body.insert(body.end(), odd.begin(), odd.end());
    body[5] = 2;
    body.push_back(77);   // (a field added at the end)
    sh::Shrines r;
    r.Take(body);
    CHECK(r.Standing().size() == 1);
}

TEST_CASE("rogue shrine: the HUD names the near one, else the one being filled") {
    sh::Shrine a, b;
    a.at = {0, 0, 0};
    b.at = {50, 0, 0};
    CHECK(sh::ForLine(std::vector<sh::Shrine>{a, b}, Point{25, 0, 0}) == nullptr);
    std::vector<sh::Shrine> up{a, b};
    CHECK(sh::ForLine(up, Point{40, 0, 0}) == &up[1]);
    up[0].charge_ms = 800;
    CHECK(sh::ForLine(up, Point{40, 0, 0}) == &up[1]);
    CHECK(sh::ForLine(up, Point{25, 0, 0}) == &up[0]);
    CHECK(sh::ForLine(up, std::nullopt) == &up[0]);
    CHECK(sh::ForLine({}, std::nullopt) == nullptr);
}
