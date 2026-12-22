// SPDX-License-Identifier: GPL-3.0-or-later

#include <doctest/doctest.h>

#include <utility>

#include "coop_combos_ganon.h"

using namespace CoopCombos;
namespace G = CoopCombos::Ganon;
using Do = Answer::Do;

namespace {
constexpr Ask kCalm{1};
constexpr Ask Hit(std::int32_t v) { return {v, true}; }
constexpr G::May kMay{true, true, 0};
constexpr std::uint64_t kT = 1000;   // past the first rest
constexpr std::int32_t kSwing = verb::kBasicAttack, kLeap = verb::kJumpAttack, kRush = verb::kRushAttack;

struct Him {
    G::Fighter f{0};
    std::uint64_t t = kT;
    G::May may = kMay;
    // His own back swing, spin and leap, seen once each.
    explicit Him(std::uint64_t took = 40) {
        may.any = false;
        for (const auto& [v, cut] : {std::pair{kSwing, true}, {G::verb::kSpinAttack, false}, {kLeap, false}}) {
            for (const std::int32_t running : {1, v}) CHECK(f.On(Hit(v), cut, {running, false, 5, ++t}, may) == Answer{});
            CHECK(f.On(kCalm, false, {v, true, 5, t += took}, may) == Answer{});
        }
        may.any = true;
    }
    Answer On(const Ask& a, std::int32_t running, bool finished, std::uint64_t later = 1, std::int32_t brain = 5) {
        t += later;
        return f.On(a, false, {running, finished, brain, t}, may);
    }
    // His attack `v` from its start to its end, then a calm ask.
    Answer After(std::int32_t v) {
        CHECK(On(Hit(v), 1, false) == Answer{});
        CHECK(On(Hit(v), v, false) == Answer{});
        return On(kCalm, v, true, 40);
    }
};
}  // namespace

TEST_CASE("ganon combos: swing, turn to another, a second's hold, back swing, a two-second opening") {
    Him h;
    CHECK(h.After(kSwing) == Answer{Do::play, G::verb::kTurn, true});
    CHECK(h.f.AtOther(h.t));
    CHECK(h.On(kCalm, G::verb::kTurn, false) == Answer{Do::play, G::verb::kTurn, false});
    CHECK(h.On(kCalm, G::verb::kTurn, true, 20) == Answer{Do::play, G::verb::kWait, true});
    CHECK(h.On(kCalm, G::verb::kWait, false) == Answer{Do::play, G::verb::kWait, false});
    CHECK(h.On(kCalm, G::verb::kWait, false, G::kHold - 1) == Answer{Do::play, G::verb::kWait, false});
    CHECK(h.On(kCalm, G::verb::kWait, false) == Answer{Do::play, kSwing, true});
    CHECK(h.f.Strikes());
    CHECK(h.On(kCalm, kSwing, false) == Answer{Do::play, kSwing, false});
    CHECK(h.f.Running(h.t));
    CHECK(h.On(Hit(kLeap), kSwing, true, 40) == Answer{Do::play, G::verb::kWait, true});   // he stands
    CHECK(h.f.Running(h.t));   // still one attack: no hand-over takes the opening away
    CHECK_FALSE(h.f.AtOther(h.t));
    CHECK(h.On(Hit(kLeap), G::verb::kWait, false) == Answer{Do::busy});
    CHECK(h.On(Hit(kSwing), G::verb::kWait, false, G::kOpen - 2) == Answer{Do::busy});
    CHECK(h.On(Hit(kSwing), G::verb::kWait, false) == Answer{});
    CHECK_FALSE(h.f.Running(h.t));
}

