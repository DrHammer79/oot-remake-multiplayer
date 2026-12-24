// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// larvae-targets-2 (run NEXT2-204): a boss's small enemy (CoopBossAim::SharedHelper: Gohma's larvae, King Dodongo's
// babies) keeps the player our share gives it.
//
// Their AI chooses again and again: EnemyCommonTargetSearchAndSetModule (its update main+0x837f80 -> main+0x838170) takes
// the best actor it perceives and writes it into Target slot 0 with main+0x88eb10 (x0 the slot, x1 the perceived actor's
// data; whose data it is: ChosenActor below). Our ActorLink::Set put the shared-out player in, the AI's next choice wrote the nearest Link
// over it, and the gate leaves the game's own choice alone for kGateDwellUs: the whole brood ran at the nearest player.
//
// The choice itself is answered (Hookshot wrap 21, patches-v4 0101, hos_coop_target_set.h): while such a slot holds the
// player our share gives it, a write of ANOTHER PLAYER into it is not run. Every other write runs as shipped: a slot
// that is not a shared helper's, another target than a player (the bomb a baby eats), the same player again, a slot that
// does not hold our player (yet, or no more: the actor gone), and every write once the hold is over. When a share
// changes, `want` changes with it in the same frame, so the player it had is held no more.
//
// Over: a helper not handed in this frame (dead, unloaded, no player to give: all down, away or gone), nobody else here,
// a forget, and by itself kValidUs after the last Update (the steering stopped, whatever the reason). Solo: one load.
//
// Threads: ONE writer (Steer, the calc thread, once a frame). Readers: any game thread, loads only. A slot is written want
// first, address last (release); a reader pairs them the other way. A row reused in one frame may let one write pass or
// refuse one more; the next frame is right again.
//
// LICHII_COOP_TARGET_HOLD=0: never refuses (the old path, for comparison only).

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "coop_boss_watch.h"  // SlotLinkActor

namespace CoopTargetHold {

// Run NEXT268 (the write was asked 3202 times and refused never): data+0xd0 is not the actor. It is the game's perceived
// object: its id at +0x10 (main+0x88eb10 stores it at slot+0xd0), and the actor behind an ActorLink in it: main+0x88eb10
// hands object+0x200 to main+0x37ad80, which reads the record at +0x10 and the generation at +0x18 of that.
inline constexpr std::uint64_t kDataObject = 0xd0;               // u64 (hos_coop_target_set.h's HOS_COOP_TARGET_SET_ACTOR)
inline constexpr std::uint64_t kObjectLinkRecord = 0x210;        // u64
inline constexpr std::uint64_t kObjectLinkGeneration = 0x218;    // u32, -1 none

// The actor the game is about to write, from main+0x88eb10's x1. 0: none, gone or not readable.
template <class Read>
std::uint64_t ChosenActor(std::uint64_t data, Read&& read) {
    std::uint64_t object = 0, record = 0;
    std::uint32_t generation = 0;
    if (!read(data + kDataObject, &object, sizeof object) || object == 0 ||
        !read(object + kObjectLinkRecord, &record, sizeof record) ||
        !read(object + kObjectLinkGeneration, &generation, sizeof generation)) {
        return 0;
    }
    return CoopBossWatch::SlotLinkActor(CoopBossWatch::aim_addr::kKindActor, record, generation, read).value_or(0);
}

inline constexpr std::uint64_t kValidUs = 500'000;

struct Entry {
    std::uint64_t slot = 0;  // the helper's Target slot 0 (main+0x88eb10's x0)
    std::uint64_t want = 0;  // the actor our share gives it (our Link or a player's copy)
};

class Table {
public:
    static constexpr std::size_t kSlots = 32;
    static constexpr std::size_t kPlayers = 40;  // our Link and two bodies of each other player

    // Writer: this frame's helpers and every player's body here. Returns how many are held; past kSlots none is.
    std::size_t Update(std::span<const Entry> entries, std::span<const std::uint64_t> players, std::uint64_t now_us) {
        std::size_t n = 0;
        for (const Entry& e : entries) {
            if (e.slot == 0 || e.want == 0 || n == kSlots) continue;
            if (slot_[n].load(std::memory_order_relaxed) != e.slot) slot_[n].store(0, std::memory_order_release);
            want_[n].store(e.want, std::memory_order_release);
            slot_[n].store(e.slot, std::memory_order_release);
            ++n;
        }
        for (std::size_t i = n; i < kSlots; ++i) slot_[i].store(0, std::memory_order_release);
        for (std::size_t i = 0; i < kPlayers; ++i) {
            players_[i].store(i < players.size() ? players[i] : 0, std::memory_order_release);
        }
        stamp_.store(now_us, std::memory_order_release);
        count_.store(n, std::memory_order_release);
        return n;
    }
    void Clear() {
        count_.store(0, std::memory_order_release);
        for (auto& s : slot_) s.store(0, std::memory_order_release);
    }

    // Any game thread, at the write's wrap: true = do not run it. `chosen` the actor the game is about to write, `caller`
    // its return address (main+), `holds` reads the actor the slot holds now (0: none, or its actor is gone): asked last.
    template <class Holds>
    bool Refuse(std::uint64_t slot, std::uint64_t chosen, std::uint64_t now_us, std::uint64_t caller, Holds&& holds) {
        if (Count() == 0 || !on_.load(std::memory_order_relaxed) || slot == 0 || chosen == 0) return false;
        for (std::size_t i = 0; i < kSlots; ++i) {
            if (slot_[i].load(std::memory_order_acquire) != slot) continue;
            const std::uint64_t want = want_[i].load(std::memory_order_acquire);
            const std::uint64_t stamp = stamp_.load(std::memory_order_acquire);
            if (now_us > stamp && now_us - stamp > kValidUs) return false;
            if (chosen == want) return false;
            if (!Player(chosen)) {
                no_player_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            if (holds() != want) {
                not_ours_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            caller_.store(caller, std::memory_order_relaxed);
            refused_.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        return false;
    }

    std::size_t Count() const { return count_.load(std::memory_order_acquire); }
    std::uint64_t Refused() const { return refused_.load(std::memory_order_relaxed); }
    // Writes into a held helper's slot let through: the choice is no player; the slot did not hold our player.
    std::uint64_t NoPlayer() const { return no_player_.load(std::memory_order_relaxed); }
    std::uint64_t NotOurs() const { return not_ours_.load(std::memory_order_relaxed); }
    std::uint64_t LastCaller() const { return caller_.load(std::memory_order_relaxed); }
    void SetOn(bool on) { on_.store(on, std::memory_order_relaxed); }
    bool On() const { return on_.load(std::memory_order_relaxed); }

private:
    bool Player(std::uint64_t actor) const {
        return std::any_of(players_.begin(), players_.end(),
                           [actor](const auto& p) { return p.load(std::memory_order_acquire) == actor; });
    }

    std::array<std::atomic<std::uint64_t>, kSlots> slot_{};
    std::array<std::atomic<std::uint64_t>, kSlots> want_{};
    std::array<std::atomic<std::uint64_t>, kPlayers> players_{};
    std::atomic<std::uint64_t> stamp_{0};
    std::atomic<std::size_t> count_{0};
    std::atomic<std::uint64_t> refused_{0};
    std::atomic<std::uint64_t> no_player_{0}, not_ours_{0};
    std::atomic<std::uint64_t> caller_{0};
    std::atomic<bool> on_{false};  // (on when the game has the wrap: SetBossOrders)
};

inline Table& TheTable() {
    static Table table;
    return table;
}

}  // namespace CoopTargetHold
