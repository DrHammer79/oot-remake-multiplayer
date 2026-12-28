// SPDX-License-Identifier: GPL-3.0-or-later
//
// One thing to dodge at a time: a boss's fire ring and Ganon's combos never overlap (docs/boss-multiplayer.md).

#pragma once

#include <atomic>

namespace CoopBossOneAtATime {

// A fire ring is shown here, from its warning until it is gone. While it is, no combo starts.
inline std::atomic<bool> ring_up{false};
// A combo runs in this game, from its first move to the end of the opening after it. While it does, no ring starts.
inline std::atomic<bool> combo_up{false};

}  // namespace CoopBossOneAtATime
