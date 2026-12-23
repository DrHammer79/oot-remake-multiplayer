// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down_game.h"

#include <cstdint>

#include "coop_boss_aim.h"
#include "coop_puppet.h"

namespace CoopBossDown {

bool AnotherUpNear(const coop::protocol::Vec3& boss_at) {
    const std::uint32_t unfightable = CoopPuppet::UnfightablePlayers();  // downed or away
    for (std::uint8_t player = 1; player <= coop::protocol::kMaxPlayers; ++player) {
        if ((unfightable >> player & 1u) != 0) {
            continue;
        }
        const auto at = CoopPuppet::FightCandidatePlace(player);
        if (at && CoopBossAim::Distance(*at, boss_at) <= CoopBossAim::kAreaM) {
            return true;
        }
    }
    return false;
}

bool IsHitReaction(std::string_view animation) { return animation.find("Damage") != std::string_view::npos; }

}  // namespace CoopBossDown
