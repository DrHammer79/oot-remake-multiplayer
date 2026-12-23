// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the arena shrines' side in the module (lichii/hook/coop_rogue_shrine.h has the rules): who stands by
// one, each game's own torch, the blessings on our Link's numbers, the notice, the HUD's line. One line of
// coop_rogue_feature_list.cpp runs it.
//
// The run's owner decides (its coop-options.ini "trial_shrines = 1"; kOnByDefault): a guest shows what the owner sends.
#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "coop_rogue_features.h"

namespace CoopRogueShrineGame {

// Whether a run of ours has shrines with no "trial_shrines" line. Off until the Trial page has its row (design phase 3).
inline constexpr bool kOnByDefault = false;

CoopRogueFeatures::Bytes Pack(const CoopRogueFeatures::Now& now);
void OnValue(const CoopRogueFeatures::Now& now, std::uint8_t player, std::span<const std::uint8_t> body);
void OnStep(const CoopRogueFeatures::Now& now);
void OnWaveStart(const CoopRogueFeatures::Now& now);
void OnRunEnd(const CoopRogueFeatures::Now& now);
void OnTakeOver(const CoopRogueFeatures::Now& now);

// "Shrine of Power 45 %" ("" none): the wave line's place on the HUD. Any thread.
std::string HudLine();
// The blessings of this run so far (the feats, the result card). Any thread.
unsigned Total();

}  // namespace CoopRogueShrineGame
