// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage: Momentum (design-trial-momentum-0153). Pure: tests/lichii/rogue_momentum_test.cpp.
//
// A base rule of every run, no pick: an evasive move of our Link (roll, side hop, back flip, jump strike) begun within
// kNearM of a living enemy gives +1 level (0 .. kTop); kDecayMs without one takes 1; an enemy's hit that took life takes
// all of it. The level makes every effect timer of the picks shorter (kPermille, one more factor of
// CoopRogueEffectsLink::Mods beside Zora's Haste).
//
// - The moves are read from the command Link's own animation plays (CoopPuppet::Director::PlayingCommand / PlayingFrame:
//   the readers the puppets and forms use); nothing is written into the game.
// - The clock is the class's own: it stands while the feed is frozen (a menu, an event, a load, the party's pause), so a
//   level never runs out behind a pick screen.
// - Each game owns its own Link's level; it dies with the run (another run id, a form, downed: 0).
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace CoopRogueMomentum {

inline constexpr int kTop = 5;
inline constexpr float kNearM = 6.0f;              // CHOICE (design 3)
inline constexpr std::uint64_t kDecayMs = 4000;    // CHOICE (design 3): one level every so long without a move
inline constexpr std::uint64_t kMoveGapMs = 400;   // CHOICE (design 3): two moves closer than this count once
inline constexpr std::uint64_t kStepMostMs = 250;  // a longer gap between two steps (a stall) counts as this
// Every effect timer x this at levels 0 .. kTop (thousandths).
inline constexpr std::array<std::uint32_t, kTop + 1> kPermille{1000, 970, 940, 910, 880, 850};
// Zora's Haste x Momentum never goes under this.
inline constexpr std::uint32_t kTimerFloorPermille = 500;
// ... and a ward's period never under this: Nayru's Ward L5 (3 s every 12 s) stays up at most 40 % of the time (the
// balance sheet's rule 4, tests/lichii/rogue_balance_test.cpp).
inline constexpr std::uint32_t kWardFloorPermille = 625;

constexpr std::uint32_t PermilleOf(int level) {
    return kPermille[static_cast<std::size_t>(std::clamp(level, 0, kTop))];
}
// The two factors together. The floor stops Momentum only: a Haste already under it stays as it is.
constexpr std::uint32_t Capped(std::uint32_t haste_permille, std::uint32_t momentum_permille,
                               std::uint32_t floor = kTimerFloorPermille) {
    const auto both =
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(haste_permille) * momentum_permille / 1000);
    return std::max(both, std::min(haste_permille, floor));
}

// The evasive moves by the command that plays. A jump strike is one move over its CutJumpSt / CutJumpEd; the landings
// (SideStepLand, CutJumpLand) are no move.
enum class Move : std::uint8_t { none, roll, side_hop, back_flip, jump_strike };
Move MoveOf(std::string_view command);

struct Feed {
    std::uint64_t now_ms = 0;
    std::optional<std::string_view> command = std::nullopt;  // what our Link plays (none: not read)
    std::optional<float> frame = std::nullopt;               // ... and its frame
    std::uint32_t hits = 0;                                  // enemy hits that took life since the last step
    bool frozen = false;                                     // the clock stands, no move counts
    bool off = false;                                        // no Momentum now (a form, downed): 0
};

class Momentum {
public:
    // The nearest living enemy (m; none: no enemy), asked only when a move begins.
    using Nearest = std::function<std::optional<float>()>;
    // Once a frame in a run's waves. The level now.
    int Step(const Feed& feed, const Nearest& nearest);
    void Reset() { *this = Momentum{}; }
    int Level() const { return level_; }
    // The last step saw a move begin (which), and it gave Momentum: the log's line.
    Move Began() const { return began_; }
    bool Counted() const { return counted_; }

private:
    int level_ = 0;
    std::uint64_t clock_ = 0;
    std::optional<std::uint64_t> last_ms_;     // the last step's now_ms
    std::uint64_t kept_at_ = 0;                // the clock of the last counted move or decay
    std::optional<std::uint64_t> counted_at_;  // the clock of the last counted move
    Move move_ = Move::none;                   // what played at the last read
    std::optional<float> frame_;
    Move began_ = Move::none;
    bool counted_ = false;
};

}  // namespace CoopRogueMomentum
