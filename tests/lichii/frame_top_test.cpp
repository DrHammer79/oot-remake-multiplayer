// SPDX-License-Identifier: GPL-3.0-or-later
// fix-283-final-blow-frames: which part of co-op's frame work made a slow present (lichii/hook/coop_frame_top.h).
#include <doctest/doctest.h>

#include <cstdint>
#include <string>

#include "coop_frame_top.h"

using CoopFrameTop::kLinesMax;
using CoopFrameTop::kSlowUs;
using CoopFrameTop::kWindowUs;
using CoopFrameTop::Marks;
using CoopFrameTop::Top;
using CoopFrameTop::Why;
using CoopFrameTop::Window;

TEST_CASE("frame top: the longest span between marks names the part") {
    Marks m;
    m.Begin(1'000);
    m.Mark("reading", 3'000);          // 2 ms
    m.Mark("objects-collect", 93'000);  // 90 ms
    m.Mark("boss", 95'000);             // 2 ms
    const Top top = m.End(96'000);      // 1 ms of rest
    CHECK(std::string(top.name) == "objects-collect");
    CHECK(top.us == 90'000);
}

TEST_CASE("frame top: the work after the last mark is the rest, marks outside a call do nothing") {
    Marks m;
    m.Mark("before any call", 5'000);  // not begun: ignored
    m.Begin(10'000);
    m.Mark("a", 11'000);
    const Top top = m.End(60'000);
    CHECK(std::string(top.name) == "rest");
    CHECK(top.us == 49'000);
    m.Mark("after the call", 70'000);  // ended: ignored
    m.Begin(100'000);
    const Top next = m.End(100'500);   // a new call starts clean
    CHECK(std::string(next.name) == "rest");
    CHECK(next.us == 500);
}

TEST_CASE("frame top: no window, no line (solo, steady play)") {
    Window w;
    CHECK(w.Current(1'000'000) == Why::none);
    CHECK_FALSE(w.Note(120'000, 110'000, Top{"objects-collect-walk", 100'000}, 1'000'000).has_value());
}

TEST_CASE("frame top: a boss kill's window says each slow present for 10 s, then stops") {
    Window w;
    const std::uint64_t t0 = 50'000'000;
    w.Open(Why::boss_kill, t0);
    CHECK_FALSE(w.Note(16'700, 2'000, Top{"boss", 1'000}, t0 + 16'700).has_value());  // a quick present: nothing
    const auto line = w.Note(104'200, 98'100, Top{"objects-collect-walk", 91'000}, t0 + 200'000);
    REQUIRE(line.has_value());
    CHECK(*line == "boss kill frame: 104.2 ms ours=98.1 ms top=objects-collect-walk 91.0 ms");
    CHECK(w.Note(kSlowUs, 1'000, Top{}, t0 + 300'000).has_value());  // at the bar: said (the game's own share)
    CHECK_FALSE(w.Note(104'200, 98'100, Top{"x", 1}, t0 + kWindowUs).has_value());  // the window is over
    CHECK(w.Current(t0 + kWindowUs) == Why::none);
}

TEST_CASE("frame top: an event start does not displace a boss kill's window, it opens its own otherwise") {
    Window w;
    const std::uint64_t t0 = 1'000'000;
    w.Open(Why::boss_kill, t0);
    w.Open(Why::event_start, t0 + 100'000);  // the death's cutscene
    CHECK(w.Current(t0 + 200'000) == Why::boss_kill);
    const auto later = t0 + kWindowUs + 1;
    w.Open(Why::event_start, later);
    REQUIRE(w.Current(later) == Why::event_start);
    const auto line = w.Note(60'000, 55'000, Top{"puppets", 50'000}, later + 1'000);
    REQUIRE(line.has_value());
    CHECK(line->rfind("event start frame: 60.0 ms ours=55.0 ms top=puppets 50.0 ms", 0) == 0);
}

TEST_CASE("frame top: a window says at most kLinesMax lines (a PC slow all along)") {
    Window w;
    w.Open(Why::boss_kill, 0);
    unsigned said = 0;
    for (unsigned i = 0; i < kLinesMax + 20; ++i) {
        if (w.Note(50'000, 1'000, Top{}, 1'000 + i)) ++said;
    }
    CHECK(said == kLinesMax);
    w.Open(Why::boss_kill, 2'000'000);  // a new kill: a new budget
    CHECK(w.Note(50'000, 1'000, Top{}, 2'000'001).has_value());
}

TEST_CASE("frame top: a boss's own body opens the window, its parts and spawns do not") {
    CHECK(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_Gohma"));
    CHECK(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_BongoBongo"));
    CHECK(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_Ganondorf"));
    CHECK_FALSE(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_Gohma_Egg"));
    CHECK_FALSE(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_Dodongo_Baby"));
    CHECK_FALSE(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_BongoBongo_Hand"));
    CHECK_FALSE(CoopFrameTop::MainBossBody("Enemy_DungeonBoss_Barinade_Jellyfish"));
    CHECK_FALSE(CoopFrameTop::MainBossBody("Enemy_Octorok"));
}
