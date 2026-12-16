// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage P2c (design-rogue-arsenal appendix A3 / A4): goddess_wrath, iron_hide; the upgrades magnet and
// swiftness (N5 GUESS); shatter not built (its partner is a granted ice arrow, no row of the ONE table, and the frozen
// state has no read: a design question, reports/build-rogue-arsenal-0144-2.md).
// The rows are in coop_rogue_arsenal.h (coop_rogue_combos.h). None of them has parts:
// - goddess_wrath: its row is its one part, Din's dome on Link every 1.5 s while its own ward is up (Row::on_ward;
//   the ward every 12 s for 3 s with the NayruTrigger and FaroreTrigger looks, DinTrigger with each dome).
// - iron_hide: a scale row: our hits on an enemy at 230 %, an enemy's on our Link at 40 %, every 10th dropped
//   (IronDrops) with the ChargeAttack_Splash look.
// - magnet / swiftness: Pull / Stride (coop_rogue_combos.cpp), written by coop_rogue_effects_game.cpp, which logs
//   whether the game kept the write: `rogue: magnet (N5 guess): ...`, `rogue: swiftness (N5 guess): ...`.
#include "coop_rogue_combos.h"

namespace CoopRogueCombos {

std::span<const Part> PartsC(std::string_view /*id*/) {
    return {};
}

}  // namespace CoopRogueCombos
