// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_race_clock.h"

#include <algorithm>
#include <mutex>

namespace CoopRaceClock {
namespace {

constexpr const char* kGoalNames[kGoals] = {"Ganon", "six medallions", "the Forest Medallion"};
constexpr const char* kMedalNames[kMedals] = {"Forest Medallion", "Fire Medallion",   "Water Medallion",
                                              "Shadow Medallion", "Spirit Medallion", "Light Medallion"};
// coop/host/src/game_items.cpp: IsGet.Item_Medal_Forest, Fire, Water, Shadow, Spirit, Light.
constexpr std::uint32_t kMedalFlags[kMedals] = {0xfcd8d653, 0x103a0dc7, 0xcf64e780,
                                                0x12d63ac6, 0xe269df38, 0x9026c187};

template <typename T>
void Put(std::vector<std::uint8_t>& out, T v) {
    for (std::size_t i = 0; i < sizeof(T); ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
template <typename T>
T Get(std::span<const std::uint8_t> in, std::size_t& at) {
    T v = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) v |= static_cast<T>(static_cast<T>(in[at++]) << (8 * i));
    return v;
}

std::string NameOf(const std::vector<Player>& players, std::uint8_t number) {
    for (const auto& p : players) {
        if (p.number == number) return p.name;
    }
    return "Player " + std::to_string(number);
}

}  // namespace

const char* GoalName(Goal goal) { return kGoalNames[static_cast<int>(goal) % kGoals]; }
const char* MedalName(int medal) { return kMedalNames[medal]; }
std::uint32_t MedalFlag(int medal) { return kMedalFlags[medal]; }

std::vector<std::uint8_t> Encode(const Value& v) {
    std::vector<std::uint8_t> out;
    out.reserve(kValueBytes);
    out.push_back(1);
    Put(out, v.run);
    Put(out, v.start_us);
    out.push_back(static_cast<std::uint8_t>(v.goal));
    out.push_back(v.stopped ? 1 : 0);
    Put(out, v.finish);
    for (const std::uint32_t m : v.medals) Put(out, m);
    return out;
}

std::optional<Value> Decode(std::span<const std::uint8_t> in) {
    if (in.size() != kValueBytes || in[0] != 1) return std::nullopt;
    std::size_t at = 1;
    Value v;
    v.run = Get<std::uint32_t>(in, at);
    v.start_us = Get<std::uint64_t>(in, at);
    const std::uint8_t goal = in[at++];
    if (v.run == 0 || goal >= kGoals) return std::nullopt;
    v.goal = static_cast<Goal>(goal);
    v.stopped = (in[at++] & 1) != 0;
    v.finish = Get<std::uint32_t>(in, at);
    for (auto& m : v.medals) m = Get<std::uint32_t>(in, at);
    return v;
}

std::string Clock(std::uint64_t tenths) {
    const std::uint64_t s = tenths / 10, h = s / 3600, m = s / 60 % 60;
    const auto two = [](std::uint64_t n) { return (n < 10 ? "0" : "") + std::to_string(n); };
    return h != 0 ? std::to_string(h) + ":" + two(m) + ":" + two(s % 60) : std::to_string(m) + ":" + two(s % 60);
}

void Race::Start(std::uint64_t now_us, Goal goal, std::uint8_t me) {
    Value v;
    v.run = (static_cast<std::uint32_t>(now_us >> 10) << 8) | me;
    if (v.run == 0) v.run = 1;
    v.start_us = now_us + kCountdownUs;
    v.goal = goal;
    Join(v);
}

void Race::Stop() {
    if (value_.run != 0) value_.stopped = true;
}

void Race::Join(const Value& theirs) {
    Reset();
    value_.run = theirs.run;
    value_.start_us = theirs.start_us;
    value_.goal = theirs.goal;
}

std::uint64_t Race::Elapsed(std::uint64_t now_us) const {
    if (!On()) return 0;
    if (value_.finish != 0) return value_.finish;
    return now_us > value_.start_us ? (now_us - value_.start_us) / 100'000 : 0;
}

int Race::Medals() const { return static_cast<int>(std::count(held_.begin(), held_.end(), true)); }

std::vector<std::string> Race::Step(std::uint64_t now_us, std::uint8_t me, std::uint8_t host,
                                    const std::vector<Player>& players,
                                    const std::map<std::uint8_t, Value>& others, const Read& read) {
    std::vector<std::string> said;

    // A stop of my race, then a newer race than mine (the host started one, or we came in the middle of it).
    for (const auto& [number, v] : others) {
        if (number == host && v.run == value_.run && v.stopped && On()) {
            value_.stopped = true;
            said.push_back("Race stopped.");
        }
    }
    const Value* newest = nullptr;
    bool from_host = false;
    for (const auto& [number, v] : others) {
        if (v.run == value_.run || v.start_us <= value_.start_us) continue;
        if (v.start_us > now_us + kCountdownUs + kStartSlackUs) continue;
        if (number != host && (value_.run != 0 || v.start_us > now_us)) continue;
        if (!newest || v.start_us > newest->start_us) {
            newest = &v;
            from_host = number == host;
        }
    }
    if (newest) {
        const bool stopped = from_host ? newest->stopped
                                       : std::any_of(others.begin(), others.end(), [&](const auto& o) {
                                             return o.second.run == newest->run && o.second.stopped;
                                         });
        if (!stopped) {
            const bool late = now_us > newest->start_us;
            Join(*newest);
            if (late) {   // (joined mid-race: what the others did before is not said again)
                went_ = true;
                for (const auto& [number, v] : others) {
                    if (v.run == value_.run) seen_[number] = v;
                }
            }
        }
    }
    standings_.clear();
    if (!On()) return said;

    for (int i = 0; i < kMedals; ++i) {
        if (read.medals[i]) held_[i] = *read.medals[i];
    }
    if (!had_ && std::all_of(read.medals.begin(), read.medals.end(), [](const auto& m) { return m.has_value(); })) {
        had_ = held_;
    }
    if (!had_ganon_ && read.ganon) had_ganon_ = read.ganon;

    if (now_us < value_.start_us) {
        const int left = static_cast<int>((value_.start_us - now_us + 999'999) / 1'000'000);
        if (left <= 3 && left != counted_) {
            counted_ = left;
            said.push_back(std::to_string(left) + "...");
        }
    } else {
        if (!went_) {
            went_ = true;
            said.push_back(std::string("Go! Race to ") + GoalName(value_.goal) + ".");
        }
        const std::uint32_t t = static_cast<std::uint32_t>(std::max<std::uint64_t>((now_us - value_.start_us) / 100'000, 1));
        if (had_ && value_.finish == 0) {
            bool gained = false;
            for (int i = 0; i < kMedals; ++i) {
                if (!held_[i] || (*had_)[i]) continue;
                gained = true;
                if (value_.medals[i] != 0) continue;
                value_.medals[i] = t;
                last_split_ = std::string("You: ") + MedalName(i) + ", " + Clock(t);
                said.push_back(last_split_);
            }
            const bool done =
                value_.goal == Goal::forest       ? value_.medals[0] != 0
                : value_.goal == Goal::medallions ? gained && Medals() == kMedals
                                                  : had_ganon_ == false && read.ganon == true;
            if (done) {
                value_.finish = t;
                said.push_back("You finished: " + Clock(t));
            }
        }
    }

    for (const auto& [number, v] : others) {
        if (v.run != value_.run) continue;
        Value& was = seen_[number];
        for (int i = 0; i < kMedals; ++i) {
            if (v.medals[i] == 0 || was.medals[i] != 0) continue;
            last_split_ = NameOf(players, number) + ": " + MedalName(i) + ", " + Clock(v.medals[i]);
            said.push_back(last_split_);
        }
        if (v.finish != 0 && was.finish == 0) {
            said.push_back(NameOf(players, number) + " finished: " + Clock(v.finish));
        }
        was = v;
    }

    const auto gained = [](const Value& v) {
        return static_cast<int>(std::count_if(v.medals.begin(), v.medals.end(), [](auto m) { return m != 0; }));
    };
    const bool listed = std::any_of(players.begin(), players.end(), [me](const Player& p) { return p.number == me; });
    standings_.push_back({listed ? NameOf(players, me) : std::string("You"), value_.finish, gained(value_), true});
    for (const auto& p : players) {
        const auto it = others.find(p.number);
        if (p.number == me || it == others.end() || it->second.run != value_.run) continue;
        standings_.push_back({p.name, it->second.finish, gained(it->second), false});
    }
    std::stable_sort(standings_.begin(), standings_.end(), [](const Standing& a, const Standing& b) {
        if ((a.finish != 0) != (b.finish != 0)) return a.finish != 0;
        if (a.finish != 0) return a.finish < b.finish;
        return a.medals > b.medals;
    });
    return said;
}

std::vector<std::string> ResultLines(Goal goal, const std::vector<Standing>& standings, int rows) {
    std::vector<std::string> out{std::string("Race to ") + GoalName(goal)};
    const int n = static_cast<int>(standings.size());
    const int shown = n > rows ? rows - 1 : n;
    for (int i = 0; i < rows; ++i) {
        if (i < shown) {
            const Standing& s = standings[i];
            out.push_back(s.finish != 0
                              ? std::to_string(i + 1) + ". " + s.name + "   " + Clock(s.finish)
                              : s.name + "   racing, " + std::to_string(s.medals) + " medallions");
        } else {
            out.push_back(i == shown && n > rows ? "+" + std::to_string(n - shown) + " more" : std::string());
        }
    }
    return out;
}

// ---- glue ----

namespace {
struct Glue {
    std::mutex mutex;
    Race race;
    std::optional<Race> kept;   // my race over a reconnect: put back when the same run is joined again
    View view;
    Goal goal = Goal::ganon;
    bool start = false, stop = false;
    std::uint32_t epoch = 0;
};
Glue& The() {
    static Glue g;
    return g;
}
}  // namespace

View Now() {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    return g.view;
}
void RequestStart() {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    g.start = true;
}
void RequestStop() {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    g.stop = true;
}
void SetGoal(Goal goal) {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    g.goal = goal;
}
Goal GoalChoice() {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    return g.goal;
}

std::vector<std::string> Frame(bool session, bool race, bool hosting, std::uint32_t epoch, std::uint64_t now_us,
                               std::uint8_t me, std::uint8_t host, const std::vector<Player>& players,
                               const std::map<std::uint8_t, Value>& others, const Read& read,
                               std::vector<std::uint8_t>& value) {
    Glue& g = The();
    std::lock_guard lock(g.mutex);
    const bool start = std::exchange(g.start, false), stop = std::exchange(g.stop, false);
    std::vector<std::string> said;
    value.clear();
    // Another session, or one that is no race: nothing of the last one stays. A lost link alone keeps the race (the
    // clock runs on the server's time, which the next connection has again).
    if (epoch != g.epoch || (session && !race)) {
        g.epoch = epoch;
        if (g.race.On()) g.kept = g.race;
        g.race.Reset();
        g.view = View{};
    }
    if (!session || !race || me == 0 || now_us == 0) {
        if (const auto mine = g.race.Mine()) value = Encode(*mine);
        g.view.counting = false;   // no link: nobody is held
        return said;
    }
    if (start && hosting) g.race.Start(now_us, g.goal, me);
    if (stop && hosting && g.race.On()) {
        g.race.Stop();
        said.push_back("Race stopped.");
    }
    auto step = g.race.Step(now_us, me, host, players, others, read);
    said.insert(said.end(), step.begin(), step.end());
    if (const auto joined = g.race.Mine(); joined && g.kept) {
        if (g.race.On() && g.kept->Mine()->run == joined->run) g.race = *g.kept;
        g.kept.reset();
    }
    const auto mine = g.race.Mine();
    if (mine) value = Encode(*mine);
    g.view = View{g.race.On(), g.race.Counting(now_us), g.race.Finished(), mine ? mine->run : 0,
                  mine ? mine->goal : g.goal, g.race.Elapsed(now_us), g.race.Medals(), g.race.LastSplit(),
                  g.race.Standings()};
    return said;
}

}  // namespace CoopRaceClock
