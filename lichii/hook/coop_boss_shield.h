// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// fix-twinrova-0140: Twinrova's battle manager and the players' Mirror Shields (docs/dungeons-boss.md, "Mirror Shield
// state"). Phase 1 of the sisters' fight moves on when the manager's AI query QueryKotakeKoumeGetBattleTargetMirrorShieldState
// sees its target's Mirror Shield charge and fire. One manager decides for every game (row 222: the boss owner's,
// coop_boss_orders.h), and it reads the shield of the actor it targets in ITS game: the owner's own Link, or another
// player's copy there, whose shield never charged (the beam hit that player's real shield, in their game). So the
// sisters circled in their runprovoke forever after the first blast (player log 20261209-060645).
//
// Each player sends their Link's state (PLAYER_SAMPLE component 11, coop/host/mirror_shield.hpp); the game's one reader
// of it, main+0x3062350, runs in wrap HOS_COOP_WRAP_BOSS_SHIELD (hookshot/src/hos_coop_boss_shield.h, v3 patch 0083,
// patches-v4 0037). At phase 1, when the target is another player's copy, its answer is that player's carried state.
// Our own Link and every other actor keep the game's own answer.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "coop/protocol/messages.hpp"

namespace CoopBossShield {

inline constexpr std::size_t kNumbers = std::size_t{coop::protocol::kMaxPlayers} + 1;

// Each player's newest carried state, by player number (1-16). Set by the network thread, read by the game's AI
// threads in the wrap: atomics only, nothing allocated, no lock.
class Table {
public:
    // A sample without the component (an older build, or no Link read) forgets the player's state: their copy then
    // keeps the game's own answer, as before.
    void Set(std::uint8_t number, std::optional<std::uint32_t> state) {
        if (number == 0 || number >= kNumbers) return;
        auto& e = entries_[number];
        e.state.store(state.value_or(0), std::memory_order_relaxed);
        e.has.store(state.has_value(), std::memory_order_release);
    }
    std::optional<std::uint32_t> Get(std::uint8_t number) const {
        if (number == 0 || number >= kNumbers) return std::nullopt;
        const auto& e = entries_[number];
        if (!e.has.load(std::memory_order_acquire)) return std::nullopt;
        return e.state.load(std::memory_order_relaxed);
    }
    void Clear() {
        for (auto& e : entries_) e.has.store(false, std::memory_order_release);
    }

private:
    struct Entry {
        std::atomic<bool> has{false};
        std::atomic<std::uint32_t> state{0};
    };
    std::array<Entry, kNumbers> entries_{};
};

inline Table& TheTable() {
    static Table table;
    return table;
}

// The wrap's phase-1 answer for a target that is player `copy`'s copy (0: not a copy: our Link, an enemy, a failed
// read): their carried state, else the game's own `game`.
inline std::uint32_t Answer(const Table& t, std::uint8_t copy, std::uint32_t game) {
    if (copy == 0) return game;
    return t.Get(copy).value_or(game);
}

// For the log (one line per change, coop_hookshot.cpp): who the manager asks about and what it is told.
struct Seen {
    std::uint8_t copy = 0;     // 0 our Link or another actor
    bool ours = false;         // the target is our own Link
    std::uint32_t answer = 0;  // what the query got
    bool operator==(const Seen&) const = default;
};
inline std::uint64_t Pack(const Seen& s) {
    return (std::uint64_t{1} << 63) | (std::uint64_t{s.ours} << 40) | (std::uint64_t{s.copy} << 32) | s.answer;
}

}  // namespace CoopBossShield
