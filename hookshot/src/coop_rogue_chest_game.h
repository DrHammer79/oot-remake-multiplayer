// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the spoils chests in the module (lichii/hook/coop_rogue_chest.h has the rules): the two lines of the
// feature list (the values "chest" and "ask"), the prop helper's chest, the lid's caller, the notices, and the gift for
// the levels (coop_rogue_levels.cpp, the only place that holds my picks).
// The feature calls come with the module's lock held, the levels' ones with theirs: this file's own lock is the last
// one taken and calls neither back.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "coop_rogue_chest.h"
#include "coop_rogue_features.h"

namespace CoopRogueChestGame {

// ---- the feature list (coop_rogue_feature_list.cpp) ----
void OnStep(const CoopRogueFeatures::Now& now);
CoopRogueFeatures::Bytes PackChest(const CoopRogueFeatures::Now& now);
void OnChest(const CoopRogueFeatures::Now& now, std::uint8_t player, std::span<const std::uint8_t> body);
CoopRogueFeatures::Bytes PackAsk(const CoopRogueFeatures::Now& now);
void OnAsk(const CoopRogueFeatures::Now& now, std::uint8_t player, std::span<const std::uint8_t> body);
void OnRunEnd(const CoopRogueFeatures::Now& now);
void OnTakeOver(const CoopRogueFeatures::Now& now);

// ---- the levels ----
// A chest we opened that is ours to take now, once.
std::optional<CoopRogueChest::Grant> TakeGrant();
// What it gave: (the row's id, its level now) in order, and the words for our own line ("Bomb Bloom 3").
void Granted(std::uint16_t number, const std::vector<std::pair<std::uint8_t, int>>& rows, const std::string& words);
// Player 'number's row 'id' went up by his chest: the chest's own line names it, the picks' notice does not.
bool Gave(std::uint8_t number, std::uint8_t id);

// The feats' counter: the chests our game opened in this run. Any thread.
int OpenedByMe();

}  // namespace CoopRogueChestGame
