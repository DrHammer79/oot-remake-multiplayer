// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// How late each other player's game is drawn (player report #37), the same
// for everything that player sends: its puppet's place (coop/presence,
// show_delay.hpp, where the delay is figured from its samples' ages), its
// pose (CoopPose::Track) and the enemies it owns (CoopObjects::Sync). The
// puppets' Collect writes it every frame; the others read it. Before a
// player's first frame, or for player 0: the floor (FloorUs: 60 ms since
// interactions-smooth P6, LICHII_COOP_SHOW_DELAY_MS; coop/presence
// floor_from_ms), never under it.
//
// design-sync-all-0152 S1: ONE delay per player. With it on, everything of a player is drawn for the same moment,
// now - Us(player): body, held things, shots, moved things, enemies. What those need goes INTO that one delay
// (coop_copy_delay.h Table::Need, Stream here; CollectShown gives it to Presence), so none has a floor of its own.
// LICHII_COOP_ONE_DELAY=0: off, each with its own floor as before (BehindUs).

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

#include "coop/presence/show_delay.hpp"
#include "coop/protocol/messages/base.hpp"

namespace CoopShowDelay {

inline constexpr std::uint64_t kFloorUs = coop::presence::kLanFloorUs;  // the default floor (was 100'000)

// The floor in use: the session's Settings::show_delay_us (coop_hook sets both from LICHII_COOP_SHOW_DELAY_MS).
inline std::atomic<std::uint64_t>& FloorCell() {
    static std::atomic<std::uint64_t> floor{kFloorUs};
    return floor;
}
inline void SetFloor(std::uint64_t floor_us) { FloorCell().store(floor_us, std::memory_order_relaxed); }
inline std::uint64_t FloorUs() { return FloorCell().load(std::memory_order_relaxed); }

inline std::array<std::atomic<std::uint64_t>, coop::protocol::kMaxPlayers + 1>& Table() {
    static std::array<std::atomic<std::uint64_t>, coop::protocol::kMaxPlayers + 1> table{};
    return table;
}

inline void Set(std::uint8_t player, std::uint64_t delay_us) {
    if (player != 0 && player < Table().size()) {
        Table()[player].store(delay_us, std::memory_order_relaxed);
    }
}

inline std::uint64_t Us(std::uint8_t player) {
    const std::uint64_t floor = FloorUs();
    if (player == 0 || player >= Table().size()) return floor;
    const std::uint64_t d = Table()[player].load(std::memory_order_relaxed);
    return d < floor ? floor : d;
}

// The game turns it on (LICHII_COOP_ONE_DELAY); off by default, for the tests of other parts.
inline std::atomic<bool>& OneCell() {
    static std::atomic<bool> on{false};
    return on;
}
inline void SetOne(bool on) { OneCell().store(on, std::memory_order_relaxed); }
inline bool One() { return OneCell().load(std::memory_order_relaxed); }

// How late a thing of `player` is drawn: its one delay; `old_floor_us` only holds with that off.
inline std::uint64_t BehindUs(std::uint8_t player, std::uint64_t old_floor_us) {
    return One() ? Us(player) : std::max(old_floor_us, Us(player));
}

// Things a player moves (coop_world.cpp) come at a wider step than its own samples: the widest step of the last
// kNeedUs, which its delay must cover. A wider gap than kStepGapUs is a rest or a loss, no step.
inline constexpr std::uint64_t kNeedUs = 2'000'000;
inline constexpr std::uint64_t kStepGapUs = 100'000;
struct StepCell {
    std::atomic<std::uint64_t> step_us{0}, at_us{0};
};
inline std::array<StepCell, coop::protocol::kMaxPlayers + 1>& Steps() {
    static std::array<StepCell, coop::protocol::kMaxPlayers + 1> steps{};
    return steps;
}
// `at_us` is no more than kNeedUs from `now_us` (a clock set back counts as long ago).
inline bool Lately(std::uint64_t at_us, std::uint64_t now_us) {
    return at_us != 0 && (now_us > at_us ? now_us - at_us : at_us - now_us) <= kNeedUs;
}
inline std::uint64_t StepUs(std::uint8_t player, std::uint64_t now_us) {
    if (player == 0 || player >= Steps().size()) return 0;
    const StepCell& c = Steps()[player];
    return Lately(c.at_us.load(std::memory_order_relaxed), now_us) ? c.step_us.load(std::memory_order_relaxed) : 0;
}
inline void Stream(std::uint8_t player, std::uint64_t step_us, std::uint64_t now_us) {
    if (player == 0 || player >= Steps().size() || step_us == 0 || step_us > kStepGapUs) return;
    if (step_us < StepUs(player, now_us)) return;
    Steps()[player].step_us.store(step_us, std::memory_order_relaxed);
    Steps()[player].at_us.store(now_us, std::memory_order_relaxed);
}

} // namespace CoopShowDelay
