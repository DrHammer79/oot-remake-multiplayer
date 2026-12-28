// SPDX-License-Identifier: GPL-3.0-or-later
// Fire rings in boss fights: the hook's side. The rules are coop_boss_rings.h's.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_boss_watch.h"

namespace coop::net {
struct Event;
}
namespace coop::host {
class Session;
}

namespace CoopBossRings {

// The network thread: BOSS_RING, and a connection that came or went.
void OnEvent(const coop::net::Event& event);
// CoopBoss's frame, each new objects walk: the bosses as it read them (none in solo: no walk is shared there).
void NoteWalk(const std::vector<CoopBossWatch::Read>& reads, const std::optional<std::string>& scene);
// The hook's frame. `session` null: co-op idle, nothing is done.
void Frame(const std::optional<std::string>& scene, const std::optional<coop::protocol::Vec3>& position,
           bool event_running, coop::host::Session* session, std::uint64_t server_now_us);

// Any thread: the middles of the rings there now (coop_ganon_helpers.h: none comes in one).
std::vector<coop::protocol::Vec3> Here();

}  // namespace CoopBossRings
