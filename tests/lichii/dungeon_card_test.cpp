// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "coop_dungeon_card.h"

namespace C = CoopDungeonCard;

namespace {
std::string Same(const char* s) {
    return s;
}

C::In At(std::uint64_t ms, std::optional<std::uint8_t> room, std::span<const std::uint8_t> beaten = {}) {
    C::In in;
    in.now_ms = ms;
    in.room = room;
    in.beaten = beaten;
    return in;
}
}  // namespace

TEST_CASE("dungeon card: the value round-trips, another version or length is ignored") {
    C::Deeds d{2, 300, 4, 58, 21, 100000};
    auto bytes = C::Encode(d);
    REQUIRE(bytes.size() == C::kSize);
    const auto back = C::Decode(bytes);
    REQUIRE(back);
    CHECK(back->room == 2);
    CHECK(back->hits == 300);
    CHECK(back->pots == 58);
    CHECK(back->seconds == 100000);
    bytes[0] = 2;
    CHECK_FALSE(C::Decode(bytes));
    bytes[0] = 1;
    bytes.pop_back();
    CHECK_FALSE(C::Decode(bytes));
}

TEST_CASE("dungeon card: own deeds of the dungeon, due when its boss falls, not at the boss") {
    C::Card card;
    const std::vector<std::uint8_t> beaten{0};
    card.Frame(At(1000, 0));
    C::In in = At(3000, 0);
    in.hits = 5;
    in.pots = 2;
    card.Frame(in);
    // Outside the dungeon nothing counts.
    in = At(4000, std::nullopt);
    in.hits = 9;
    card.Frame(in);
    CHECK_FALSE(card.Due());
    CHECK_FALSE(card.Ours());

    in = At(5000, 0, beaten);
    in.at_boss = true;
    card.Frame(in);
    REQUIRE(card.Due());
    REQUIRE(card.Ours());
    CHECK(card.Ours()->hits == 5);
    CHECK(card.Ours()->pots == 2);
    CHECK(card.Ours()->seconds == 3);
    // At the boss (the outro, the heart container): no card however long.
    CHECK_FALSE(card.Show(60000, false, false, 2));

    card.Frame(At(61000, 0, beaten));
    CHECK_FALSE(card.Show(61000, true, false, 2));  // something else on screen
    CHECK(card.Show(62000, false, false, 2) == 0u);
    CHECK(card.Show(63000, false, false, 2) == 0u);
    CHECK_FALSE(card.Show(64000, false, true, 2));  // A
    CHECK_FALSE(card.Due());
    card.Frame(At(65000, 0, beaten));
    CHECK_FALSE(card.Due());  // once
}

TEST_CASE("dungeon card: joined after the boss fell, or never there: no card") {
    C::Card card;
    const std::vector<std::uint8_t> beaten{3};
    card.Frame(At(1000, 3, beaten));
    card.Frame(At(2000, std::nullopt, beaten));
    CHECK_FALSE(card.Due());
    const std::vector<std::uint8_t> other{3, 4};
    card.Frame(At(3000, std::nullopt, other));
    CHECK_FALSE(card.Due());
}

TEST_CASE("dungeon card: joined mid-dungeon counts from there, four per page, ten seconds") {
    C::Card card;
    const std::vector<std::uint8_t> beaten{1};
    card.Frame(At(1000, 1));
    card.Frame(At(2000, 1, beaten));
    REQUIRE(card.Due());
    CHECK_FALSE(card.Show(2500, false, false, 6));  // the others' values first
    CHECK(card.Show(6000, false, false, 6) == 0u);
    CHECK(card.Show(10999, false, false, 6) == 0u);
    CHECK(card.Show(11000, false, false, 6) == 1u);
    CHECK(card.Show(15999, false, false, 6) == 1u);
    CHECK_FALSE(card.Show(16100, false, false, 6));
}

TEST_CASE("dungeon card: one kind title each, a missing value shows a dash, not zero") {
    const std::vector<C::Player> players{{"Ann", C::Deeds{0, 3, 4, 0, 7, 700}},
                                         {"Bo", C::Deeds{0, 31, 0, 1, 9, 754}},
                                         {"Cy", C::Deeds{0, 2, 0, 58, 2, 100}},
                                         {"Di", std::nullopt},
                                         {"Ed", C::Deeds{5, 99, 9, 9, 99, 9999}},  // another dungeon's
                                         {"Fi", C::Deeds{0, 0, 0, 0, 0, 5}}};
    const auto lines = C::Build(0, players, 5, Same);
    CHECK(lines.head == "Dungeon cleared - 12:34");
    CHECK(lines.foot == "Enemies 9   Chests 5");
    REQUIRE(lines.players.size() == 6);
    CHECK(lines.players[0].second == "Guardian: 4 revives");
    CHECK(lines.players[1].second == "Sharp eye: 31 hits");
    CHECK(lines.players[2].second == "Pot breaker: 58 pots");
    CHECK(lines.players[3].second == "-");
    CHECK(lines.players[4].second == "-");
    CHECK(lines.players[5].second == "Explorer");
}
