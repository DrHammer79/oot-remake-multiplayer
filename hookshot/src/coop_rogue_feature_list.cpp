// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the list of the run's features (coop_rogue_features.h): ONE line each, by field name, for example
//     Feature{.name = "shrines", .key = CoopRogueWire::kShrineKey, .prop = true, .gap_ms = 1000, .least = 6,
//             .pack = &CoopRogueShrine::Pack, .on_value = &CoopRogueShrine::OnValue, ...},
#include "coop_rogue_features.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_shrine_game.h"

namespace CoopRogueFeatures {

std::span<const Feature> List() {
    static const std::vector<Feature> list{
        // The prop helper: the other games' versions, whether a shared chest or pot may stand.
        Feature{.name = "props",
                .on_step = [](const Now& n) { CoopRoguePropGame::TheProps().SetVersions(n.versions); }},
        Feature{.name = "shrines", .key = CoopRogueWire::kShrineKey, .prop = true, .gap_ms = 1000, .least = 6,
                .pack = &CoopRogueShrineGame::Pack, .on_value = &CoopRogueShrineGame::OnValue,
                .on_step = &CoopRogueShrineGame::OnStep, .on_wave_start = &CoopRogueShrineGame::OnWaveStart,
                .on_run_end = &CoopRogueShrineGame::OnRunEnd, .on_take_over = &CoopRogueShrineGame::OnTakeOver},
        // (chests, pots, the feats' tally: each with its own phase)
    };
    return list;
}

}  // namespace CoopRogueFeatures
