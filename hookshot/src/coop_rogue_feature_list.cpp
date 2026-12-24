// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the list of the run's features (coop_rogue_features.h): ONE line each, by field name, for example
//     Feature{.name = "shrines", .key = CoopRogueWire::kShrineKey, .prop = true, .gap_ms = 1000, .least = 6,
//             .pack = &CoopRogueShrine::Pack, .on_value = &CoopRogueShrine::OnValue, ...},
#include "coop_rogue_feats.h"
#include "coop_rogue_feats_game.h"
#include "coop_rogue_features.h"
#include "coop_rogue_pots_game.h"
#include "coop_rogue_chest_game.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_shrine_game.h"

namespace CoopRogueFeatures {

std::span<const Feature> List() {
    static const std::vector<Feature> list{
        // The prop helper: the other games' versions, whether a shared chest or pot may stand.
        Feature{.name = "props",
                .on_step = [](const Now& n) { CoopRoguePropGame::TheProps().SetVersions(n.versions); }},
        CoopRoguePotsGame::Line(),   // design-trial-pots-and-drops-0153
        // The spoils chests: the owner's chest, and each player's ask for it (coop_rogue_chest_game.h).
        Feature{.name = "chests", .key = CoopRogueWire::kChestKey, .prop = true, .least = CoopRogueChest::kChestBody,
                .pack = &CoopRogueChestGame::PackChest, .on_value = &CoopRogueChestGame::OnChest,
                .on_step = &CoopRogueChestGame::OnStep, .on_run_end = &CoopRogueChestGame::OnRunEnd,
                .on_take_over = &CoopRogueChestGame::OnTakeOver},
        Feature{.name = "chest ask", .key = CoopRogueWire::kAskKey, .each = true, .least = CoopRogueChest::kAskLeast,
                .pack = &CoopRogueChestGame::PackAsk, .on_value = &CoopRogueChestGame::OnAsk},
        Feature{.name = "shrines", .key = CoopRogueWire::kShrineKey, .prop = true, .gap_ms = 1000, .least = 6,
                .pack = &CoopRogueShrineGame::Pack, .on_value = &CoopRogueShrineGame::OnValue,
                .on_step = &CoopRogueShrineGame::OnStep, .on_wave_start = &CoopRogueShrineGame::OnWaveStart,
                .on_run_end = &CoopRogueShrineGame::OnRunEnd, .on_take_over = &CoopRogueShrineGame::OnTakeOver},
        // The feats' tally: the kills only the run's owner can tell apart.
        Feature{.name = "feats", .key = CoopRogueWire::kTallyKey, .gap_ms = 2000, .least = CoopRogueFeats::kTallyBody,
                .pack = &CoopRogueFeatsGame::PackTally, .on_value = &CoopRogueFeatsGame::OnTally},
    };
    return list;
}

}  // namespace CoopRogueFeatures
