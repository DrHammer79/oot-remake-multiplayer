// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mini-bosses and strong enemies against a group: how many of them, how long
// they recover after an attack, how fast an Iron Knuckle walks. Every number is
// in this file. No game code: tested in tests/lichii/miniboss_scale_test.cpp.
//
// The number of players is the one CoopEnhance::ForFight gave when the fight
// started: the downed count, and nobody who joins or leaves changes it.

#pragma once

#include <algorithm>

namespace CoopMinibossScale {

inline constexpr unsigned kPlayersPerEnemy = 5;    // one more enemy for every five players begun
inline constexpr unsigned kRecoveryStep = 15;      // points less for each further player per enemy
inline constexpr unsigned kRecoveryFloor = 40;     // never under this, in percent
inline constexpr unsigned kShortestFrames = 30;    // no wait is made shorter than this: the game's own after a parry
inline constexpr unsigned kKnuckleSpeedStep = 15;  // points of walking speed for each further player
inline constexpr unsigned kKnuckleSpeedCap = 200;  // never over this, in percent

// The enemies of a fight. placed: what the game put there (never fewer). room: the most the place
// holds. others: what Difficulty makes of it (0: it leaves them as placed); the larger wins, no sum.
constexpr unsigned Enemies(unsigned players, unsigned placed, unsigned room, unsigned others = 0) {
    const unsigned wanted = (std::max(players, 1u) + kPlayersPerEnemy - 1) / kPlayersPerEnemy;
    return std::max({placed, others, std::min(wanted, room), 1u});
}

// Recovery after an attack, in percent of the game's own.
constexpr unsigned RecoveryPercent(unsigned players, unsigned enemies) {
    enemies = std::max(enemies, 1u);
    if (players <= enemies) {
        return 100;
    }
    const unsigned less = kRecoveryStep * (players - enemies) / enemies;
    return less >= 100 - kRecoveryFloor ? kRecoveryFloor : 100 - less;
}

// The same in frames. shortest: the least time a player needs to hit back. A recovery that is
// shorter than that in the game itself stays as it is.
constexpr unsigned RecoveryFrames(unsigned own, unsigned percent, unsigned shortest) {
    return std::max(own * std::min(percent, 100u) / 100, std::min(own, shortest));
}

// Iron Knuckles and Nabooru: walking speed only, in percent of the game's own.
constexpr unsigned KnuckleSpeedPercent(unsigned players) {
    return std::min(100 + kKnuckleSpeedStep * (std::max(players, 1u) - 1), kKnuckleSpeedCap);
}

}  // namespace CoopMinibossScale
