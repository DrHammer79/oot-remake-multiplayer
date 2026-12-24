// SPDX-License-Identifier: GPL-3.0-or-later
// larvae-targets-2: lichii/hook/coop_target_hold.h, the game's own choice of another player refused for a shared helper.
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <vector>

#include "coop_actor_live.h"
#include "coop_boss_aim.h"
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

namespace {
struct Memory {
    std::map<std::uint64_t, std::uint64_t> words;
    bool operator()(std::uint64_t at, void* out, std::size_t size) const {
        const auto w = words.find(at);
        if (w == words.end()) return false;
        std::memcpy(out, &w->second, size);
        return true;
    }
};
}  // namespace

// Run NEXT268: asked 3202 times, refused never: the perceived object's address was taken for the actor's.
TEST_CASE("target hold: larvae-targets: the actor of a choice is the one the perceived object links to") {
    constexpr std::uint64_t kData = 0x5000, kObject = 0x6000, kRecord = 0x7000;
    Memory m{{{kData + 0xd0, kObject}, {kObject + 0x210, kRecord}, {kObject + 0x218, 0x956},
              {kRecord + 0x40, kLink}, {kRecord + 0x48, 0x956}}};
    CHECK(CoopTargetHold::ChosenActor(kData, m) == kLink);
    Table t;
    t.SetOn(true);
    t.Update(std::vector<Entry>{{kSlotA, kP2}}, kPlayers, kT);
    CHECK(t.Refuse(kSlotA, CoopTargetHold::ChosenActor(kData, m), kT, 0, [] { return kP2; }));
    CHECK_FALSE(t.Refuse(kSlotA, kObject, kT, 0, [] { return kP2; }));  // (what the run did)
    CHECK(t.NoPlayer() == 1);
    CHECK_FALSE(t.Refuse(kSlotA, kLink, kT, 0, [] { return kBomb; }));
    CHECK(t.NotOurs() == 1);
    m.words[kRecord + 0x48] = 0x957;  // its actor is gone
    CHECK(CoopTargetHold::ChosenActor(kData, m) == 0);
    m.words[kObject + 0x218] = 0xffffffff;  // names none
    CHECK(CoopTargetHold::ChosenActor(kData, m) == 0);
    m.words[kData + 0xd0] = 0;
    CHECK(CoopTargetHold::ChosenActor(kData, m) == 0);
    CHECK(CoopTargetHold::ChosenActor(0x9000, m) == 0);
}

// Run NEXT268: each time the held game ran again our Link was nobody's for a frame, and its larva went to P2.
TEST_CASE("target hold: larvae-targets: our Link stays a fighter when the game stood still, not when it is deleted") {
    constexpr std::uint64_t kActor = 0x8000, kRecord = 0x7000;
    Memory m{{{kActor + 0x18, 5}, {kActor + 0x2c, 6}, {kActor + 0x1b0, kRecord}, {kRecord + 0x40, kActor},
              {kRecord + 0x48, 5}}};
    std::uint64_t last = 0;
    CHECK(CoopActorLive::NowOrLast(0, last, m) == 0);
    CHECK(CoopActorLive::NowOrLast(kActor, last, m) == kActor);
    CHECK(CoopActorLive::NowOrLast(0, last, m) == kActor);
    m.words[kActor + 0x2c] = 7;
    CHECK(CoopActorLive::NowOrLast(0, last, m) == 0);
    m.words[kActor + 0x2c] = 6;
    CHECK(CoopActorLive::NowOrLast(0, last, m) == 0);  // (forgotten)
    CHECK(CoopActorLive::NowOrLast(kActor, last, m) == kActor);
    m.words[kActor + 0x1b0] = 0;  // (its memory cleared)
    CHECK(CoopActorLive::NowOrLast(0, last, m) == 0);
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

namespace {
// The gate and the table together, as CoopBoss::Steer runs them: one helper, its AI's slot, 60 frames a second.
struct Helper {
    using V = CoopBossAim::TargetGate::Verdict;
    Table table;
    CoopBossAim::TargetGate gate;
    std::uint64_t slot = 0, now = kT;
    int sets = 0;
    Helper() { table.SetOn(true); }
    void Ai(std::uint64_t chosen) { Write(table, kSlotA, slot, chosen, now); }
    void Frame(std::uint64_t want, bool attacking = false) {
        now += 16'666;
        table.Update(std::vector<Entry>{{kSlotA, want}}, kPlayers, now);
        CoopBossAim::TargetGate::Frame f;
        f.want = want;
        f.current = slot;
        f.attacking = attacking;
        f.held = table.On();
        f.other = slot != 0 && slot != kLink && slot != kP2;
        const V v = gate.Judge(1, now, f);
        if (slot == 0 || (v != V::set && v != V::reassert)) return;  // (want_set: only while the AI goes at an actor)
        gate.Did(1, want, now);
        slot = want;
        ++sets;
    }
};
}  // namespace

TEST_CASE("target hold: larvae-targets: an AI that empties its slot and chooses again every second gets our player") {
    Helper h;
    for (int second = 0; second < 10; ++second) {
        h.slot = 0;
        for (int f = 0; f < 5; ++f) h.Frame(kP2);
        h.Ai(kLink);
        h.Frame(kP2);
        h.Frame(kP2);
        CHECK(h.slot == kP2);  // in within two frames, and kept against the AI's next choices
        for (int f = 0; f < 53; ++f) {
            h.Ai(kLink);
            h.Frame(kP2);
            CHECK(h.slot == kP2);
        }
    }
    CHECK(h.sets == 10);  // one for each time the AI emptied it
}

TEST_CASE("target hold: larvae-targets: not in its attack, our own changes 4 s apart, a bomb left alone") {
    Helper h;
    h.Ai(kLink);
    for (int f = 0; f < 60; ++f) h.Frame(kP2, true);
    CHECK(h.slot == kLink);
    h.Frame(kP2);
    CHECK(h.slot == kP2);
    // The share moves it to our Link: 4 s after our last Set, as before.
    for (int f = 0; f < 200; ++f) h.Frame(kLink);
    CHECK(h.slot == kP2);
    for (int f = 0; f < 60; ++f) h.Frame(kLink);
    CHECK(h.slot == kLink);
    h.Ai(kBomb);
    for (int f = 0; f < 600; ++f) h.Frame(kLink);
    CHECK(h.slot == kBomb);
}
