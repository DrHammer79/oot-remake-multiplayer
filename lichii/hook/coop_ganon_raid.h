// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ganon as a raid boss: every number that grows with the players, in one place (docs/boss-multiplayer.md, "More hits
// with more players"). Only in a multiplayer fight; alone the fight is the game's own.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace CoopGanonRaid {

struct Row {
    std::uint16_t life_pct = 100;  // his life counts as this percent, on top of what Difficulty makes of it
    std::int32_t open_life = 10;   // one opening of his tail takes at most this much of it (of 36)
};
// 2 players to 16. The share makes at least 4 downs with 2 to 4 players, 5 with 5 to 8, 6 with more; a group that
// does not take it within an opening's time (coop_boss_tail.h open_ms) needs more of them.
inline constexpr std::array<Row, 15> kRows{{{200, 9}, {220, 9}, {240, 9}, {250, 8}, {260, 8},
                                            {270, 8}, {280, 8}, {285, 6}, {290, 6}, {295, 6},
                                            {300, 6}, {305, 6}, {310, 6}, {315, 6}, {320, 6}}};

// The row for `players` in his fight; fewer than 2: the game's own life.
constexpr Row For(unsigned players) {
    return players < 2 ? Row{} : kRows[std::min<std::size_t>(players - 2, kRows.size() - 1)];
}
// The players the fight counts for: all of them, or with "Scale with players" off at most 2.
constexpr unsigned Counted(unsigned players, bool scales) { return scales ? players : std::min(players, 2u); }

// The players his fight counts for now (0: none); the object walk writes it.
inline std::atomic<unsigned>& ThePlayers() {
    static std::atomic<unsigned> players{0};
    return players;
}

}  // namespace CoopGanonRaid
