// SPDX-License-Identifier: GPL-3.0-or-later
// The local pace (hookshot/src/coop_local_pace.h, rows 436 + 83, design-unfocus-436 phase 1): the logic without the OS,
// on a fake clock and a fake shared block.
#include <doctest/doctest.h>

#include <cstdint>
#include <string>

#include "coop_local_pace.h"

using namespace CoopLocalPace;

namespace {

Sample Game(std::uint32_t pid, std::uint64_t beat, std::uint32_t fps_x10 = 600, int own_cap = 60, bool in_play = true,
            bool front = false) {
    Sample s;
    s.pid = pid, s.fps_x10 = fps_x10, s.own_cap = own_cap, s.in_play = in_play ? 1 : 0, s.front = front ? 1 : 0,
    s.beat_ms = beat;
    return s;
}

}  // namespace

TEST_CASE("local pace: one game alone never gets a cap") {
    for (int own : {30, 60, 90, 120, 144, 165, 240, kUncapped}) {
        CHECK(CapFor(0, own, false) == 0);
    }
    Sample slots[kSlots] = {Game(10, 5000)};
    CHECK(Others(5000, slots, kSlots, 10) == 0);   // our own slot is never another game
}

TEST_CASE("local pace: with another game only caps above 60 come down to 60") {
    CHECK(CapFor(1, 60, false) == 0);
    CHECK(CapFor(1, 30, false) == 0);
    CHECK(CapFor(1, 90, false) == 60);
    CHECK(CapFor(1, 240, false) == 60);
    CHECK(CapFor(1, kUncapped, false) == 60);
    CHECK(CapFor(3, 144, false) == 60);
    CHECK(CapFor(1, kUncapped, true) == 0);   // local_pace = off
    // two games: one at 120, one at 30
    CHECK(CapFor(1, 120, false) == 60);
    CHECK(CapFor(1, 30, false) == 0);
}

TEST_CASE("local pace: the menu row changing in play is seen at the next window") {
    int row = 0;
    CHECK(CapFor(1, OwnCap(nullptr, &row), false) == 0);
    row = 2;   // 120
    CHECK(CapFor(1, OwnCap(nullptr, &row), false) == 60);
    row = 0;
    CHECK(CapFor(1, OwnCap(nullptr, &row), false) == 0);
}

TEST_CASE("local pace: a game is gone 3 s after its last heartbeat") {
    Sample slots[kSlots] = {Game(10, 10000), Game(20, 10000 - 2900)};
    CHECK(Others(10000, slots, kSlots, 10) == 1);
    slots[1].beat_ms = 10000 - 3100;
    CHECK(Others(10000, slots, kSlots, 10) == 0);
    CHECK(CapFor(Others(10000, slots, kSlots, 10), kUncapped, false) == 0);
    slots[1].beat_ms = 10000 + 5;   // written by the other game after we read the clock
    CHECK(Others(10000, slots, kSlots, 10) == 1);
    slots[1].pid = 0;               // a free slot
    CHECK(Others(10000, slots, kSlots, 10) == 0);
}

TEST_CASE("local pace: the frame rate cap row and HOS_FPS_MAX as nn_vi.c reads them") {
    CHECK(CapOfRow(-1) == 30);
    CHECK(CapOfRow(0) == 60);
    CHECK(CapOfRow(1) == 90);
    CHECK(CapOfRow(2) == 120);
    CHECK(CapOfRow(3) == 144);
    CHECK(CapOfRow(4) == 165);
    CHECK(CapOfRow(5) == 240);
    CHECK(CapOfRow(6) == kUncapped);
    CHECK(CapOfRow(7) == 60);    // a row this build does not know
    CHECK(CapOfRow(-2) == 60);
    CHECK(CapOfEnv("30") == 30);
    CHECK(CapOfEnv("60") == 60);
    CHECK(CapOfEnv("45") == 60);
    CHECK(CapOfEnv("75") == 75);
    CHECK(CapOfEnv("5000") == kUncapped);
    CHECK(CapOfEnv("") == 60);
    CHECK(CapOfEnv("x") == 60);
    int row = 6;
    CHECK(OwnCap("30", &row) == 30);   // the env goes over the row
    CHECK(OwnCap(nullptr, &row) == kUncapped);
    CHECK(OwnCap(nullptr, nullptr) == 60);   // an older Hookshot: no row
}

TEST_CASE("local pace: slots are claimed once, two games starting at once never share one") {
    Sample block[kSlots];
    auto cas = [&block](int i, std::uint32_t expected, std::uint32_t mine) {
        if (block[i].pid != expected) return false;
        block[i].pid = mine;
        block[i].beat_ms = 1000;
        return true;
    };
    auto live = [&block](int i) { return block[i]; };
    CHECK(Claim(kSlots, 10, 1000, live, cas) == 0);
    CHECK(Claim(kSlots, 10, 1000, live, cas) == 0);   // the one it holds
    // game 20 read the block before game 10's claim landed: its compare-exchange on slot 0 fails, it takes slot 1
    Sample stale[kSlots];
    auto old_view = [&stale](int i) { return stale[i]; };
    CHECK(Claim(kSlots, 20, 1000, old_view, cas) == 1);
    CHECK(block[0].pid == 10);
    CHECK(block[1].pid == 20);
    // a dead game's slot is taken again
    block[0].beat_ms = 0;
    CHECK(Claim(kSlots, 30, 5000, live, cas) == 0);
    CHECK(block[0].pid == 30);
    // a 9th game: no slot
    for (int i = 0; i < kSlots; ++i) block[i] = Game(100 + i, 5000);
    CHECK(Claim(kSlots, 99, 5000, live, cas) == -1);
}

TEST_CASE("local pace: the log line comes with 2+ games, on a change and once a minute") {
    LogClock c;
    CHECK_FALSE(LineDue(c, 1, 0));
    CHECK(LineDue(c, 2, 1000));
    CHECK_FALSE(LineDue(c, 2, 2000));
    CHECK_FALSE(LineDue(c, 2, 60999));
    CHECK(LineDue(c, 2, 61000));
    CHECK(LineDue(c, 3, 62000));    // a third game came
    CHECK_FALSE(LineDue(c, 1, 63000));   // alone again: no line
    CHECK(LineDue(c, 2, 64000));    // a game came back
}

TEST_CASE("local pace: the log lines' words") {
    Sample me = Game(10, 5000, 384, 60, true, false);
    Sample slots[kSlots] = {me, Game(20, 5000, 598, 60, true, true)};
    CHECK(LogLine(5000, slots, kSlots, me) ==
          "coop: local pace: 2 games on this PC; this game 38.4 fps, own cap 60 (window behind); slowest 38.4, fastest 59.8");
    // a game at the title does not count for slowest/fastest while another plays
    slots[1] = Game(20, 5000, 1200, kUncapped, false, true);
    me.front = 1;
    CHECK(LogLine(5000, slots, kSlots, me) ==
          "coop: local pace: 2 games on this PC; this game 38.4 fps, own cap 60 (window in front); slowest 38.4, fastest 38.4");
    me.in_play = 0;
    me.own_cap = kUncapped;
    CHECK(LogLine(5000, slots, kSlots, me) ==
          "coop: local pace: 2 games on this PC; this game 38.4 fps, own cap uncapped (window in front, not in play); "
          "slowest 38.4, fastest 120.0");
    CHECK(WouldLine(60, 144) == "coop: local pace: would hold this game to 60 (own cap 144) while another game runs on this PC");
}
