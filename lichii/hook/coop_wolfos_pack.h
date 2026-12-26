// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wolfos in a multiplayer fight (docs/boss-multiplayer.md, "Wolfos: howl and flank"): one of a pack stands and howls at
// the player, and a second later another of the pack jumps behind that player. A hit on the howler calls it off. Solo,
// the option off (CoopEnhance::ForFight), one player there or one Wolfos: never.
//
// Both are the Wolfos' own moves, asked where its AI asks for one of its own: the wrap of the game's action request
// (main+0xc08f0) turns the ask into Provoke (Wolfos.action.Provoke.module: it turns to its target and plays
// 'Intimidation') or Jump (Wolfos.action.Jump.module: it lands at the ask's first place). Only in the game that runs the
// pack and before the ask is recorded, so the copies play the same moves the usual way: no message of its own.
//
// Threads: the objects walk (Walk) and the wrap (On, any game thread) take one lock. No game code. Tests:
// tests/lichii/wolfos_pack_test.cpp.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

namespace CoopWolfosPack {

using Point = std::array<float, 3>;

inline constexpr std::string_view kHowl = "Intimidation";  // the AS command its Provoke plays

// The game's action verbs.
namespace verb {
inline constexpr std::int32_t kJump = 13;
inline constexpr std::int32_t kProvoke = 80;
}  // namespace verb

bool Is(std::string_view name);         // a Wolfos or a White Wolfos
bool Replaces(std::int32_t verb);       // one of its fight moves: never a reaction, its appearing or its way home

inline constexpr std::uint64_t kFirstMs = 6'000;     // from the fight's start to the first howl
inline constexpr std::uint64_t kGapMs = 20'000;      // from the end of one to the next
inline constexpr std::uint64_t kHowlWaitMs = 6'000;  // its Provoke stands up to 4 s before the howl; later: given up
inline constexpr std::uint64_t kTellMs = 1'000;      // from the howl's start to the jump
inline constexpr std::uint64_t kHowlMs = 2'500;      // the howler stands at most this long from the howl's start
inline constexpr std::uint64_t kFindMs = 2'000;      // no jumper or no ground by then: no flank
inline constexpr std::uint64_t kJumpMs = 2'500;      // a jump's longest time
inline constexpr float kReachM = 12.0f;              // the howler to the player
inline constexpr float kJumpLeastM = 3.0f;           // the jump's length: the game's own MinTravelDistance ...
inline constexpr float kJumpMostM = 10.0f;           // ... and MaxTravelDistance
inline constexpr float kBehindM = 2.5f;              // behind the player, seen from the howler
inline constexpr float kGroundM = 1.2f;              // a place somebody stood on is this near the landing
inline constexpr std::uint64_t kSteadyMs = 600;       // ground: its height was steady this long (the slow top of a jump is shorter)
inline constexpr float kMaxClimbMps = 2.5f;          // ... no faster up or down than this
inline constexpr float kStepM = 0.8f;                // ... and no higher or lower than this from the player

struct Wolf {
    std::uint64_t id = 0;
    std::uint64_t bsa = 0;
    Point at{};
    std::int32_t life = 0;
    bool attacking = false;
    bool howling = false;  // plays kHowl now
};

enum class Said : std::uint8_t { none, howl, flank, hit, no_howl, no_flank, over };
std::string_view SaidName(Said s);

class Pack {
public:
    struct Answer {
        bool play = false;   // false: its own ask goes on
        bool start = false;  // the move begins with this ask
        std::int32_t verb = 0;
        Point place{};
    };

    // Once a frame: the Wolfos this game runs, near each other (a dead one: the howler only); the player they fight (nothing: down, away or in
    // an event) and whether the group's moves are on.
    void Walk(bool on, const std::vector<Wolf>& wolves, const std::optional<Point>& player, std::uint64_t now_ms);
    // An ask of the main slot. `running` its move now, `finished` that move has ended by itself.
    Answer On(std::uint64_t bsa, std::int32_t verb, bool reaction, std::int32_t running, bool finished,
              std::uint64_t now_ms);
    // What happened since the last call (one line of the log each).
    Said Take();
    std::uint64_t Howler() const;
    std::uint64_t Jumper() const;
    bool Any() const { return any_.load(std::memory_order_acquire); }
    void Reset();

private:
    enum class Phase : std::uint8_t { idle, howl, flank };
    void End(Said why, std::uint64_t now_ms);
    std::optional<Point> Landing(const Point& howler, const Point& player) const;

    mutable std::mutex mutex_;
    std::atomic<bool> any_{false};
    Phase phase_ = Phase::idle;
    std::vector<Wolf> wolves_;
    Point player_{};
    void Stood(std::uint64_t who, const Point& at, std::uint64_t now_ms);

    struct Feet {
        Point at{};
        std::uint64_t ms = 0;
        std::uint64_t since_ms = 0;  // its height is steady since
    };
    std::map<std::uint64_t, Feet> feet_;  // by id, 0: the player
    std::deque<Point> ground_;  // where the player and the Wolfos have stood or walked, never in the air
    std::uint64_t next_ms_ = 0;
    std::uint64_t since_ms_ = 0;     // this phase
    std::uint64_t howl_ms_ = 0;      // the howl's start, 0: not yet
    std::uint64_t howler_ = 0;       // ids
    std::uint64_t jumper_ = 0;
    std::int32_t howler_life_ = 0;
    std::optional<Point> landing_;
    bool asked_ = false;             // the howler's Provoke was asked
    bool howled_ = false;            // its Provoke is over: its own asks go on
    bool jumped_ = false;            // the jumper's Jump was asked
    bool jumping_ = false;           // ... and ran
    std::deque<Said> said_;
};

Pack& ThePack();

}  // namespace CoopWolfosPack
