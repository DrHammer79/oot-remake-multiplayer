// SPDX-License-Identifier: GPL-3.0-or-later
// ganon-tail: the running game's side of coop_boss_tail.h, on the game's calc thread, in every game: the lock-on point
// on his tail is there only while the tail is open, and the owner's game asks one attack of his after an opening.
#ifndef COOP_BOSS_TAIL_GAME_H
#define COOP_BOSS_TAIL_GAME_H

#include <cstdint>
#include <optional>

#include "coop_puppet.h"

namespace CoopBossTail {

// One frame's calls (CoopSvc::AddCaller).
std::optional<CoopPuppet::Call> Frame(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                      std::uint64_t main_base);

}  // namespace CoopBossTail

#endif
