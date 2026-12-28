// SPDX-License-Identifier: GPL-3.0-or-later
//
// The "Look there" ping in the game (coop_ping.h): the pad press, what it points at, the value out and in, Navi's
// call, and the balloons the module shows (hookshot/src/coop_hookshot.cpp NativeTags).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Core {
class System;
}

namespace CoopPing {

// The pad hook (hos_coop_pad): returns what the game gets. Any thread.
// `blocked`: a game menu is up.
std::uint64_t OnPad(std::uint64_t buttons, bool blocked);

// The present thread, once a frame, after CoopModData::Frame. `main_base` 0 or no scene: nothing to point at.
void Frame(Core::System& system, std::uint64_t main_base, const std::optional<std::string>& scene,
           const std::optional<std::array<float, 3>>& link_position, bool event);

// One balloon to show now. `actor` 0: at `at` (already raised); else over that actor, `height` above its place, and
// at `at` when the actor is not there. Any thread.
struct Balloon {
    std::uint8_t player = 0;
    std::uint8_t seq = 0;
    std::string text;
    std::array<float, 3> at{};
    std::uint64_t actor = 0;
    float height = 0.0f;
};
std::vector<Balloon> Balloons();

}  // namespace CoopPing
