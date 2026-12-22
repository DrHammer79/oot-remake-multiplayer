// SPDX-License-Identifier: GPL-3.0-or-later
// Barinade's jellyfish go at different players (docs/boss-multiplayer.md): as he spins he throws his jellyfish out at
// the one player he aims at. In a fight played together with the host's Enhancement option on, each jellyfish gets the
// direction and distance of a player of its own. Who runs him, and how a jellyfish dies, stays as it was.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

namespace CoopBarinadeSpin {

inline constexpr std::string_view kBarinade = "Enemy_DungeonBoss_Barinade";
inline constexpr std::uint8_t kBarinadeRoom = 2;  // CoopBoss::Rooms(): his room
struct Spot {
    std::uint8_t player = 0;
    float x = 0, y = 0, z = 0;
};
// What the game works out once per spin step for the player he goes at, and every jellyfish reads: the level direction
// from him to that player, and how far that is.
struct Aim {
    float x = 0, y = 0, z = 0, distance = 0;
};
// The aim at the `index`th jellyfish's player: they are dealt round the players in turn. None (the game's own) without
// two players to share between, or with that player right on him.
std::optional<Aim> AimOf(const std::vector<Spot>& players, std::int32_t index, float boss_x, float boss_z);

// The players his jellyfish are dealt to: set by the object walk, read on the game's worker threads.
class Spin {
public:
    void Set(std::vector<Spot> players);  // in the order of their numbers, so every game deals alike; under two: off
    std::optional<Aim> For(std::int32_t index, float boss_x, float boss_z) const;
    bool On() const { return on_.load(std::memory_order_relaxed); }

private:
    std::atomic<bool> on_{false};
    mutable std::mutex mutex_;
    std::vector<Spot> players_;
};
Spin& TheSpin();

}  // namespace CoopBarinadeSpin
