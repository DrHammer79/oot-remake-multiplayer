// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage, the run's features and their one driver (coop_rogue_features.h; design-trial-six-merge-0153).
#include <doctest/doctest.h>

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "coop_rogue_features.h"

namespace {
namespace fe = CoopRogueFeatures;
namespace wire = CoopRogueWire;
using fe::Bytes;
using RS = CoopRogue::RunState;

// What the features under test do and hear (plain functions, as the real list's).
struct Seen {
    Bytes body{};       // the owner's body now
    Bytes tally{};
    Bytes ask{};        // our own ask
    std::vector<std::string> calls{};
    int steps = 0;
    std::size_t versions = 0;
};
Seen g;

std::string Hex(std::span<const std::uint8_t> b) {
    std::string s;
    for (const std::uint8_t v : b) s += (s.empty() ? "" : ".") + std::to_string(v);
    return s;
}

const std::vector<fe::Feature>& TestList() {
    static const std::vector<fe::Feature> list{
        fe::Feature{.name = "chest", .key = wire::kChestKey, .prop = true, .least = 2,
                    .pack = [](const fe::Now&) { return g.body; },
                    .on_value = [](const fe::Now&, std::uint8_t p, std::span<const std::uint8_t> b) {
                        g.calls.push_back("chest " + std::to_string(p) + " [" + Hex(b) + "]");
                    },
                    .on_wave_start = [](const fe::Now& n) { g.calls.push_back("wave " + std::to_string(n.run.wave)); },
                    .on_run_end = [](const fe::Now& n) { g.calls.push_back("end " + std::to_string(n.run.run_id)); },
                    .on_take_over = [](const fe::Now&) { g.calls.push_back("ours"); }},
        fe::Feature{.name = "tally", .key = wire::kTallyKey, .gap_ms = 2000,
                    .pack = [](const fe::Now&) { return g.tally; }},
        fe::Feature{.name = "ask", .key = wire::kAskKey, .each = true, .least = 1,
                    .pack = [](const fe::Now&) { return g.ask; },
                    .on_value = [](const fe::Now&, std::uint8_t p, std::span<const std::uint8_t> b) {
                        g.calls.push_back("ask " + std::to_string(p) + " [" + Hex(b) + "]");
                    }},
        fe::Feature{.name = "hooks only",   // (no key: no value)
                    .on_step = [](const fe::Now& n) {
                        ++g.steps;
                        g.versions = n.versions.size();
                    }},
        fe::Feature{.name = "nothing"},
    };
    return list;
}

struct World {
    fe::Driver driver{TestList()};
    fe::Now now{};
    std::uint64_t wall = 100000;
    std::map<std::string, Bytes> mine{};                                 // our values in the store
    std::map<std::pair<std::uint8_t, std::string>, Bytes> theirs{};
    std::set<std::pair<std::uint8_t, std::string>> cleared{};
    std::vector<std::uint8_t> others{};
    std::vector<std::string> log{};
    int sets = 0;
    std::string refuse{};
    fe::Io io{
        [this](std::string_view key, std::span<const std::uint8_t> v) {
            ++sets;
            if (v.empty()) mine.erase(std::string(key));
            else mine[std::string(key)] = Bytes(v.begin(), v.end());
            return refuse;
        },
        [this](std::uint8_t p, std::string_view key) -> std::optional<Bytes> {
            const auto it = theirs.find({p, std::string(key)});
            return it == theirs.end() ? std::nullopt : std::optional<Bytes>(it->second);
        },
        [this](std::uint8_t p, std::string_view key) { return cleared.contains({p, std::string(key)}); },
        [this] { return others; },
        [this](const std::string& l) { log.push_back(l); },
    };
    World() { g = Seen{}; }
    void Run(RS state, std::uint32_t id, std::uint16_t wave = 0) {
        now.run.state = state;
        now.run.run_id = id;
        now.run.wave = wave;
    }
    std::vector<std::string> Step(std::uint64_t ms = 16) {
        wall += ms;
        g.calls.clear();
        driver.Step(now, wall, io);
        return g.calls;
    }
};
using Calls = std::vector<std::string>;
}  // namespace

TEST_CASE("rogue features: solo: a wave starts once, the run ends once, nothing is sent") {
    World w;
    CHECK(w.Step().empty());   // (no run)
    CHECK(g.steps == 0);
    w.now.owner = true;
    w.now.versions = {2, 2};
    g.body = {5, 6};
    w.Run(RS::gather, 7);
    CHECK(w.Step().empty());   // (our own Start is no take-over)
    CHECK(g.steps == 1);
    CHECK(g.versions == 2);
    w.Run(RS::countdown, 7);
    CHECK(w.Step().empty());
    w.Run(RS::waves, 7, 1);
    CHECK(w.Step() == Calls{"wave 1"});
    CHECK(w.Step().empty());
    w.Run(RS::waves, 7, 2);
    CHECK(w.Step() == Calls{"wave 2"});
    w.Run(RS::over, 7, 2);
    CHECK(w.Step().empty());
    w.Run(RS::result, 7, 2);
    CHECK(w.Step().empty());
    w.Run(RS::gather, 8);      // (Again)
    CHECK(w.Step() == Calls{"end 7"});
    w.Run(RS::waves, 8, 1);
    CHECK(w.Step() == Calls{"wave 1"});
    w.now = {};
    CHECK(w.Step() == Calls{"end 8"});
    CHECK(w.Step().empty());
    CHECK(w.sets == 0);
}

