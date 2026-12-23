// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage (code prefix rogue): the arena shrines (coord reports/design-design-trial-arena-shrines-0153.md, as
// changed by reports/design-trial-six-merge-0153.md). Pure: tests/lichii/rogue_shrine_test.cpp.
//
// From wave 3 a lit torch stands far off in the arena. Whoever stands by it while the horde comes fills it (faster
// together); full, it goes out and every player of the run has one small blessing for the rest of the run.
//
// - A shrine is run state, not an actor: the run's owner keeps it (Shrines: Up at a wave edge, Step each frame) and sends
//   the whole of it (Pack; key "shrine" of mod "coop.trial"). Every game makes its own local torch at the sent place.
// - A blessing is a count of the run, never an event: a joiner, a rejoiner, a seat and a new owner have it by reading it.
// - The clock is the run's own (RunInfo::elapsed_ms): it stands while a pick's pause holds the world, and so do they.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop_rogue_effects_link.h"  // Bonus
#include "coop_rogue_prop.h"

namespace CoopRogueShrine {

using Point = CoopRogueProp::Point;
using Marker = CoopRogueProp::Marker;

// The value is its place in the wire's levels and a shrine's kind, so it never changes. stride: kept for later (out of
// this version: its cap is 0, so none comes up and a sent level does nothing).
enum class Boon : std::uint8_t { power = 0, guard = 1, haste = 2, stride = 3, vigor = 4 };
inline constexpr std::size_t kBoons = 5;
using Levels = std::array<std::uint8_t, kBoons>;

// The numbers (CHOICE, design 3.1; tuned only here).
struct BoonRow {
    const char* name;      // "Shrine of Power" is one line of text (kTitles)
    const char* title;
    const char* gain;      // one level, in words
    std::uint8_t cap = 0;  // the most levels a run gives
};
inline constexpr std::array<BoonRow, kBoons> kRows{{
    {"Power", "Shrine of Power", "hits +6 %", 5},
    {"Guard", "Shrine of Guard", "damage taken -5 %", 5},
    {"Haste", "Shrine of Haste", "abilities 4 % faster", 5},
    {"Stride", "Shrine of Stride", "", 0},
    {"Vigor", "Shrine of Vigor", "+1 heart", 3},
}};
inline constexpr std::uint32_t kMightPct = 6;
inline constexpr std::uint32_t kGuardPct = 5;
inline constexpr std::uint32_t kHastePermille = 40;
inline constexpr std::int32_t kVigorQuarters = 4;

inline constexpr unsigned kEveryWaves = 3;          // waves 3, 6, 9 ... but no boss wave
inline constexpr std::size_t kMost = 3;             // standing at once (the wire, the props' cap)
inline constexpr std::uint32_t kFullMs = 8000;      // one player's time inside
inline constexpr std::uint32_t kHoldMs = 3000;      // nobody inside: the charge holds this long, then falls
inline constexpr float kInsideM = 3.5f;             // flat
inline constexpr float kInsideStepM = 3.0f;         // up or down
inline constexpr std::uint32_t kMorePermille = 500; // each player more adds this to the rate ...
inline constexpr std::uint32_t kRateMost = 2500;    // ... up to this
inline constexpr float kSealedOffM = 6.0f;          // a room: at least this far from every player
inline constexpr float kFieldOffM = 25.0f;          // a circle arena: the same
inline constexpr float kFieldApartM = 20.0f;        // ... and from another shrine
inline constexpr float kEdgeInM = 8.0f;             // ... and this far inside the circle
inline constexpr float kNearLineM = 15.0f;          // the HUD names a shrine from here
inline constexpr std::uint32_t kStepMostMs = 1000;  // a longer gap between two steps (a mirror's correction) is this

struct Shrine {
    std::uint8_t serial = 0;  // its number in the run (SerialOf)
    Boon boon = Boon::power;
    std::uint8_t inside = 0;  // players in it now
    std::uint32_t charge_ms = 0;
    std::uint32_t empty_ms = 0;  // nobody inside for so long (not on the wire)
    Point at{};
};

// What the whole of it makes of our Link's numbers.
CoopRogueEffectsLink::Bonus BonusOf(const Levels& levels);
std::uint32_t RateOf(unsigned inside);  // thousandths; 0: nobody
bool ShrineWave(unsigned wave);         // 3, 6, 9 ..., never a boss wave
unsigned HowMany(bool circle, unsigned party);
// The number of the i-th shrine of a wave: the same in every game, so a new owner needs no counter. Never 0.
std::uint8_t SerialOf(unsigned wave, unsigned i);

// Where a set may stand.
struct Ground {
    std::span<const Marker> floor{};    // the arena's markers, then the learned points
    std::span<const Point> players{};   // everyone standing
    float centre_x = 0.0f, centre_z = 0.0f;
    float r_m = 0.0f;                   // a circle arena's radius; 0: a room
    std::function<bool(const Point&)> free{};  // no other prop is too near
    bool Circle() const { return r_m > 0.0f; }
};
// The floor point whose nearest player is the farthest; nothing: no point keeps the rules.
std::optional<Point> PickPlace(const Ground& ground, std::span<const Shrine> standing);

struct Done {
    Shrine shrine{};
    std::uint8_t players = 0;  // inside at the end (a reader: the last heard)
    std::uint8_t level = 0;    // the boon's level now
};

class Shrines {
public:
    // ---- the owner ----
    // A wave of shrines: the last set's leave, a new one comes up. How many did.
    std::size_t Up(std::uint64_t seed, unsigned wave, unsigned party, const Ground& ground);
    // Who stands inside, each frame before Step.
    void Count(std::span<const Point> players);
    // ---- the owner and a reader ----
    // The charges run on to 'clock_ms', the run's clock. The owner's full ones are taken off and their boon is given
    // (returned); a reader's stay just short of full until the owner says so.
    std::vector<Done> Step(std::uint32_t clock_ms, bool owner);
    void Clear() { up_.clear(); }           // the standing ones go; the blessings stay
    void Reset() { *this = Shrines{}; }     // another run
    // ---- the wire (the body after the head) ----
    std::vector<std::uint8_t> Pack() const;  // empty: nothing to say yet
    // A reader's: the owner's state in place of ours. The blessings that grew since; the first value of a run gives none
    // (a joiner's are not news). False body: nothing changes.
    std::vector<Done> Take(std::span<const std::uint8_t> body);

    const std::vector<Shrine>& Standing() const { return up_; }
    const Levels& Given() const { return levels_; }
    unsigned Total() const;  // the feats' and the result's number
    bool Heard() const { return heard_; }

private:
    Levels levels_{};
    std::vector<Shrine> up_;
    std::optional<std::uint32_t> clock_;
    bool heard_ = false;
};
inline constexpr std::size_t kLeastBody = 6;
inline constexpr std::size_t kShrineBytes = 10;

unsigned PercentOf(const Shrine& s);  // 0 to 99 while it stands
// The one the HUD names for a Link at 'link': the nearest within kNearLineM, else the fullest with any charge.
const Shrine* ForLine(std::span<const Shrine> standing, const std::optional<Point>& link);

}  // namespace CoopRogueShrine
