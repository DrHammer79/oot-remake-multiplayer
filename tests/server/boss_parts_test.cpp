// design-boss-part-targets phase 1 (S1 + S2's turn_rule): the pure pick of a boss part's own player.

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "boss_parts.hpp"
#include "boss_turns.hpp"

using namespace coop::server;
using namespace coop::server::boss_parts;

namespace {
constexpr std::uint64_t kS = 1'000'000;

PartPlayer pl(PlayerKey id, std::size_t held, std::optional<double> distance = 5.0) {
  PartPlayer p;
  p.id = id;
  p.number = static_cast<std::uint8_t>(id);  // player numbers = ids in these cases
  p.fit = true;
  p.takes_turns = true;
  p.held = held;
  p.distance = distance;
  return p;
}

// Its attack just ended, after `ends` ends and `held_us` with this owner.
PartState edge(std::uint32_t ends = 1, std::uint64_t held_us = 5 * kS) {
  PartState p;
  p.attack_edge = true;
  p.attack_ends = ends;
  p.held_us = held_us;
  return p;
}

PartView view(std::optional<PlayerKey> owner, std::vector<PartPlayer> players, PartState part = {},
          TurnRule rule = turn_rule("Enemy_DungeonBoss_Morpha", 4 * kS)) {
  PartView v;
  v.owner = owner;
  v.root_owner = 1;
  v.players = std::move(players);
  v.part = part;
  v.rule = rule;
  v.reach_m = 40.0;
  return v;
}

const TurnRule kTwinrova = turn_rule("Enemy_KotakeKoumeBattleManager", 4 * kS);
}  // namespace

TEST_CASE("turn_rule: the default row is today's rule, the changed rows, the table off is the default") {
  CHECK(turn_rule("Enemy_DungeonBoss_Morpha", 4 * kS) == TurnRule{1, 4 * kS, false});
  CHECK(turn_rule("", 4 * kS) == TurnRule{1, 4 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Dodongo", 4 * kS) == TurnRule{1, 4 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Gohma", 7 * kS) == TurnRule{2, 6 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Ganon", 4 * kS) == TurnRule{2, 6 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Ganon_SecondHalfBattle", 4 * kS) == TurnRule{1, 4 * kS, false});  // a part
  CHECK(turn_rule("Enemy_DungeonBoss_BongoBongo", 4 * kS) == TurnRule{1, 4 * kS, true});
  CHECK(turn_rule("Enemy_DungeonBoss_BongoBongo", 4 * kS, false) == TurnRule{1, 4 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Gohma", 4 * kS, false) == TurnRule{1, 4 * kS, false});
  CHECK(turn_rule("Enemy_KotakeKoumeBattleManager", 4 * kS) == TurnRule{4, 12 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Twinrova", 4 * kS) == TurnRule{4, 12 * kS, false});
  CHECK(turn_rule("Enemy_DungeonBoss_Twinrova", 4 * kS, false) == TurnRule{1, 4 * kS, false});
}

TEST_CASE("pick_part_owner: kept at parity, also at its attack end") {
  // 2 players, 2 parts: one each, kept (today).
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1)}, edge())) == Pick{1, Why::keep});
  // 4 players, 3 parts (one free player) but no edge: kept.
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1), pl(3, 1), pl(4, 0)})) == Pick{1, Why::keep});
  // 1 fit player: all parts on it.
  CHECK(pick_part_owner(view(1, {pl(1, 3)}, edge())) == Pick{1, Why::keep});
}

TEST_CASE("pick_part_owner: rotation only at the part's attack end, to the fewest held, round by number") {
  // 1 part, 2 players: no edge, kept; at the edge, to the other.
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 0)})) == Pick{1, Why::keep});
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 0)}, edge())) == Pick{2, Why::rotation});
  CHECK(pick_part_owner(view(2, {pl(1, 0), pl(2, 1)}, edge())) == Pick{1, Why::rotation});
  // 1 part, 4 players: the next number after the owner's, round.
  CHECK(pick_part_owner(view(2, {pl(1, 0), pl(2, 1), pl(3, 0), pl(4, 0)}, edge())) == Pick{3, Why::rotation});
  CHECK(pick_part_owner(view(4, {pl(1, 0), pl(2, 0), pl(3, 0), pl(4, 1)}, edge())) == Pick{1, Why::rotation});
  // ... not the nearest: the order is by number.
  CHECK(pick_part_owner(view(2, {pl(1, 0, 1.0), pl(2, 1), pl(3, 0, 30.0)}, edge())) == Pick{3, Why::rotation});
  // 3 players, 2 parts: the free player gets one at the next attack end.
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1), pl(3, 0)}, edge())) == Pick{3, Why::rotation});
  // ... the fewest held before the number: 4 players, 2 parts, owner 1.
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1), pl(3, 0), pl(4, 0)}, edge())) == Pick{3, Why::rotation});
  CHECK(pick_part_owner(view(3, {pl(1, 0), pl(2, 1), pl(3, 1), pl(4, 0)}, edge())) == Pick{4, Why::rotation});
}