TEST_CASE("rogue features: the owner sends a value on change only, with its run's tag, and clears it with the run") {
    World w;
    w.now.owner = w.now.session = true;
    w.Run(RS::waves, 7, 1);
    w.Step();
    CHECK(w.sets == 0);        // (nothing to say yet)
    g.body = {5, 6};
    w.Step();
    CHECK(w.mine["chest"] == Bytes{1, wire::RunTag(7), 5, 6});
    w.Step();
    CHECK(w.sets == 1);
    g.body = {5, 7};
    w.Step();
    CHECK(w.sets == 2);
    g.body.clear();
    w.Step();
    CHECK_FALSE(w.mine.contains("chest"));
    g.body = {1, 1};
    w.Step();
    w.now = {};
    w.Step();
    CHECK(w.mine.empty());     // (cleared with trial_run)
    const int sets = w.sets;
    w.Step();
    CHECK(w.sets == sets);
}

TEST_CASE("rogue features: a value's gap holds inside one state of the run, never a state's first or a clear") {
    World w;
    w.now.owner = w.now.session = true;
    w.Run(RS::waves, 7, 1);
    g.tally = {1};
    w.Step();
    CHECK(w.mine["tally"].back() == 1);
    g.tally = {2};
    w.Step(1000);
    CHECK(w.mine["tally"].back() == 1);
    w.Step(1000);
    CHECK(w.mine["tally"].back() == 2);
    g.tally = {3};
    w.Run(RS::over, 7, 1);
    w.Step();
    CHECK(w.mine["tally"].back() == 3);   // (the result has the last count)
    g.tally.clear();
    w.Step();
    CHECK_FALSE(w.mine.contains("tally"));
}

TEST_CASE("rogue features: the props are off while an older game is in the run, the rest goes on") {
    World w;
    w.now.owner = w.now.session = true;
    w.Run(RS::waves, 7, 1);
    g.body = {5, 6};
    g.tally = {1};
    w.Step();
    CHECK(w.mine.size() == 2);
    w.now.props = false;
    w.Step();
    CHECK_FALSE(w.mine.contains("chest"));
    CHECK(w.mine.contains("tally"));
    w.now.props = true;
    w.Step();
    CHECK(w.mine.contains("chest"));
}

TEST_CASE("rogue features: a run on alone is sent once a session is on, a refused or too long value is said once") {
    World w;
    w.now.owner = true;
    w.Run(RS::waves, 7, 1);
    g.body = {5, 6};
    w.Step();
    CHECK(w.sets == 0);
    w.now.session = true;
    w.refuse = "a 17th mod with values";
    w.Step();
    CHECK(w.sets == 1);
    g.body = {5, 7};
    w.Step();
    CHECK(w.log == Calls{"chest: value not kept: a 17th mod with values"});
    g.tally = Bytes(63, 1);
    w.Step();
    w.Step();
    CHECK(w.log.size() == 2);
    CHECK_FALSE(w.mine.contains("tally"));
}

TEST_CASE("rogue features: a guest hears its owner's value on change, only of its run, and never writes the owner's") {
    World w;
    w.now.session = true;
    w.now.from = 1;
    w.others = {1};
    g.body = {9, 9};
    w.Run(RS::waves, 7, 4);
    w.theirs[{1, "chest"}] = wire::Pack(7, Bytes{5, 6});
    CHECK(w.Step() == Calls{"chest 1 [5.6]", "wave 4"});   // (a joiner: the kept value at once)
    CHECK(w.Step().empty());
    w.theirs[{1, "chest"}] = wire::Pack(7, Bytes{5, 7, 8});  // (a longer one, a newer game's)
    CHECK(w.Step() == Calls{"chest 1 [5.7.8]"});
    w.theirs[{1, "chest"}] = wire::Pack(7, Bytes{5});        // (too short: no value)
    CHECK(w.Step() == Calls{"chest 1 []"});
    CHECK(w.Step().empty());
    w.theirs[{1, "chest"}] = wire::Pack(8, Bytes{5, 7});     // (its next run's, before its trial_run)
    CHECK(w.Step().empty());
    w.Run(RS::gather, 8);
    CHECK(w.Step() == Calls{"end 7", "chest 1 [5.7]"});
    w.theirs.erase({1, "chest"});
    w.cleared.insert({1, "chest"});
    CHECK(w.Step() == Calls{"chest 1 []"});
    CHECK(w.sets == 0);
}