TEST_CASE("ganon combos: a roar before the leap, and a hold between rush and spin") {
    Him h;
    CHECK(h.On(Hit(kLeap), 1, false) == Answer{Do::play, G::verb::kGetAngry, true});
    CHECK(h.On(Hit(kLeap), G::verb::kGetAngry, false) == Answer{Do::play, G::verb::kGetAngry, false});
    CHECK(h.On(kCalm, G::verb::kGetAngry, true, 60) == Answer{Do::play, kLeap, true});
    CHECK_FALSE(h.f.AtOther(h.t));
    CHECK(h.On(kCalm, kLeap, false) == Answer{Do::play, kLeap, false});
    CHECK(h.On(kCalm, kLeap, true, 60) == Answer{Do::play, G::verb::kWait, true});

    Him r;
    CHECK(r.After(kRush) == Answer{Do::play, G::verb::kWait, true});
    CHECK(r.On(kCalm, G::verb::kWait, false) == Answer{Do::play, G::verb::kWait, false});
    CHECK(r.On(kCalm, G::verb::kWait, false, G::kHold) == Answer{Do::play, G::verb::kSpinAttack, true});
}

TEST_CASE("ganon combos: one in twenty seconds, never the same twice in a row, none when not allowed") {
    Him h;
    CHECK(h.After(kRush).what == Do::play);
    const std::uint64_t first = h.t;
    CHECK(h.On({200, false, true}, G::verb::kWait, false) == Answer{});   // a hit ends it
    CHECK_FALSE(h.f.Running(h.t));
    CHECK(h.On(kCalm, G::verb::kWait, false) == Answer{});
    CHECK(h.After(kSwing) == Answer{});                                    // too soon
    h.t = first + G::kBetween;
    CHECK(h.After(kRush) == Answer{});                                     // the same again
    h.may.any = false;
    CHECK(h.After(kSwing) == Answer{});                                    // a ring, his last round, alone
    CHECK(h.On(Hit(kLeap), 1, false) == Answer{});
    h.may = {true, false, 0};
    CHECK(h.On(kCalm, 1, false) == Answer{});
    CHECK(h.After(kSwing) == Answer{});                                    // no back swing known
    h.may = {true, true, G::kChance};
    CHECK(h.After(kSwing) == Answer{});
    h.may = kMay;
    CHECK(h.On(Hit(kLeap), G::verb::kGetAngry, true) == Answer{});         // his own roar: not a second one
    CHECK(h.On(kCalm, 1, false) == Answer{});
    CHECK(h.After(kSwing).what == Do::play);
}

TEST_CASE("ganon combos: under eight seconds with the opening, or no second part") {
    Him slow(120);   // (a second part this long does not fit after a swing)
    CHECK(slow.After(kSwing) == Answer{});
    CHECK(slow.After(kRush) == Answer{});

    G::Fighter fresh(0);   // he has not shown his spin yet
    CHECK(fresh.On(Hit(kRush), false, {1, false, 5, kT}, kMay) == Answer{});
    CHECK(fresh.On(kCalm, false, {kRush, true, 5, kT + 40}, kMay) == Answer{});

    Him h;   // a long roar: he stands, no leap
    CHECK(h.On(Hit(kLeap), 1, false).verb == G::verb::kGetAngry);
    h.On(kCalm, G::verb::kGetAngry, false);
    CHECK(h.On(kCalm, G::verb::kGetAngry, true, 150) == Answer{Do::play, G::verb::kWait, true});
    CHECK(h.On(Hit(kSwing), G::verb::kWait, false) == Answer{Do::busy});

    Him s;   // a second part far longer than his last: the opening ends with the eight seconds
    REQUIRE(s.After(kRush).what == Do::play);
    const std::uint64_t began = s.t - 41;
    s.On(kCalm, G::verb::kWait, false);
    CHECK(s.On(kCalm, G::verb::kWait, false, G::kHold).verb == G::verb::kSpinAttack);
    s.On(kCalm, G::verb::kSpinAttack, false);
    CHECK(s.On(kCalm, G::verb::kSpinAttack, true, 130) == Answer{Do::play, G::verb::kWait, true});
    CHECK_FALSE(s.f.Running(began + G::kWhole));
    CHECK(G::kWhole < 8 * 30);
}

