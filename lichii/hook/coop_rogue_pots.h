// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage: the run's pots (design-trial-pots-and-drops-0153 phase 1, on design-trial-six-merge-0153): a few of
// the game's own pots stand in the arena, come back every third wave, and some hold a supply for whoever broke them.
//
//   who       The run's owner makes the pots (the prop helper, coop_rogue_prop_game.h: shared, so every game has a real
//             one, breaks it, lifts it and throws it). It sees one go and who broke it, and says what was in it in the
//             run's "pots" value (docs/protocol.md). The breaker's game makes the supply there, by its own player's need,
//             as the game's own pot drops are each player's own.
//   when      Wave 1 and every third after (4, 7, ...); one that falls on a boss wave waits for the next. Only the pots
//             that are gone are made again, at fresh places.
//   where     The arena's floor markers when it has enough of them, else the learned floor points too; off the players and
//             off every other prop.
// Pure but for the props it is handed: no emulator code. hookshot/src/coop_rogue_pots_game.cpp runs it as a feature of
// the run. Test: tests/lichii/rogue_pots_test.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop_rogue_grants.h"
#include "coop_rogue_prop.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_run.h"

namespace CoopRoguePots {

using CoopRogueProp::Marker;
using CoopRogueProp::Point;

// ---- the numbers ----
inline constexpr std::size_t kPotsRoom = 4;      // a sealed room
inline constexpr std::size_t kPotsField = 8;     // a circle in the field
inline constexpr unsigned kRefillEvery = 3;
inline constexpr unsigned kSupplyPct = 60;       // the others hold nothing
inline constexpr float kOffPlayerM = 6.0f;       // no pot comes nearer to a player
inline constexpr float kFieldInM = 45.0f;        // of the circle's middle
inline constexpr float kDropM = 0.5f;            // made this far up, it settles by its own physics
// The design's NP3: a pot made by name rolls no drop of the game's own (as the run's enemies), so the supply is ours.
// Should the game roll one after all, false leaves it the only one.
inline constexpr bool kOurSupply = true;

// What was in a pot. The value goes over the wire: 2 to 4 are phase 2's power drops, nothing in this game.
enum class Content : std::uint8_t { nothing = 0, supply = 1, fairy = 2, flash = 3, ember = 4 };

// The wave the set standing in 'wave' was due at (never a boss wave); 0: none yet.
unsigned SetOf(unsigned wave);
Content ContentOf(std::uint64_t seed, unsigned set, std::size_t pot);

struct Ground {
    std::span<const Marker> floor{};   // the arena's markers first, then the learned points
    std::size_t table = 0;             // how many are markers
    std::span<const Point> players{};
    float centre_x = 0.0f, centre_z = 0.0f;
    bool circle = false;
};
// At most 'n' places in an order the seed and the set give; the same input, the same places.
std::vector<Point> PotPlaces(std::uint64_t seed, unsigned set, const Ground& ground, CoopRogueProp::Places taken,
                             std::size_t n);

// The actor of the supply this player needs most: a heart when hurt, magic, then the ammo he has the least of that he
// can use at his age. "": he needs nothing.
std::string_view SupplyFor(const CoopRogueGrants::Stock& stock);

// ---- the "pots" value, after the head ----
inline constexpr std::size_t kBody = 20;
inline constexpr std::size_t kEvents = 3;
struct Broken {
    std::uint8_t seq = 0;   // 1 to 255 and round again; 0: none
    std::uint8_t pot = 0;
    std::uint8_t by = 0;
    Content content = Content::nothing;
    bool operator==(const Broken&) const = default;
};
struct Wire {
    std::uint16_t set = 0;       // the wave its set was made for
    std::uint8_t made = 0;       // pots of the set
    std::uint16_t broken = 0;    // a bit a pot
    std::uint8_t powers = 0;     // phase 2: power drops left in the set
    std::uint8_t seq = 0;        // the newest event
    std::array<Broken, kEvents> events{};
    bool operator==(const Wire&) const = default;
};
std::vector<std::uint8_t> PackBody(const Wire& w);
std::optional<Wire> UnpackBody(std::span<const std::uint8_t> body);
// Whether event 'seq' is newer than 'last' (0: before the first).
bool Newer(std::uint8_t seq, std::uint8_t last);

// ---- one game's side of the run's pots ----
struct Frame {
    CoopRogue::RunInfo run{};
    bool owner = false;
    bool in_arena = false;
    bool session = false;
    bool props = true;             // every game in the run knows the props
    std::uint8_t self = 0;         // our player number (solo: 0)
    bool can_take = true;          // our Link is up and in no form
    std::uint64_t now_ms = 0;
    std::optional<CoopRogueGrants::Stock> stock{};   // nothing: not read yet
    std::vector<Point> mates{};    // the other players drawn here
    std::size_t table = 0;         // the arena's markers in the look's floor
    bool circle = false;
    float centre_x = 0.0f, centre_z = 0.0f;
};

class Pots {
public:
    static constexpr std::uint64_t kPlaceEveryMs = 500;   // a pot with no free place is tried again
    static constexpr std::uint64_t kWordMs = 1000;        // (a session) the sync's word on who broke it, at the latest
    static constexpr std::uint64_t kFallenMs = 5000;      // where a pot last stood is remembered
    static constexpr std::uint64_t kOweMs = 4000;         // a supply that could not be made at once
    // An event stays in the value this long at least: a value goes out about once a second when every key has one.
    static constexpr std::uint64_t kEventMs = 1200;

