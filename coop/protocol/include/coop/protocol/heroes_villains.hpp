// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains (docs/heroes-villains.md): the host's settings and the
// enemy kinds a Villain may take, shared by the games and the server so they
// cannot differ. The settings ride on MOD_SETTINGS (491) under mod id "coop",
// as race mode's does (race.hpp); no entry: the default.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace coop::protocol {

inline constexpr std::string_view kHvModId = "coop";
inline constexpr std::uint8_t kHvUnlimited = 255;  // a count with no limit (as ROUND_STATE's kRoundUnlimited)
inline constexpr std::uint8_t kHvByMode = 254;     // Hero respawns not set: unlimited in free play, 3 in rounds
inline constexpr std::uint8_t kHvRoundRespawns = 3;

// Each value in its range; a value out of range is clamped, one that is not a
// number (or the text "unlimited" for the two counts) keeps the default.
struct HvSettings {
  bool on = false;                        // heroes_villains: "on" / "off"
  std::uint8_t villains = 1;              // hv_villains: 1 to 15
  std::uint8_t villain_lives = kHvUnlimited;  // hv_villain_lives: 1 to 20, "unlimited"
  std::uint8_t hero_respawns = kHvByMode;     // hv_hero_respawns: 0 to 20, "unlimited"
  std::uint16_t bonus_pct = 100;          // hv_bonus_pct: 0 to 400 (% of the enemy's own max life)
  bool friendly_fire = false;             // hv_friendly_fire: Hero to Hero hits
  bool rounds = false;                    // hv_rounds: off is free play
  RoundGoal goal = RoundGoal::survive;    // hv_round_goal: "survive" / "banish"
  std::uint8_t round_min = 10;            // hv_round_min: 2 to 60
  std::uint8_t eject_s = 10;              // hv_eject_s: 0 to 60, the cooldown after the taken enemy died
  std::uint8_t leave_s = 3;               // hv_leave_s: 0 to 30, the cooldown after a leave
  std::uint8_t hop_s = 3;                 // hv_hop_s: 0 to 30, between two hops of a spirit (the games')
  std::uint8_t near_m = 6;                // hv_near_m: 0 to 30, no take of an enemy this near a Hero (0: off)
  bool see_heroes = true;                  // hv_see_heroes: Villains see the Heroes' name tags (the games')
  bool show_names = true;                  // hv_show_names: Heroes see who is in an enemy (else the Lens only)
  bool operator==(const HvSettings&) const = default;
};

HvSettings hv_settings_of(const std::vector<ModSetting>& settings);
// Every key, the defaults too (coop-options.ini's names and values).
std::vector<ModSetting> hv_setting_entries(const HvSettings& s);
// The entries for a host's MOD_SETTINGS, which other mods share (kMaxModSettingEntries): only heroes_villains while
// off, and while on only what differs from the defaults (a missing key reads as the default).
std::vector<ModSetting> hv_wire_entries(const HvSettings& s);
// The Hero respawns in force: kHvUnlimited, or 0 to 20.
std::uint8_t hv_hero_respawns(const HvSettings& s);

// The enemies a Villain may take in the MVP (actor names, as POSSESS_ASK's kind).
inline constexpr std::array<std::string_view, 5> kHvKinds = {"Enemy_Stalchild", "Enemy_Moblin", "Enemy_Stalfos",
                                                             "Enemy_Wolfos", "Enemy_Dinolfos"};
bool hv_kind(std::string_view actor);

// In a boss room a Villain takes only what the boss spawns mid-fight, never the boss or its parts: Gohma's larvae and
// King Dodongo's babies (docs/dungeons-boss.md "Minions"; no other dungeon boss spawns any).
inline constexpr std::array<std::string_view, 2> kHvBossMinions = {"Enemy_Gohma_Larva", "Enemy_BabyDodongo"};
// One game makes a minion (the boss owner's the babies, the egg owner's the larvae) and shares it by a made id. Not
// yet seen that a Villain can take that shared made object on every screen (U9). Until then no take in a boss room.
inline constexpr bool kHvBossMinionsProven = false;
bool hv_boss_room_take(std::string_view actor, bool proven = kHvBossMinionsProven);

}  // namespace coop::protocol
