// SPDX-License-Identifier: GPL-3.0-or-later
// Row 11 G1 (docs/native-player.md "Guard plan"): which component tables belong to another player's real Player
// (a remote native copy), so the game's contact and step-switch queries never take a copy for the player.
//
// One word per player 1-16 (hookshot/src/hos_coop_native_guard.h, HOS_COOP_NATIVE_GUARD_SLOTS): that player's copy's
// component table ([actor+0x270]), 0 = none. Written by the puppet director (Set while a remote copy is present,
// Clear when it is gone or plain) and by the native player's frame (Clear for every player without a live copy);
// read by Hookshot's patch 0053 guard on any game thread. A local co-op player's copy is never listed (it plays at
// this PC: its switches are real), nor our own Link's table.
#pragma once

#include <cstddef>
#include <cstdint>

namespace CoopNativeGuard {

inline constexpr std::size_t kSlots = 16;  // = HOS_COOP_NATIVE_GUARD_SLOTS

// Lists player `number`'s copy table. False (nothing listed, the slot cleared) for a number outside 1-16, a table
// of 0, or our own Link's table `local_table`. Any thread.
bool Set(std::uint8_t number, std::uint64_t table, std::uint64_t local_table);
// Player `number` has no listed copy. Any thread.
void Clear(std::uint8_t number);
void ClearAll();
// Whether `table` is a listed copy's (0 never is). Any thread.
bool IsCopy(std::uint64_t table);
// The kSlots words for Hookshot (hos_coop_native_copies). Valid for the module's life.
const std::uint64_t* Words();

}  // namespace CoopNativeGuard
