// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game's bad-condition types whose start by our request is PROVEN in game (design-rogue-item-upgrades-0144 U10 /
// U1; ingame-proofs-0144-3 PROOF COND0 / COND1 / COND2: `/rogue cond <type>` near an enemy, its
// `rogue: cond type=<t> on <enemy> act1=.. act5=1` line and the burning / freezing / crackling look seen). ONE switch
// per type: a PASS turns that type on here (one line), and with it every item row of that condition
// (coop_rogue_arsenal.h CondLive: live, offered by the level-up roll) and, for Burning / ElectricShock, its look's
// sync to the copies (coop_status.h kTable). A type not proven stays off: its rows are trial rows (the dev command
// `/rogue item <id>` only, never offered) and its look is not sent. Pure: no includes, no game memory.
#pragma once

namespace CoopCondProofs {

// The game's BadConditionType numbers (coop_pvp_native.h BadCondition order; Frozen 1 proven by its look, the others
// the design's fact 4 expectation that the proofs answer).
inline constexpr int kBurning = 0, kFrozen = 1, kElectricShock = 2;

inline constexpr bool kBurningLive = false;        // PROOF COND0 (Burning = 0, started by the request bit): not run yet
inline constexpr bool kFrozenLive = false;         // PROOF COND1 (Frozen = 1 started by the request bit, U10): not run yet
inline constexpr bool kElectricShockLive = false;  // PROOF COND2 (ElectricShock = 2, started by the request bit): not run yet

// Whether a type's condition rows may be live (offered) and its look synced.
constexpr bool Live(int type) {
    return (type == kBurning && kBurningLive) || (type == kFrozen && kFrozenLive) ||
           (type == kElectricShock && kElectricShockLive);
}

}  // namespace CoopCondProofs
