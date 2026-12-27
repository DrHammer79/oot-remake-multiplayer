// SPDX-License-Identifier: GPL-3.0-or-later
//
// The "Look there" ping (docs/play-online.md "Ping"): the pure part (no network, no game, no clock of its own;
// tests/lichii/ping_test.cpp). The glue is coop_ping_game.h.
//
// A ping is one value of the data channel (MOD_DATA, mod id "coop.ping", key "at"): the place, the shared object id
// when the target is a shared object, never an actor address. The sender clears the value when the balloon ends.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages/objects.hpp"

namespace CoopPing {

inline constexpr std::string_view kModId = "coop.ping";  // co-op's own (CoopRogueWire::OwnId refuses it to mods)
inline constexpr std::string_view kKey = "at";
inline constexpr std::uint64_t kShowMs = 5000;   // how long the balloon stays
inline constexpr std::uint64_t kEveryMs = 2000;  // one ping per this long
inline constexpr float kActorHeight = 1.5f;      // world units over a target's place
inline constexpr float kSpotHeight = 2.0f;       // over our own Link's place
inline constexpr std::size_t kMaxText = 48;      // a label's text (coop_mod_api.h label_set)
inline constexpr std::size_t kBytes = 29;

struct Ping {
    std::uint8_t seq = 0;     // so that the same place pinged again is a new value
    bool on_actor = false;    // a target, not the sender's own spot
    bool danger = false;      // the target is an enemy
    std::optional<coop::protocol::ObjectId> object;  // the target, when it is a shared object
    std::uint32_t scene = 0;  // a hash of the sender's scene: shown only in the same one
    std::array<float, 3> at{};
    bool operator==(const Ping&) const = default;
};
std::vector<std::uint8_t> Encode(const Ping& ping);
// nullopt: not our bytes (length, version, or a place that is not finite).
std::optional<Ping> Decode(std::span<const std::uint8_t> bytes);

// The balloon's text, "<name>: here!" or "<name>: danger!", at most kMaxText bytes (the name cut at a UTF-8 boundary).
std::string Text(std::string_view name, bool danger);

// The pad: ZL held and a fresh press of the ping button (the stick press that is not the forms button). A press we
// take is kept from the game until it is let go; anything else passes as it came.
class PadRule {
public:
    struct Out {
        std::uint64_t buttons = 0;  // what the game gets
        bool ping = false;          // true on the one read the press is taken
    };
    // `allowed`: in a session with someone else, in play. `other_bits`: held, the press is not ours (the forms
    // button: both sticks in is the randomizer's chord).
    Out Step(std::uint64_t buttons, std::uint64_t zl_bit, std::uint64_t ping_bit, std::uint64_t other_bits,
             bool allowed);

private:
    bool held_ = false;  // the ping button at the last read
    bool ours_ = false;  // this hold is kept from the game
};

// One ping per kEveryMs.
class Limiter {
public:
    bool Allow(std::uint64_t now_ms);

private:
    std::optional<std::uint64_t> last_;
};

// The pings to show, one a player (a newer one replaces it).
class Board {
public:
    struct Shown {
        std::uint8_t player = 0;
        Ping ping;
    };
    // Player `player`'s value as it is now (empty: none). A new value starts its kShowMs; true then.
    bool Note(std::uint8_t player, std::span<const std::uint8_t> value, std::uint64_t now_ms);
    // Our own ping, started now.
    void Own(std::uint8_t player, const Ping& ping, std::uint64_t now_ms);
    // The ones still on, in `scene`, by player number. Players not in `present` are forgotten.
    std::vector<Shown> Live(std::uint64_t now_ms, std::uint32_t scene, std::span<const std::uint8_t> present);
    // Nothing is shown any more; what was seen is kept, so a value the sender still holds is not a new ping (a load).
    void Clear() {
        for (auto& [player, e] : entries_) e.ping.reset();
    }

private:
    struct Entry {
        std::vector<std::uint8_t> value;
        std::optional<Ping> ping;
        std::uint64_t until = 0;
    };
    std::map<std::uint8_t, Entry> entries_;
};

}  // namespace CoopPing
