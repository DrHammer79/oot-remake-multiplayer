// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// design-sync-all-0152 S6: what another player did once (a sound, an effect, a break, a sign hit, a grass cut, a door,
// a sword wave, a sound of an enemy it owns) is shown when that player is drawn at the moment it happened, not when its
// message comes: in the first frame whose shown time, now - CoopShowDelay::Us(player), has reached the message's time_us.
//
// No time (0: an unsynced clock, a kept or replayed change) plays at once, and so does all that waits of that player
// before it (an effect's end never passes its start). Nothing waits longer than kMaxWaitUs or behind kMaxWaiting
// others: it plays then, it is never dropped. What decides the game (a taken key, a lock, a one-time holder, the
// puzzle hits, damage, death, PvP) never comes here.
//
// LICHII_COOP_EVENTS_TIMED=0: off, everything plays on arrival as before. Off by default, for the tests of other parts;
// the game turns it on.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <utility>
#include <vector>

#include "coop/protocol/messages/base.hpp"
#include "coop_show_delay.h"

namespace CoopShownQueue {

inline constexpr std::size_t kMaxWaiting = 64;          // per player
inline constexpr std::uint64_t kMaxWaitUs = 600'000;    // presence's longest show delay
// The objects' share step comes every 33 ms: what falls due before the middle of the way to its next one is taken now,
// so it shows at most half a step early or late.
inline constexpr std::uint64_t kWalkLeadUs = 33'333 / 2;

inline std::atomic<bool>& OnCell() {
    static std::atomic<bool> on{false};
    return on;
}
inline void SetOn(bool on) { OnCell().store(on, std::memory_order_relaxed); }
inline bool On() { return OnCell().load(std::memory_order_relaxed); }

// The server time the puppets are drawn for, for the threads that have only the steady clock: their Publish sets both
// once a frame (server 0: no session or no clock yet, everything plays at once).
struct Clock {
    std::atomic<std::uint64_t> offset_us{0};  // server - steady, wrapping
    std::atomic<bool> set{false};
};
inline Clock& TheClock() {
    static Clock clock;
    return clock;
}
inline void SetClock(std::uint64_t server_now_us, std::uint64_t steady_us) {
    TheClock().offset_us.store(server_now_us - steady_us, std::memory_order_relaxed);
    TheClock().set.store(server_now_us != 0, std::memory_order_release);
}
// Server time at `steady_us`; 0: not known.
inline std::uint64_t NowUs(std::uint64_t steady_us) {
    return TheClock().set.load(std::memory_order_acquire)
               ? steady_us + TheClock().offset_us.load(std::memory_order_relaxed)
               : 0;
}

// Whether what `player` did at `time_us`, heard at `got_us`, is shown at `now_us` (all server time).
inline bool Due(std::uint8_t player, std::uint64_t time_us, std::uint64_t got_us, std::uint64_t now_us,
                std::uint64_t lead_us = 0) {
    if (!On() || time_us == 0 || player == 0 || now_us == 0 || got_us == 0) return true;
    const std::uint64_t apart = now_us > got_us ? now_us - got_us : got_us - now_us;  // (a clock set back: at once)
    return apart >= kMaxWaitUs || time_us + CoopShowDelay::Us(player) <= now_us + lead_us;
}

// The waiting events of every player, each player's in the order they happened. Not locked: its user's mutex.
template <class What>
class Queue {
public:
    void Push(std::uint8_t player, std::uint64_t time_us, std::uint64_t now_us, What what) {
        auto& line = lines_[player < lines_.size() ? player : 0];
        auto at = line.end();
        if (time_us != 0) {
            while (at != line.begin() && std::prev(at)->time_us > time_us) --at;
        }
        line.insert(at, Item{player, time_us, now_us, std::move(what)});
        if (line.size() > kMaxWaiting) line[line.size() - kMaxWaiting - 1].time_us = 0;  // the oldest play at the next Take
    }

    // What is shown now, taken out.
    std::vector<What> Take(std::uint64_t now_us, std::uint64_t lead_us = 0) {
        std::vector<What> out;
        for (auto& line : lines_) {
            std::size_t n = line.size();
            while (n != 0 && !Due(line[n - 1].player, line[n - 1].time_us, line[n - 1].got_us, now_us, lead_us)) --n;
            for (; n != 0; --n) {  // the last one due, and all before it
                out.push_back(std::move(line.front().what));
                line.pop_front();
            }
        }
        return out;
    }

    void Forget(std::uint8_t player) {
        if (player < lines_.size()) lines_[player].clear();
    }
    void Clear() {
        for (auto& line : lines_) line.clear();
    }
    std::size_t Waiting() const {
        std::size_t n = 0;
        for (const auto& line : lines_) n += line.size();
        return n;
    }

private:
    struct Item {
        std::uint8_t player = 0;
        std::uint64_t time_us = 0;
        std::uint64_t got_us = 0;
        What what{};
    };
    std::array<std::deque<Item>, coop::protocol::kMaxPlayers + 1> lines_{};
};

} // namespace CoopShownQueue
