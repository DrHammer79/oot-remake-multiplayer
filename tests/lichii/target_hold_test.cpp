// SPDX-License-Identifier: GPL-3.0-or-later
// larvae-targets-2: lichii/hook/coop_target_hold.h, the game's own choice of another player refused for a shared helper.
#include <doctest/doctest.h>

#include <vector>

#include "coop_target_hold.h"

namespace {
using CoopTargetHold::Entry;
using CoopTargetHold::Table;
constexpr std::uint64_t kSlotA = 0x1000, kSlotB = 0x2000, kLink = 0x10, kP2 = 0x20, kBomb = 0x30, kT = 1'000'000;
const std::vector<std::uint64_t> kPlayers{kLink, kP2};

// A game with one slot: the AI writes `chosen` into it, unless refused. Returns what the slot holds afterwards.
std::uint64_t Write(Table& t, std::uint64_t slot, std::uint64_t& held, std::uint64_t chosen, std::uint64_t now) {
    if (!t.Refuse(slot, chosen, now, 0x838570, [&] { return held; })) held = chosen;
    return held;
}
}  // namespace

TEST_CASE("target hold: larvae-targets: the AI's choice of the nearest Link does not take a helper off its player") {
    Table t;
    t.SetOn(true);
    t.Update(std::vector<Entry>{{kSlotA, kP2}}, kPlayers, kT);
    std::uint64_t held = kP2;
    for (int i = 0; i < 60; ++i) CHECK(Write(t, kSlotA, held, kLink, kT + 1) == kP2);
    CHECK(t.Refused() == 60);
    CHECK(t.LastCaller() == 0x838570);
    // Not a player (the bomb a baby eats), the same player again, another slot: as shipped.
    CHECK_FALSE(t.Refuse(kSlotA, kP2, kT, 0, [&] { return kP2; }));
    CHECK_FALSE(t.Refuse(kSlotB, kLink, kT, 0, [&] { return kP2; }));
    CHECK(Write(t, kSlotA, held, kBomb, kT) == kBomb);
    // The slot does not hold our player (not set yet, or their body is gone): the game's choice goes in.
    CHECK(Write(t, kSlotA, held, kLink, kT) == kLink);
    held = 0;
    CHECK(Write(t, kSlotA, held, kLink, kT) == kLink);
}

TEST_CASE("target hold: larvae-targets: the hold ends with the share, the player, the co-op game and the steering") {
    Table t;
    t.SetOn(true);
    const std::vector<Entry> mine{{kSlotA, kP2}, {kSlotB, kLink}};
    std::uint64_t held = kP2;
    // The share moves the helper to our Link (P2 hit nothing, went down, away or out): P2 is held no more.
    t.Update(mine, kPlayers, kT);
    t.Update(std::vector<Entry>{{kSlotA, kLink}, {kSlotB, kLink}}, kPlayers, kT);
    CHECK(Write(t, kSlotA, held, kLink, kT) == kLink);
    CHECK(Write(t, kSlotA, held, kP2, kT) == kLink);  // (and our Link is held now)
    // Nobody to give: the helper is not handed in; the other one still is.
    t.Update(std::vector<Entry>{{kSlotB, kLink}}, kPlayers, kT);
    CHECK(Write(t, kSlotA, held, kP2, kT) == kP2);
    CHECK(t.Refuse(kSlotB, kP2, kT, 0, [] { return kLink; }));
    // The steering stopped: over by itself.
    CHECK(t.Refuse(kSlotB, kP2, kT + CoopTargetHold::kValidUs, 0, [] { return kLink; }));
    CHECK_FALSE(t.Refuse(kSlotB, kP2, kT + CoopTargetHold::kValidUs + 1, 0, [] { return kLink; }));
    // Alone or forgotten: nothing held, the slot is not even read.
    t.Update(mine, kPlayers, kT);
    t.Clear();
    CHECK(t.Count() == 0);
    CHECK_FALSE(t.Refuse(kSlotA, kLink, kT, 0, [] { FAIL("read"); return kP2; }));
    // Switched off, or a game without the wrap.
    t.Update(mine, kPlayers, kT);
    t.SetOn(false);
    CHECK_FALSE(t.Refuse(kSlotA, kLink, kT, 0, [] { return kP2; }));
    CHECK_FALSE(Table{}.On());
}