TEST_CASE("pick_part_owner: rotation waits for the root's turn_rule count and time (Twinrova sister, 3 players)") {
  const auto players = [] { return std::vector<PartPlayer>{pl(1, 1), pl(2, 1), pl(3, 0)}; };
  for (std::uint32_t ends = 1; ends < 4; ++ends) {
    CHECK(pick_part_owner(view(1, players(), edge(ends, 30 * kS), kTwinrova)) == Pick{1, Why::keep});
  }
  CHECK(pick_part_owner(view(1, players(), edge(4, 11 * kS), kTwinrova)) == Pick{1, Why::keep});
  CHECK(pick_part_owner(view(1, players(), edge(4, 12 * kS), kTwinrova)) == Pick{3, Why::rotation});
  // The default row: 1 end and boss_turn_us.
  CHECK(pick_part_owner(view(1, players(), edge(1, 3 * kS))) == Pick{1, Why::keep});
  CHECK(pick_part_owner(view(1, players(), edge(1, 4 * kS))) == Pick{3, Why::rotation});
  // The count reached, but no edge right now: kept.
  PartState no_edge = edge(9, 60 * kS);
  no_edge.attack_edge = false;
  CHECK(pick_part_owner(view(1, players(), no_edge, kTwinrova)) == Pick{1, Why::keep});
}

TEST_CASE("pick_part_owner: never a rotation to a player that takes no turns, is out of reach, unfit or busy") {
  auto other = pl(2, 0);
  other.takes_turns = false;  // an older build: it sends no attack end, the part would stay with it for good
  CHECK(pick_part_owner(view(1, {pl(1, 1), other}, edge())) == Pick{1, Why::keep});
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 0, 41.0)}, edge())) == Pick{1, Why::keep});  // past boss_turn_m
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 0, std::nullopt)}, edge())) == Pick{1, Why::keep});  // place unknown
  auto unfit = pl(2, 0);
  unfit.fit = false;  // downed, dead, paused, loading, not loaded or unready (Session folds them into fit)
  CHECK(pick_part_owner(view(1, {pl(1, 1), unfit}, edge())) == Pick{1, Why::keep});
  auto busy = pl(2, 0);
  busy.busy = true;
  CHECK(pick_part_owner(view(1, {pl(1, 1), busy}, edge())) == Pick{1, Why::keep});
  // A leaver is not in the view: nobody to go to.
  CHECK(pick_part_owner(view(1, {pl(1, 1)}, edge())) == Pick{1, Why::keep});
  // Skipped players do not block the next one.
  CHECK(pick_part_owner(view(1, {pl(1, 1), other, pl(3, 0)}, edge())) == Pick{3, Why::rotation});
}

TEST_CASE("pick_part_owner: a join counts once the player is ready") {
  auto joiner = pl(3, 0);
  joiner.fit = false;  // unready (its intro not played yet)
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1), joiner}, edge())) == Pick{1, Why::keep});
  joiner.fit = true;
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 1), joiner}, edge())) == Pick{3, Why::rotation});
}

TEST_CASE("pick_part_owner: life 0 or a death or event animation never moves it") {
  PartState dying = edge();
  dying.dying = true;
  CHECK(pick_part_owner(view(1, {pl(1, 1), pl(2, 0)}, dying)) == Pick{1, Why::keep});
}

TEST_CASE("pick_part_owner: an unfit or missing owner's part: the fewest held, then the nearest, then the lowest number") {
  auto down = pl(1, 1);
  down.fit = false;
  CHECK(pick_part_owner(view(1, {down, pl(2, 0, 20.0), pl(3, 0, 5.0)})) == Pick{3, Why::owner_unfit});
  CHECK(pick_part_owner(view(1, {down, pl(2, 0, 5.0), pl(3, 0, 5.0)})) == Pick{2, Why::owner_unfit});
  CHECK(pick_part_owner(view(1, {down, pl(2, 1, 1.0), pl(3, 0, 30.0)})) == Pick{3, Why::owner_unfit});
  CHECK(pick_part_owner(view(1, {down, pl(2, 0, std::nullopt), pl(3, 0, 30.0)})) == Pick{3, Why::owner_unfit});
  // A part with no owner yet: the first pick.
  CHECK(pick_part_owner(view(std::nullopt, {pl(2, 0, 20.0), pl(3, 0, 5.0)})) == Pick{3, Why::first_pick});
  // The owner left (not in the view).
  CHECK(pick_part_owner(view(4, {pl(2, 1), pl(3, 0)})) == Pick{3, Why::owner_unfit});
  // Nobody fit: the root's owner.
  auto also_down = pl(2, 0);
  also_down.fit = false;
  CHECK(pick_part_owner(view(1, {down, also_down})) == Pick{1, Why::nobody_fit});
}

TEST_CASE("pick_part_owner: even out (2+ held while a fit player holds none) goes to the nearest of the fewest") {
  CHECK(pick_part_owner(view(1, {pl(1, 2), pl(2, 0, 20.0), pl(3, 0, 5.0)})) == Pick{3, Why::even_out});
  CHECK(pick_part_owner(view(1, {pl(1, 2), pl(2, 1)})) == Pick{1, Why::keep});
}
