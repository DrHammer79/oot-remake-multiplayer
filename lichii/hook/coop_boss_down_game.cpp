// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down_game.h"

#include <cstdint>
#include <map>
#include <optional>

#include "coop_boss_aim.h"
#include "coop_boss_down.h"
#include "coop_dbno_game.h"
#include "coop_hv_mode.h"
#include "coop_hv_side_game.h"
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

std::uint16_t PlayersUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link,
                            const std::map<std::uint8_t, coop::protocol::Vec3>* sent) {
    const auto place_of = [sent](std::uint8_t p) -> std::optional<coop::protocol::Vec3> {
        if (sent == nullptr) return CoopPuppet::FightCandidatePlace(p);
        const auto it = sent->find(p);
        return it != sent->end() ? std::optional(it->second) : std::nullopt;
    };
    std::map<std::uint8_t, coop::protocol::Vec3> places;
    const std::uint32_t unfightable = CoopPuppet::UnfightablePlayers();
    std::uint32_t out = 0;
    const std::uint8_t self = CoopBossAim::TheBoard().Self();
    const bool sides = CoopHvMode::InForce().on;
    for (std::uint8_t p = 1; p <= coop::protocol::kMaxPlayers; ++p) {
        // (By place and not from the aim's candidates: Morpha's leave the swimmers out.)
        if (const auto at = p == self ? our_link : place_of(p)) places.emplace(p, *at);
        const bool up = p == self ? CoopDbno::OurState() == CoopDbno::State::up : (unfightable >> p & 1u) == 0;
        const bool villain = sides && (p == self ? CoopHvSideGame::MySide() : CoopHvSideGame::SideOf(p)) ==
                                          coop::protocol::HvSide::villain;
        if (!up || villain) out |= 1u << p;
    }
    return UpNear(boss_at, places, out);
}

bool IsHitReaction(std::string_view animation) { return animation.find("Damage") != std::string_view::npos; }

}  // namespace CoopBossDown