TEST_CASE("ganon combos: another state of mind, or a move that is not taken, ends it") {
    Him h;
    CHECK(h.After(kSwing).what == Do::play);
    CHECK(h.On(kCalm, G::verb::kTurn, false, 1, 6) == Answer{});
    CHECK_FALSE(h.f.Running(h.t));
    Him n;
    CHECK(n.After(kSwing).what == Do::play);
    for (int i = 1; i < kStartTries; ++i) CHECK(n.On(kCalm, kSwing, true) == Answer{Do::play, G::verb::kTurn, true});
    // No turn: the back swing turns too, so he holds all the same. No hold either: over.
    for (int i = 0; i < kStartTries; ++i) CHECK(n.On(kCalm, kSwing, true) == Answer{Do::play, G::verb::kWait, true});
    CHECK(n.On(kCalm, kSwing, true) == Answer{});
    CHECK_FALSE(n.f.Running(n.t));
}

TEST_CASE("ganon combos: the other player is the nearest in front, never the one he is after") {
    using CoopBossAim::Candidate;
    const std::array<Candidate, 5> all{Candidate{0, {0, 0, 3}, true}, Candidate{2, {4, 0, 6}, true},
                                       Candidate{3, {0, 0, 5}, false}, Candidate{4, {0, 0, -4}, true},
                                       Candidate{5, {0, 0, 14}, true}};
    CHECK(G::Other(all, 0, {}, {0, 1}) == 2);
    CHECK(G::Other(all, 2, {}, {0, 1}) == 0);
    CHECK(G::Other(std::span(all).subspan(2, 2), 0, {}, {0, 1}) == std::nullopt);   // down, behind
}

TEST_CASE("ganon combos: the table plays his own back swing, and a hand-over or a ring gives none") {
    G::Table t;
    CHECK_FALSE(t.Any());
    G::Table::Here him{10, 20, 30, 3, false};
    const auto frames = [&](int n) { for (int i = 0; i < n; ++i) t.Set(std::array{him}); };
    const auto yes = [](const G::Table::Request&) { return true; };
    G::Table::Request plain{}, back{};
    plain[1] = 1;
    back[1] = 2;
    const auto on = [&](const Ask& a, std::string_view v, std::int32_t running, bool finished) {
        frames(1);
        return t.On(10, a, v, {running, finished, 5, 0}, v == G::kCutBack ? back : plain, yes);
    };
    const auto try_blade = [&] {   // (a roll each: some of 60 are taken)
        for (int i = 0; i < 60; ++i) {
            on(Hit(kSwing), "", 1, false);
            on(Hit(kSwing), "", kSwing, false);
            if (on(kCalm, "", kSwing, true).answer.what == Do::play) return true;
        }
        return false;
    };
    frames(G::kBetween + 1);
    CHECK_FALSE(try_blade());                      // he has not shown it himself yet
    on(Hit(kSwing), G::kCutBack, 1, false);
    on(Hit(kSwing), G::kCutBack, kSwing, false);
    on(kCalm, "", kSwing, true);
    CoopBossOneAtATime::ring_up = true;
    CHECK_FALSE(try_blade());
    CoopBossOneAtATime::ring_up = false;
    him.last_round = true;
    CHECK_FALSE(try_blade());
    him.last_round = false;
    REQUIRE(try_blade());
    CHECK(CoopBossOneAtATime::combo_up.load());
    CHECK(t.Running(10));
    const std::array<CoopBossAim::Candidate, 2> two{CoopBossAim::Candidate{0, {0, 0, 3}, true},
                                                    CoopBossAim::Candidate{2, {1, 0, 6}, true}};
    CHECK(t.Aim(20, two, 0, {}, {0, 1}) == 2);
    CHECK(t.Aim(20, two, 2, {}, {0, 1}) == 2);     // kept once chosen
    on(kCalm, "", G::verb::kTurn, false);
    on(kCalm, "", G::verb::kTurn, true);
    on(kCalm, "", G::verb::kWait, false);
    frames(G::kHold);
    const auto strike = on(kCalm, "", G::verb::kWait, false);
    CHECK(strike.has_own);
    CHECK(strike.own == back);
    REQUIRE(strike.at);
    CHECK((*strike.at)[2] == 6);
    t.Set({});                                      // another game runs him now
    CHECK_FALSE(CoopBossOneAtATime::combo_up.load());
    frames(1);
    CHECK_FALSE(t.Running(10));
}
