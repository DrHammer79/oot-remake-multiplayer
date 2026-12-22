// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_barinade_spin.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace CoopBarinadeSpin {

std::optional<Aim> AimOf(const std::vector<Spot>& players, std::int32_t index, float boss_x, float boss_z) {
    if (players.size() < 2 || index < 0) {
        return std::nullopt;
    }
    const Spot& p = players[static_cast<std::size_t>(index) % players.size()];
    const float dx = p.x - boss_x, dz = p.z - boss_z;
    const float distance = std::sqrt(dx * dx + dz * dz);
    if (!std::isfinite(distance) || distance < 0.01f) {
        return std::nullopt;
    }
    return Aim{dx / distance, 0.0f, dz / distance, distance};
}

void Spin::Set(std::vector<Spot> players) {
    std::sort(players.begin(), players.end(), [](const Spot& a, const Spot& b) { return a.player < b.player; });
    const bool on = players.size() >= 2;
    if (!on && !On()) {
        return;
    }
    std::lock_guard lock(mutex_);
    players_ = std::move(players);
    on_.store(on, std::memory_order_relaxed);
}

std::optional<Aim> Spin::For(std::int32_t index, float boss_x, float boss_z) const {
    if (!On()) {
        return std::nullopt;
    }
    std::lock_guard lock(mutex_);
    return AimOf(players_, index, boss_x, boss_z);
}

Spin& TheSpin() {
    static Spin spin;
    return spin;
}

}  // namespace CoopBarinadeSpin
