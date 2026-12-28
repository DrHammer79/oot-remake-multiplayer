// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit-rest: what the limit per down (coop_boss_down.h) asks the running game for the bosses with no rally.
#ifndef COOP_BOSS_DOWN_GAME_H
#define COOP_BOSS_DOWN_GAME_H

#include <cstdint>
#include <optional>
#include <string_view>

#include "coop/protocol/messages.hpp"
#include "coop_boss_down.h"

namespace CoopBossDown {

// Another player who is not down is near him (CoopBossAim::kAreaM, as the rally counts them). Every game can tell,
// the boss's owner or not, and a swimmer counts too.
bool AnotherUpNear(const coop::protocol::Vec3& boss_at);
// Everyone who is up near him, our Link too and a Villain not: bit n - 1, player n.
std::uint16_t PlayersUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link);
// The same, with each one's reason for the log.
Near WhoIsUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link);
// The animation of a hit he takes (a "Damage" one).
bool IsHitReaction(std::string_view animation);

}  // namespace CoopBossDown

#endif
