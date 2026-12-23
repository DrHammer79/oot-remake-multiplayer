// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the list of the run's features (coop_rogue_features.h): ONE line each, by field name, for example
//     Feature{.name = "shrines", .key = CoopRogueWire::kShrineKey, .prop = true, .gap_ms = 1000, .least = 6,
//             .pack = &CoopRogueShrine::Pack, .on_value = &CoopRogueShrine::OnValue, ...},
#include "coop_rogue_features.h"

namespace CoopRogueFeatures {

std::span<const Feature> List() {
    static const std::vector<Feature> list{
        // (shrines, chests, pots, the feats' tally: each with its own phase. The prop helper, coop_rogue_prop_game.h,
        // takes the other games' versions here once it is in: .on_step -> TheProps().SetVersions(now.versions))
    };
    return list;
}

}  // namespace CoopRogueFeatures