TEST_CASE("rogue features: a host change: the last value stands until the new owner's comes, 3 s at most") {
    World w;
    w.now.session = true;
    w.now.from = 1;
    w.Run(RS::waves, 7, 4);
    w.theirs[{1, "chest"}] = wire::Pack(7, Bytes{5, 6});
    w.Step();
    w.theirs.clear();                       // (player 1 is gone: no clear of its own)
    CHECK(w.Step(1000).empty());
    w.now.from = 2;
    w.cleared.insert({2, "chest"});         // (player 2's own old run: its clear says nothing of this one)
    CHECK(w.Step(1000).empty());
    w.theirs[{2, "chest"}] = wire::Pack(7, Bytes{5, 6});
    CHECK(w.Step(5000).empty());            // (the same chest: no news)
    w.theirs[{2, "chest"}] = wire::Pack(7, Bytes{5, 7});
    CHECK(w.Step() == Calls{"chest 2 [5.7]"});
    // The new owner never says one: gone after kKeepMs.
    w.theirs.clear();
    w.cleared.clear();
    w.now.from = 3;
    CHECK(w.Step().empty());
    CHECK(w.Step(fe::kKeepMs - 1).empty());
    CHECK(w.Step(1) == Calls{"chest 3 []"});
    CHECK(w.Step(5000).empty());
}

TEST_CASE("rogue features: we host the run now: told once, our value goes out in the same step") {
    World w;
    w.now.session = true;
    w.now.from = 1;
    w.Run(RS::waves, 7, 4);
    w.theirs[{1, "chest"}] = wire::Pack(7, Bytes{5, 6});
    w.Step();
    g.body = {5, 6};
    w.now.owner = true;
    w.now.from = 0;
    CHECK(w.Step() == Calls{"ours"});       // (no wave again: it goes on)
    CHECK(w.mine["chest"] == wire::Pack(7, Bytes{5, 6}));
    CHECK(w.Step().empty());
    // Another player hosts our run (we came back as a guest): ours are cleared, its are read.
    w.now.owner = false;
    w.now.from = 2;
    w.theirs[{2, "chest"}] = wire::Pack(7, Bytes{5, 9});
    CHECK(w.Step() == Calls{"chest 2 [5.9]"});
    CHECK(w.mine.empty());
}

TEST_CASE("rogue features: an owner that comes back as a guest hears what stands now, whatever it had itself") {
    World w;
    w.now.owner = w.now.session = true;
    w.Run(RS::waves, 7, 4);
    g.body = {5, 6};
    w.Step();
    // Player 2 hosts our run now and its chest is gone (opened while we were away): ours goes too.
    w.now.owner = false;
    w.now.from = 2;
    CHECK(w.Step().empty());
    CHECK(w.mine.empty());
    CHECK(w.Step(fe::kKeepMs) == Calls{"chest 2 []"});
    CHECK(w.Step(5000).empty());
    // The value we heard before we hosted, heard again after we changed it: news.
    w.theirs[{2, "chest"}] = wire::Pack(7, Bytes{5, 7});
    CHECK(w.Step() == Calls{"chest 2 [5.7]"});
    w.now.owner = true;
    w.now.from = 0;
    CHECK(w.Step() == Calls{"ours"});
    w.now.owner = false;
    w.now.from = 2;
    CHECK(w.Step() == Calls{"chest 2 [5.7]"});
}

TEST_CASE("rogue features: a guest that leaves is no owner: nothing taken over, nothing sent") {
    World w;
    w.now.session = true;
    w.now.from = 1;
    g.body = {5, 6};
    g.ask = {3};
    w.Run(RS::waves, 7, 4);
    w.Step();
    CHECK(w.mine.size() == 1);              // (its ask)
    w.now.owner = true;                     // (Run::Drop)
    w.Run(RS::leaving, 7, 4);
    CHECK(w.Step().empty());
    CHECK(w.mine.empty());
    w.now = {};
    CHECK(w.Step() == Calls{"end 7"});
}

TEST_CASE("rogue features: each player's own value: every other game hears it, a player who leaves takes it along") {
    World w;
    w.now.owner = w.now.session = true;
    w.others = {2, 3};
    w.Run(RS::waves, 7, 1);
    g.ask = {4};
    w.theirs[{2, "ask"}] = wire::PackAsk(Bytes{1, 2});
    CHECK(w.Step() == Calls{"ask 2 [1.2]", "wave 1"});
    CHECK(w.mine["ask"] == Bytes{1, 4});    // (no tag)
    CHECK(w.Step().empty());
    w.theirs[{3, "ask"}] = wire::PackAsk(Bytes{8});
    w.theirs.erase({2, "ask"});
    CHECK(w.Step() == Calls{"ask 2 []", "ask 3 [8]"});
    w.others = {2};
    CHECK(w.Step() == Calls{"ask 3 []"});
}

TEST_CASE("rogue features: my kit rides trial_me") {
    CHECK(fe::MyKit() == 0);
    fe::SetMyKit(3);
    CHECK(fe::MyKit() == 3);
    fe::SetMyKit(0);
}
