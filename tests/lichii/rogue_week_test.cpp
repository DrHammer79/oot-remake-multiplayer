// SPDX-License-Identifier: GPL-3.0-or-later
//
// This week's Trial (lichii/hook/coop_rogue_week.h): the week, its seed and arena, its record lines.
#include <doctest/doctest.h>

#include "coop_rogue_records.h"
#include "coop_rogue_run.h"
#include "coop_rogue_week.h"

namespace rw = CoopRogueWeek;

TEST_CASE("weekly trial: the week turns on Monday 00:00 UTC") {
    constexpr std::int64_t monday = 1797811200;   // 2026-12-21 00:00:00 UTC
    CHECK(rw::WeekOf(monday - 1) + 1 == rw::WeekOf(monday));
    CHECK(rw::WeekOf(monday + 7 * 86400 - 1) == rw::WeekOf(monday));
    CHECK(rw::WeekOf(monday + 7 * 86400) == rw::WeekOf(monday) + 1);
    CHECK(rw::WeekDate(rw::WeekOf(monday + 3 * 86400)) == "2026-12-21");
}

TEST_CASE("weekly trial: one seed and arena a week, the sealed rooms only, known again from the seed") {
    const std::int64_t w = rw::WeekOf(1797811200);
    CHECK(rw::WeekSeed(w) == rw::WeekSeed(w));
    CHECK(rw::WeekSeed(w) != rw::WeekSeed(w + 1));
    CHECK(rw::WeekArena(w) != rw::WeekArena(w + 1));
    for (std::int64_t i = w; i < w + 8; ++i) {   // (never Hyrule Field: a story file may not have reached it)
        const auto name = CoopRogue::ArenaName(rw::WeekArena(i));
        CHECK((name == "BarinadeStage" || name == "GanondorfStage"));
    }
    CHECK(rw::WeekOfSeed(rw::WeekSeed(w), w) == w);
    CHECK(rw::WeekOfSeed(rw::WeekSeed(w - 1), w) == w - 1);
    CHECK(rw::WeekOfSeed(rw::WeekSeed(w + 1), w) == w + 1);   // (a host's clock a little ahead)
    CHECK_FALSE(rw::WeekOfSeed(12345, w).has_value());
}

TEST_CASE("weekly trial: its records are lines of their own, per week, arena and party size") {
    CoopRogue::Record normal{"BarinadeStage", 1, 20, 1000, 5, 3, "2026-12-22"};
    CoopRogue::Record week = normal;
    week.wave = 4;
    week.week = "2026-12-21";
    CHECK(CoopRogue::FormatRecord(week) == "week1 2026-12-21 BarinadeStage 1 4 1000 5 3 2026-12-22");
    CHECK(CoopRogue::ParseRecord(CoopRogue::FormatRecord(week)) == week);
    const auto a = CoopRogue::AddRecord("", normal);
    const auto b = CoopRogue::AddRecord(a.text, week);
    CHECK(b.new_record);   // (the week's first, though an all-time run went further)
    CHECK(b.text.find("v1 BarinadeStage 1 20") != std::string::npos);
    CoopRogue::Record worse = week;
    worse.wave = 3;
    const auto c = CoopRogue::AddRecord(b.text, worse);
    CHECK_FALSE(c.new_record);
    const auto best = CoopRogue::BestOfWeek(c.text, "2026-12-21", "BarinadeStage", 1);
    REQUIRE(best.has_value());
    CHECK(best->wave == 4);
    CHECK_FALSE(CoopRogue::BestOfWeek(c.text, "2026-12-28", "BarinadeStage", 1).has_value());
    CHECK_FALSE(CoopRogue::BestOfWeek(c.text, "2026-12-21", "BarinadeStage", 2).has_value());
}

TEST_CASE("weekly trial: the flag crosses trial_run, and Again takes the week's arena when it is given one") {
    CoopRogue::Run run;
    run.Start(0, 1, rw::WeekSeed(100), 0, CoopRogue::kFlagWeekly | CoopRogue::kFlagBosses);
    const auto got = CoopRogue::UnpackRun(CoopRogue::PackRun(run.Now(0)));
    REQUIRE(got.has_value());
    CHECK((got->flags & CoopRogue::kFlagWeekly) != 0);
}
