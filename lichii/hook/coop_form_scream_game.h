// SPDX-License-Identifier: GPL-3.0-or-later
//
// fix-redead-ability-effects-0141 (owner 12-10: "redeads abilities have no red flash nor any effect"): our own ReDead /
// Gibdo form's scream on the REAL enemies of our game.
//
// The form plays the game's own scream (Walk:Paralysis = Redead.action.sleepparalysis.module: AS Shout + the sensor
// attack ExecuteSensorHitSetupAttack, AttackParam entry 0, power 0, element SleepParalysis). That sensor attack has one
// native taker: a real Player (his InterruptSleepParalysis 239, with its own look, sound and mash). In the forming
// player's game there is no such Player in front of the form: our own Link rides it, the other players are puppets
// (their real Links are frozen in THEIR games by the Foe copy, coop_form_copies_game.cpp Scream), and no enemy has a
// SleepParalysis reaction. So the scream played and did nothing (owner 0140-14 log.1 2748-2888: three screams, no
// other player connected, nothing frozen).
//
// Here: 0.5 s after our form's scream is taken (where the Shout arms its sensor, fix-owner5c-u9), every living real
// enemy (Enemy_*) the scream reaches (coop_form_copies.h ScreamReaches: 5.5 m, 45 degrees, one floor; RedeadParam's
// numbers) is asked its own paralysis reaction through the game's request function (main+0xc08f0), as the game asks it
// from a Deku Nut's hit: InterruptParalyze (149) first, InterruptSleepParalysis (239) if the enemy refuses that. The
// enemy's own module plays its stun (pose, look, sound, length): nothing of ours is drawn or timed.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "coop_puppet.h"

namespace CoopFormScream {

inline constexpr std::int32_t kInterruptParalyze = 149;       // ActionVerb InterruptParalyze (a Deku Nut's stun)
inline constexpr std::int32_t kInterruptSleepParalysis = 239; // ActionVerb InterruptSleepParalysis (the scream's own)
inline constexpr std::uint64_t kArmDelayMs = 500;   // the Shout's sensor frame after the ask (fix-owner5c-u9)
inline constexpr std::uint64_t kFreshMs = 1500;     // an enemy list older than this is not used
inline constexpr std::size_t kMaxTargets = 8;       // enemies asked per scream
inline constexpr int kMaxBusy = 10;                 // frames an enemy's busy slot is asked again

// A living real enemy of the objects' walk: its actor, its name stamp (the name pointer and its first 8 bytes, checked
// again in the game's frame before the ask: a freed or reused address is never asked) and its place.
struct Foe {
    std::uint64_t actor = 0;
    std::uint64_t name_at = 0;
    std::uint64_t name_word = 0;
    std::array<float, 3> at{};
};

// coop_objects' walk, once a walk: the living Enemy_* actors (our form and the others' copies are not Enemy_*).
void NoteEnemies(std::vector<Foe> foes);

// coop_enemy_forms_game: our own form's scream ask was taken (first ask, not a carry-on). `enemy` the kind's enemy.
void OurScream(std::string_view enemy, const std::array<float, 3>& at, const std::optional<std::array<float, 9>>& rows);

// The scream's reach over `foes` (pure): the actors it reaches, nearest first, at most kMaxTargets.
std::vector<Foe> Reached(const std::array<float, 3>& at, const std::optional<std::array<float, 9>>& rows,
                         const std::vector<Foe>& foes);

// The svc-cave caller (CoopCallerOrders::kFormScream). Times are this file's own steady clock (now_ms unused).
std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result, std::uint64_t now_ms,
                                     std::uint64_t main_base);

}  // namespace CoopFormScream
