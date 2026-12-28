// SPDX-License-Identifier: GPL-3.0-or-later
// boss-group-hits, Koume and Kotake: who has sent a beam back at them. Only a beam sent back hurts them and they have
// no openings, so CoopBossGroup's count per opening does not fit. The rule: no sister falls before half of the players
// up in the room (rounded up) have each sent a beam back. Two steps: until the first falls (a beam at either sister
// counts), then the count starts again for the last one. twinrova-everyone: the last one waits for EVERY such player,
// with no give-up count. A player counts only while up in the room and owning the Mirror Shield (Look::players).
//
// Until then a beam still hits and stuns her, she only keeps 1 life. Her moves are the game's own: she goes on
// attacking, and the server lets her go at the players who are still to do it (server/boss_parts.hpp, `group_wait`).
// Every game keeps the count (component 52 on the sisters' samples), so a new owner goes on with it.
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

#include "coop_boss_group.h"
#include "coop/protocol/messages.hpp"

namespace CoopBossSistersHold {

// The two are one fight: 0 Koume, 1 Kotake. nullopt: another actor.
std::optional<std::size_t> IndexOf(std::string_view boss);

inline constexpr std::uint64_t kSwallowMs = 500;  // a hit that took no life was a beam: her Life step cut it this lately
// No time lets a player off who is up in the room (no idle rule, the host kicks), but this many beams cut in a row with
// nobody new do (CoopBossGroup::kLetOffTries says why). Cuts this near in time are one beam's.
inline constexpr int kLetOffBeams = 6;
inline constexpr std::uint64_t kOneBeamMs = 1000;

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
        std::uint16_t players = 0;  // who is up in the room now and owns the Mirror Shield: bit n - 1, player n
        bool stopped = false;       // our game is paused or plays an event
        std::uint16_t paused = 0;   // owners who only have a menu up: whoever counted goes on counting
        std::string who{};          // for the log: why each player counts or not
    };
    // The object walk, each time.
    void See(std::string_view boss, const Look& look, std::uint64_t now_ms);
    // `player` hit her: in her owner's game anyone (by DAMAGE), in every game its own Link.
    void Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms);
    // The owner's Life step: what a sum of `hurt` may take from `life`.
    std::int32_t Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, std::uint64_t now_ms);
    // The sisters whose Life step is limited now (0: none). Any thread.
    std::uint64_t Guarded(std::size_t sister) const { return guarded_[sister].load(std::memory_order_acquire); }

    std::optional<coop::protocol::BossGroup> Out(std::string_view boss) const;  // component 52
    void In(std::string_view boss, const coop::protocol::BossGroup& in);
    std::vector<std::string> TakeLines();  // banner notices
    std::vector<std::string> TakeLog();    // log lines
    void Forget();

private:
    struct Sister {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool ours = false;
        std::uint64_t seen_ms = 0;    // her last reading
        std::uint64_t cut_ms = 0;     // when her Life step last took less than the beam's
    };
    bool Fallen(std::size_t sister) const { return sisters_[sister].actor != 0 && sisters_[sister].life <= 0; }
    bool Met() const;
    void NextStep();  // one has fallen: the count starts again
    void Say();
    mutable std::mutex mutex_;
    std::array<Sister, 2> sisters_{};
    std::array<std::atomic<std::uint64_t>, 2> guarded_{};
    bool on_ = false;
    std::uint16_t players_ = 0;
    std::uint16_t done_ = 0;
    int cuts_ = 0;  // beams cut since the last new player's
    CoopBossGroup::IdleClock idle_;
    std::uint8_t step_ = 1;  // 1: both stand, 2: one has fallen (component 52 `opening`)
    std::uint16_t said_done_ = 0;
    std::string who_;
    std::uint32_t who_lines_ = 0;
    std::vector<std::string> lines_;
    std::vector<std::string> log_;
};

Hold& TheHold();

}  // namespace CoopBossSistersHold

#endif
