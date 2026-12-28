// SPDX-License-Identifier: GPL-3.0-or-later
//
// The race clock (docs/world.md "Race clock"): in a Race mode session the host starts a race, every game counts 3, 2, 1
// to the same server time, shows one clock, says each medallion, and ends with a result card. No new message: each
// player's own part is its MOD_DATA value "coop" / "race" (the last free key of "coop"), so a late joiner gets it.
//
// This file is the pure part and the glue the hook and the module use. Race is driven by the tests.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace CoopRaceClock {

inline constexpr const char* kModKey = "race";
inline constexpr int kMedals = 6;
inline constexpr std::uint64_t kCountdownUs = 5'000'000;   // Start to Go: the last three seconds are counted (LeftMs)
inline constexpr std::size_t kValueBytes = 43;
inline constexpr std::uint64_t kStartSlackUs = 2'000'000;   // a Go further off than the countdown and this is refused

// The goal that ends a player's race.
enum class Goal : std::uint8_t { ganon = 0, medallions = 1, forest = 2 };
inline constexpr int kGoals = 3;
const char* GoalName(Goal goal);      // "Ganon", "six medallions", "the Forest Medallion"
const char* MedalName(int medal);     // "Forest Medallion", ...
std::uint32_t MedalFlag(int medal);   // the hash of IsGet.Item_Medal_*

// One player's value: the race it is in and its own marks (times in tenths of a second since Go; 0 none).
struct Value {
    std::uint32_t run = 0;
    std::uint64_t start_us = 0;   // server time of Go
    Goal goal = Goal::ganon;
    bool stopped = false;         // the host stopped this race
    std::uint32_t finish = 0;
    std::array<std::uint32_t, kMedals> medals{};
    bool operator==(const Value&) const = default;
};
std::vector<std::uint8_t> Encode(const Value& value);
std::optional<Value> Decode(std::span<const std::uint8_t> bytes);

// What this game reads of its own save (none: not readable now).
struct Read {
    std::array<std::optional<bool>, kMedals> medals{};
    std::optional<bool> ganon{};   // Ganon beaten (quest Defeat_Ganon at Complete)
};

struct Player {
    std::uint8_t number = 0;
    std::string name;
};

// "4:05", "1:12:40".
std::string Clock(std::uint64_t tenths);

struct Standing {
    std::string name;
    std::uint32_t finish = 0;   // 0 still racing
    int medals = 0;             // gained in this race
    bool me = false;
};

class Race {
public:
    // The host's buttons. `me` is this player's number.
    void Start(std::uint64_t now_us, Goal goal, std::uint8_t me);
    void Stop();
    // Forget everything (the session ended, or it is no race).
    void Reset() { *this = Race{}; }

    // Each frame in a race session. `others`: the other players' values by number. Returns the lines to say. `host`: the
    // host's number (0 none): only its value starts or stops a race; another's is taken by a game with no race yet,
    // once its Go is past (a late joiner after the host left).
    std::vector<std::string> Step(std::uint64_t now_us, std::uint8_t me, std::uint8_t host,
                                  const std::vector<Player>& players,
                                  const std::map<std::uint8_t, Value>& others, const Read& read);

    bool On() const { return value_.run != 0 && !value_.stopped; }
    bool Finished() const { return On() && value_.finish != 0; }
    bool Counting(std::uint64_t now_us) const { return On() && now_us < value_.start_us; }
    // Until Go, in ms (0: not counting). The module shows it as timed banner lines: as notices, each line would wait
    // for the one before it (3 s or more each) and "1" would show after Go.
    std::uint32_t LeftMs(std::uint64_t now_us) const {
        return Counting(now_us) ? static_cast<std::uint32_t>((value_.start_us - now_us + 999) / 1000) : 0;
    }
    // Tenths the clock shows: 0 before Go, my finish time once finished.
    std::uint64_t Elapsed(std::uint64_t now_us) const;
    // What I publish (none: nothing of mine).
    std::optional<Value> Mine() const {
        return value_.run == 0 ? std::nullopt : std::optional<Value>(value_);
    }
    // The finishers by time, then the others by medals.
    const std::vector<Standing>& Standings() const { return standings_; }
    int Medals() const;   // held now, as far as read
    const std::string& LastSplit() const { return last_split_; }

private:
    void Join(const Value& theirs);

    Value value_;
    std::optional<std::array<bool, kMedals>> had_;   // medals held when the race reached this game
    std::optional<bool> had_ganon_;
    std::array<bool, kMedals> held_{};
    bool went_ = false;
    std::map<std::uint8_t, Value> seen_;             // the others' marks already said
    std::vector<Standing> standings_;
    std::string last_split_;
};

// Words for the result card: line 0 the goal, then up to `rows` players ("+N more" past them).
std::vector<std::string> ResultLines(Goal goal, const std::vector<Standing>& standings, int rows);

// ---- the game's glue (one race for the game) ----

// What the module draws.
struct View {
    bool on = false;
    bool counting = false;
    bool finished = false;
    std::uint32_t left_ms = 0;   // until Go, while counting
    std::uint32_t run = 0;
    Goal goal = Goal::ganon;
    std::uint64_t elapsed = 0;   // tenths
    int medals = 0;
    std::string split;           // the last one said
    std::vector<Standing> standings;
};
View Now();                      // any thread
void RequestStart();             // the host's menu (any thread); taken at the next frame
void RequestStop();
void SetGoal(Goal goal);         // the host's pick for the next Start
Goal GoalChoice();
Goal RowGoal();                  // the menu's row: the running race's goal (a new host's own pick may differ), else the pick

// The hook's frame: `session` = connected. `read` this game's flags. Returns the lines to say. `value` out: the bytes
// to publish (empty: clear ours).
std::vector<std::string> Frame(bool session, bool race, bool hosting, std::uint32_t epoch, std::uint64_t now_us,
                               std::uint8_t me, std::uint8_t host, const std::vector<Player>& players,
                               const std::map<std::uint8_t, Value>& others, const Read& read,
                               std::vector<std::uint8_t>& value);

}  // namespace CoopRaceClock
