// SPDX-License-Identifier: GPL-3.0-or-later
// boss-group-hits, Koume and Kotake: who has sent a beam back at them. Only a beam sent back hurts them and they have
// no openings, so CoopBossGroup's count per opening does not fit. The rule: the first sister does not fall before half
// of the players up in the room (rounded up) have each sent a beam back, the last one not before everyone has. A beam
// at either sister counts for both.
//
// Until then a beam still hits and stuns her, she only keeps 1 life. Her moves are the game's own: she goes on
// attacking, and the server lets her go at the players who are still to do it (server/boss_parts.hpp, `group_wait`).
// Every game keeps the count (component 48 on the sisters' samples), so a new owner goes on with it.
#ifndef COOP_BOSS_SISTERS_HOLD_H
#define COOP_BOSS_SISTERS_HOLD_H

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopBossSistersHold {

// The two are one fight: 0 Koume, 1 Kotake. nullopt: another actor.
std::optional<std::size_t> IndexOf(std::string_view boss);

inline constexpr std::uint64_t kSwallowMs = 500;  // a hit that took no life was a beam: her Life step cut it this lately
// She must never become unkillable (a player with no Mirror Shield, or who stands idle): kept at 1 life this long with
// nobody new sending a beam back, she may fall.
inline constexpr std::uint64_t kIdleMs = 90'000;

// A body at full life is a new fight, unless the other sister was read hurt this lately (we just came in).
inline constexpr std::uint64_t kSameFightMs = 1'000;

class Hold {
public:
    struct Look {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool ours = false;
        bool on = false;            // this fight has the multiplayer changes
        std::uint16_t players = 0;  // who is up in the room now: bit n - 1, player n
    };
    // The object walk, each time.
    void See(std::string_view boss, const Look& look, std::uint64_t now_ms);
    // `player` hit her: in her owner's game anyone (by DAMAGE), in every game its own Link.
    void Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms);
    // The owner's Life step: what a sum of `hurt` may take from `life`.
    std::int32_t Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, std::uint64_t now_ms);
    // The sisters whose Life step is limited now (0: none). Any thread.
    std::uint64_t Guarded(std::size_t sister) const { return guarded_[sister].load(std::memory_order_acquire); }

    std::optional<coop::protocol::BossGroup> Out(std::string_view boss) const;  // component 48
    void In(std::string_view boss, const coop::protocol::BossGroup& in);
    std::vector<std::string> TakeLines();  // banner notices
    void Forget();

private:
    struct Sister {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool ours = false;
        std::uint64_t seen_ms = 0;    // her last reading
        bool over = false;            // kIdleMs went by: she may fall
        std::uint64_t low_ms = 0;     // since when she is kept at 1 life (0: she is not)
        std::uint64_t cut_ms = 0;     // when her Life step last took less than the beam's
    };
    bool Last(std::size_t sister) const;  // the other one has fallen
    bool Met(std::size_t sister) const;
    void Say();
    mutable std::mutex mutex_;
    std::array<Sister, 2> sisters_{};
    std::array<std::atomic<std::uint64_t>, 2> guarded_{};
    bool on_ = false;
    std::uint16_t players_ = 0;
    std::uint16_t done_ = 0;
    std::uint64_t new_ms_ = 0;  // when someone new was last counted
    std::uint16_t said_done_ = 0;
    bool said_last_ = false;
    std::vector<std::string> lines_;
};

Hold& TheHold();

}  // namespace CoopBossSistersHold

#endif
