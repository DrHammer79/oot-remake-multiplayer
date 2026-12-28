// SPDX-License-Identifier: GPL-3.0-or-later
//
// This week's Trial (Trial of Courage): the same run seed and arena for everybody from Monday 00:00 UTC to the next.
// The run's seed already decides the waves, elites, shrines, chests, pots and the card rolls (which also take the
// player's number and own picks), so nothing but the seed, the arena and one flag (kFlagWeekly) is shared. No online
// ranking: each game keeps its own week lines (coop_rogue_records.h).
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace CoopRogueWeek {

// The week of a UTC time in seconds since 1970: weeks counted from Monday 1969-12-29.
inline std::int64_t WeekOf(std::int64_t unix_s) { return (unix_s / 86400 + 3) / 7; }

// Its Monday, "2026-12-21" (the records' key).
inline std::string WeekDate(std::int64_t week) {
    const std::chrono::year_month_day d{std::chrono::sys_days{std::chrono::days{static_cast<int>(week * 7 - 3)}}};
    char buf[16] = {};
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02u", static_cast<int>(d.year()), static_cast<unsigned>(d.month()),
                  static_cast<unsigned>(d.day()));
    return buf;
}

// The week's run seed (splitmix64 of the week; a change here changes every week's waves).
inline std::uint64_t WeekSeed(std::int64_t week) {
    std::uint64_t z = static_cast<std::uint64_t>(week) + 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// The week's arena (coop_rogue_run.h kArenas): the two sealed rooms in turn. Never Hyrule Field: a story file that
// has not reached the field could not take part.
inline std::uint8_t WeekArena(std::int64_t week) { return static_cast<std::uint8_t>(week % 2); }

// Which week a run's seed is, near `now_week` (a host's clock may be a little off). None: not one of these.
inline std::optional<std::int64_t> WeekOfSeed(std::uint64_t seed, std::int64_t now_week) {
    for (const std::int64_t w : {now_week, now_week - 1, now_week + 1}) {
        if (WeekSeed(w) == seed) return w;
    }
    return std::nullopt;
}

}  // namespace CoopRogueWeek
