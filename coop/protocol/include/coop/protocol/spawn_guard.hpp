// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// fix-spawn-grief-0144: what a player's game may make for the others (OBJECT_SPAWN kind made), checked by the server
// as it comes and again by each receiving game before it creates the actor (a server may be old or modified).
//
// A made spawn is legitimate only as one of the module's own senders makes it (lichii/hook):
//   shot:  a player's shot or thrown item (coop_spawn.cpp kKinds), a lifted bomb flower, an enemy's shot
//          (coop_enemy_shots.cpp kShots/kBossShots), a Trial run's effect actor (the same item names);
//   enemy: a regular enemy the game made in play (rolls, splits, hatchlings, a boss's minions, run-time spawns, a
//          Trial run's waves) or a made child named by its maker slot (coop_holders.inc).
// Anything else (a boss body, an NPC, an object, a picture-book actor) is refused. A legal kind is still capped per
// player: live count and rate (a burst, then one each refill), higher while the host's Trial of Courage run is on.
// tests/lichii/spawn_guard_tables_test.cpp keeps these lists equal to the module's tables.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace coop::protocol::spawn_guard {

enum class Kind : std::uint8_t { refused = 0, shot = 1, enemy = 2 };

// The class of a made actor. by_slot: the spawn names its maker slot (ObjectState::slot, design-child-ids-0142).
Kind KindOf(std::string_view actor, bool by_slot);

// The lists KindOf reads (for the module's table test).
std::span<const std::string_view> PlayerShots();
std::span<const std::string_view> EnemyShotPrefixes();
std::span<const std::string_view> SlotChildren();
std::span<const std::string_view> BossMinions();

struct Limits {
  std::size_t live = 0;        // made objects of this kind alive at once, per maker
  std::uint32_t burst = 0;     // spawns at once ...
  std::uint64_t refill_us = 0; // ... then one each refill_us
};
// trial: the host's Trial of Courage run is on (MOD_DATA "coop" "trial_run" not empty).
Limits LimitsFor(Kind kind, bool trial);

enum class Verdict : std::uint8_t { ok = 0, actor = 1, many = 2, fast = 3 };
std::string_view Text(Verdict v);  // "ok", "actor not allowed", "too many alive", "too fast"

// One maker's spawn budget. Not thread safe.
class Budget {
 public:
  // live: this maker's made objects of the same kind alive now (not counting this one).
  Verdict Take(Kind kind, bool trial, std::size_t live, std::uint64_t now_us);

 private:
  std::uint64_t shot_due_us_ = 0;
  std::uint64_t enemy_due_us_ = 0;
};

}  // namespace coop::protocol::spawn_guard
