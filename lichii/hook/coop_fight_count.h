// SPDX-License-Identifier: GPL-3.0-or-later
//
// How many players are in our game's fight, for the enemy files of a randomizer seed (docs/objects.md, "The fight's
// player count"). An enemy file may add a move that is chosen only when the game's own Int flag
// Squadala_FightPlayerCount (default 1, never saved) is 2 or more. Each game writes its own number and sends it to
// nobody: only an enemy's owner's AI choice reaches the others, as for every move. A game whose data has no such flag
// (every game without those files) is never written to.
//
// The count is 1 unless we are in a session with another player, the multiplayer switch is on (SetMultiplayer), the
// host's option "Multiplayer fights" was on when the fight began (FightOption), this is no race and no Trial of Courage
// (GroupFights), our Link is up, and we own an enemy whose fight is on or stand in a boss room whose boss is alive. Then it is 1 + every
// other player who is up in our scene and within kNearM of one of those enemies, or in that boss room. One who stops
// counting is kept for kKeepUs, so the number does not flap at the edge.
// Plain logic: tested in tests/lichii/fight_count_test.cpp; coop_objects.cpp's walk gives the places and the flag.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopFightCount {

inline constexpr std::string_view kFlag = "Squadala_FightPlayerCount";
inline constexpr std::uint32_t kFlagHash = 0x5cb77799;  // murmur3_32(kFlag, 0)
inline constexpr float kNearM = 40.0f;                    // as CoopObjects::kEncounterNearM
inline constexpr std::uint64_t kKeepUs = 3'000'000;

// The multiplayer switch of the enemy files (any thread; on by default). Off: the count stays 1, so no move that needs
// a second player is ever chosen; the files are the same either way.
inline std::atomic<bool>& TheMultiplayer() {
    static std::atomic<bool> on{true};
    return on;
}
inline void SetMultiplayer(bool on) { TheMultiplayer().store(on, std::memory_order_release); }
inline bool Multiplayer() { return TheMultiplayer().load(std::memory_order_acquire); }

struct Other {
    std::uint8_t number = 0;
    bool up = false;  // in our scene by fresh samples, alive, not downed, not in a load
    std::optional<coop::protocol::Vec3> at = std::nullopt;
    bool in_boss_room = false;  // in the room Input::in_boss_room is about
};

struct Input {
    std::uint64_t now_us = 0;  // a steady clock
    bool multiplayer = true;
    bool self_up = false;                            // our Link is there, alive and not downed
    std::vector<coop::protocol::Vec3> fights = {};  // where the enemies we fight stand
    bool in_boss_room = false;                       // our Link is in a boss room whose boss is alive
    std::vector<Other> others = {};                  // every other player of the session
};

class Counter {
public:
    int Count(const Input& in) {
        if (!in.multiplayer || !in.self_up || in.others.empty() || (in.fights.empty() && !in.in_boss_room)) {
            Reset();
            return 1;
        }
        for (const Other& o : in.others) {
            if (o.number != 0 && o.number < last_.size() && InFight(in, o)) {
                last_[o.number] = in.now_us;
            }
        }
        int count = 1;
        for (std::optional<std::uint64_t>& last : last_) {
            if (!last) {
                continue;
            }
            if (in.now_us < *last || in.now_us - *last >= kKeepUs) {
                last.reset();
                continue;
            }
            ++count;
        }
        return std::min(count, static_cast<int>(coop::protocol::kMaxPlayers));
    }
    // Another scene or no session: nobody is kept.
    void Reset() { last_.fill(std::nullopt); }

private:
    static bool InFight(const Input& in, const Other& o) {
        if (!o.up) {
            return false;
        }
        if (in.in_boss_room && o.in_boss_room) {
            return true;
        }
        return o.at && std::any_of(in.fights.begin(), in.fights.end(), [&o](const coop::protocol::Vec3& f) {
            float d2 = 0.0f;
            for (std::size_t i = 0; i < 3; ++i) {
                const float d = (*o.at)[i] - f[i];
                d2 += d * d;
            }
            return d2 <= kNearM * kNearM;
        });
    }
    // By player number: when they last counted.
    std::array<std::optional<std::uint64_t>, coop::protocol::kMaxPlayers + 1> last_{};
};

// Race mode: the others are seen, but each plays its own fight. A Trial's waves have rules of their own. Both keep the
// game's own moves, as CoopEnhance::ForFight's fights do.
constexpr bool GroupFights(bool race, bool trial) { return !race && !trial; }

// The host's option "Multiplayer fights" (coop_enhance.h) for the count: a fight keeps the value it began with, a change
// counts from the next one.
class FightOption {
public:
    // Each walk: the option now, whether our Link is up, whether a fight is on. The value to count with.
    bool Keep(bool option, bool self_up, bool fighting) {
        if (!kept_ || (self_up && !fighting)) {
            kept_ = option;
        }
        return *kept_;
    }
    void Reset() { kept_.reset(); }  // another scene, or the session's end

private:
    std::optional<bool> kept_;
};

// Puts the count into the game's flag: only when it differs, and only where the flag exists.
class Writer {
public:
    enum class Did : std::uint8_t { nothing, wrote, busy, absent };

    // `get()` the flag now (nothing: not in this game's data), `set(n)` a queued write (false: busy, tried again on the
    // next call).
    template <typename Get, typename Set>
    Did Write(int count, Get&& get, Set&& set) {
        const std::optional<std::int32_t> now = get();
        if (!now) {
            return Did::absent;
        }
        if (*now == count) {
            raised_ = count != 1;
            return Did::nothing;
        }
        if (!set(count)) {
            raised_ = true;  // (whatever it holds, it is not the count asked for)
            return Did::busy;
        }
        raised_ = count != 1;
        return Did::wrote;
    }
    // Whether the flag may still hold another number than 1: the session's end owes it a 1.
    bool Raised() const { return raised_; }

private:
    bool raised_ = false;
};

}  // namespace CoopFightCount
