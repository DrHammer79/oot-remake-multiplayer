#pragma once
// design-boss-part-targets S2 (phase 1 builds the table and its default; phase 2 adds rows, part_edges and next_turn's
// use): how long one player keeps a boss (or one own part of it) before the next player's turn.

#include <cstdint>
#include <string_view>

namespace coop::server {

struct TurnRule {
  // Attack ends with one owner before a turn (counted since the last change of owner).
  std::uint32_t attack_ends_per_turn = 1;
  // The least time with one owner, in microseconds.
  std::uint64_t min_us = 0;
  // S3 (phase 2): an attack end of a plain part counts as the root's.
  bool part_edges = false;
  bool operator==(const TurnRule&) const = default;
};

// The row of a boss by its actor name (a part reads its ROOT's row). Every boss not listed, an unknown name and
// table = false (SessionConfig::boss_turn_table: the way back if a number is wrong) give the default row:
// one attack end and boss_turn_us, today's rule.
inline TurnRule turn_rule(std::string_view actor, std::uint64_t boss_turn_us, bool table = true) {
  const TurnRule fallback{1, boss_turn_us, false};
  if (!table) return fallback;
  // Twinrova: the Mirror Shield needs three absorbed shots of one element from ONE player; a turn at every shot
  // gives each player one and nobody ever charges. 4 = three and one to spare. The sisters' root is the battle
  // manager while it is loaded, else the fused Twinrova (coop_objects_sync.cpp GroupsOf), so both carry the row.
  if (actor == "Enemy_KotakeKoumeBattleManager" || actor == "Enemy_DungeonBoss_Twinrova") {
    return {4, 12'000'000, false};
  }
  return fallback;
}

}  // namespace coop::server
