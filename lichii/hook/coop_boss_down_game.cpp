// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down_game.h"

#include <cstdint>
#include <optional>

#include "coop_boss.h"
#include "coop_boss_aim.h"
#include "coop_enhance_game.h"
#include "coop_puppet.h"

namespace CoopBossDown {
namespace {

// The boss room, or for Ganon, who has none, an id of his name (FNV-1a; the server keeps it per scene).
CoopEnhance::Key KeyOf(std::string_view boss) {
    for (const CoopBoss::Room& room : CoopBoss::Rooms()) {
        if (room.boss == boss) {
            return {CoopEnhance::Kind::boss_room, room.index};
        }
    }
    std::uint64_t id = 0xcbf29ce484222325;
    for (const char c : boss) {
        id = (id ^ static_cast<std::uint8_t>(c)) * 0x100000001b3;
    }
    return {CoopEnhance::Kind::enemy, id};
}

}  // namespace

bool RestChanges(std::string_view boss, bool down) {
    const CoopEnhance::Key key = KeyOf(boss);
    if (!down || (key.kind == CoopEnhance::Kind::boss_room && !CoopBoss::Fighting())) {
        return false;
    }
    // (Ganon: everyone in his scene counts, the server never takes more than are there)
    return CoopEnhance::ForFight(key, coop::protocol::kMaxPlayers).on;
}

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