    // Each frame of the run. The lines are for the log.
    std::vector<std::string> Step(CoopRoguePropGame::Props& props, const Frame& f);
    std::vector<std::uint8_t> Pack() const { return wire_.set == 0 ? std::vector<std::uint8_t>{} : PackBody(wire_); }
    // The owner's value as a guest has it; empty: cleared.
    void OnValue(std::span<const std::uint8_t> body);
    // The run is ours from here: what stands and the last value go on.
    void TakeOver() { adopt_ = true; }
    void End();

    unsigned BrokenByMe() const { return by_me_; }   // in this run

private:
    enum class Is : std::uint8_t { gone, wanted, asked, stands, left };
    struct Slot {
        Is is = Is::gone;
        std::uint64_t key = 0;       // the prop helper's (0: one handed to us)
        std::uint64_t address = 0;
        unsigned set = 0;            // the set it was made for: its content goes by it
        std::uint64_t left_ms = 0;
        bool again = false;          // left, and a refill came before the word on who broke it
    };
    struct Fallen {
        Point at{};
        std::uint64_t ms = 0;
    };

    void Watch(const std::vector<CoopRoguePropGame::Shared>& standing, std::uint64_t now);
    void Own(CoopRoguePropGame::Props& props, const std::vector<CoopRoguePropGame::Shared>& standing, const Frame& f,
             std::vector<std::string>& lines);
    void Adopt(CoopRoguePropGame::Props& props, const std::vector<CoopRoguePropGame::Shared>& standing);
    void Refill(const Frame& f, std::vector<std::string>& lines);
    void Place(CoopRoguePropGame::Props& props, const Frame& f);
    // A pot of ours is gone; by whom ('known'), or nobody can say.
    void Settle(std::size_t i, std::uint8_t by, bool known, const Frame& f, std::vector<std::string>& lines);
    void Tell(std::uint64_t now);
    void Take(Content content, std::uint64_t now);
    void Give(CoopRoguePropGame::Props& props, const Frame& f, std::vector<std::string>& lines);

    Wire wire_{};                    // ours, or the owner's as last heard
    std::vector<Slot> slots_{};      // the owner's
    std::array<std::uint64_t, kEvents> told_ms_{};
    std::deque<Broken> untold_{};    // events that wait for room in the value
    std::vector<Broken> heard_{};    // a guest: new ones, for the next step
    bool heard_any_ = false;         // a value was heard: what comes after it is news
    bool adopt_ = false;
    std::uint64_t place_ms_ = 0;
    std::map<std::uint64_t, Point> stood_{};   // the pots of the last step
    std::vector<Fallen> fallen_{};
    std::vector<std::uint64_t> owed_{};        // supplies to make for our Link: since when
    unsigned by_me_ = 0;
};

}  // namespace CoopRoguePots
