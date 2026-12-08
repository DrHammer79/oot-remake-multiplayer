// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains (docs/heroes-villains.md "The spirit's movement"), the pure part: when the spirit goes to a Hero,
// the hop button, what a fall costs it (nothing) and which doors its A may open. No game: the glue (MVP step 3, not
// built) feeds each frame in, ends the form on `release`, moves our Link with CoopTeleport::Beside(hop_to) and writes
// `set_life` back. The spirit is our real Link, so the game's walls and floors hold it as they do Link.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "coop_dbno.h"

namespace CoopHvSpirit {

inline constexpr std::uint64_t kHoldMs = 500;    // the leaving press still held this long: also hop to a Hero
inline constexpr std::uint64_t kRetryMs = 2000;  // a move refused or failed (the Hero is busy): again after this
inline constexpr float kBesideM = 8.0f;          // this near a Hero in our scene, a spirit is beside one already

struct Input {
    std::uint64_t now_ms = 0;
    bool villain = false;    // our side, with the mode on
    bool formed = false;     // in an enemy
    bool free = false;       // can be moved now: our Link in the game, no event, menu, load or trip under way
    bool button = false;     // the forms button (left stick pressed in), as held
    bool thrown_out = false; // one frame: the enemy we were in died
    bool void_out = false;   // one frame: our Link fell out of the world
    std::optional<std::int32_t> life;  // our Link's
    // How the last move asked went, once known (CoopTeleport::TakeRespawnMove).
    std::optional<bool> moved;
    std::uint32_t hop_wait_ms = 0;     // the host's "Wait between hops" (hv_hop_s)
    // The Heroes only (the caller leaves the Villains out).
    std::span<const CoopDbno::Teammate> heroes;
    std::optional<std::string> scene;
    CoopDbno::Vec3 position{};
    std::optional<coop::protocol::Age> age;
};

struct Output {
    bool release = false;       // leave the enemy now
    std::uint8_t hop_to = 0;    // move our Link beside this player now (0: nobody)
    std::uint32_t wait_ms = 0;  // the hop button was pressed during the wait: how long is left (for the banner)
    std::optional<std::int32_t> set_life;  // put our Link's life back to this
};

class Spirit {
public:
    Output Step(const Input& in);
    // The Hero we last went to (0: none).
    std::uint8_t At() const { return at_; }

private:
    bool was_villain_ = false;
    bool was_button_ = false;
    bool to_nearest_ = false;   // owed: a move to the nearest Hero (we start beside one)
    bool asked_auto_ = false;   // the move under way is such a one
    std::optional<std::uint64_t> hold_since_;  // the press that left the enemy is still down
    std::uint64_t retry_at_ = 0;
    std::optional<std::uint64_t> hopped_at_;   // the last hop: the wait runs from it
    std::optional<std::int32_t> held_life_;
    std::uint8_t at_ = 0;
};

// Whether a spirit's A reaches the game, by what the game says A would do (CoopEnemyForms::action): a plain door or
// shutter, a climb or a crawl. `locked`: a chain lock (Obj_DoorChainLock_*, small key, boss key or a shop's night
// lock) is on the door we face; `boss_door`: it is a boss's door. Never a talk, a chest, a lift or an event's door,
// and never a roll (no prompt), so a spirit uses no key and breaks nothing.
bool AReachesGame(std::uint32_t do_action, bool locked, bool boss_door);

}  // namespace CoopHvSpirit
