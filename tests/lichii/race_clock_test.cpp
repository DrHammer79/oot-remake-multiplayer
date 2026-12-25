// The race clock (lichii/hook/coop_race_clock.h): two games, the value each publishes going to the other.
#include <doctest/doctest.h>

#include "coop_race_clock.h"

using namespace CoopRaceClock;

namespace {
constexpr std::uint64_t kT0 = 1'000'000'000;
constexpr std::uint64_t kGo = kT0 + kCountdownUs;

Read Save(int medals = 0, bool ganon = false) {
    Read r;
    for (int i = 0; i < kMedals; ++i) r.medals[i] = i < medals;
    r.ganon = ganon;
    return r;
}
const std::vector<Player> kPlayers{{1, "Saria"}, {2, "Malon"}};

std::vector<std::string> Step(Race& race, std::uint64_t now, std::uint8_t me, const Read& read,
                              const Race* other = nullptr, std::uint8_t other_number = 0) {
    std::map<std::uint8_t, Value> others;
    if (other) {
        if (const auto v = other->Mine()) others[other_number] = *v;
    }
    return race.Step(now, me, kPlayers, others, read);
}
}  // namespace

TEST_CASE("race clock: value round trip fits one MOD_DATA value") {
    Value v{77, 123456789012345ull, Goal::medallions, false, 725, {10, 0, 30, 0, 0, 60}};
    const auto bytes = Encode(v);
    CHECK(bytes.size() == kValueBytes);
    CHECK(bytes.size() <= 64);
    CHECK(Decode(bytes) == v);
    CHECK_FALSE(Decode(std::span(bytes).first(10)).has_value());
    CHECK(Clock(40) == "0:04");
    CHECK(Clock(43600 * 1) == "1:12:40");
}

TEST_CASE("race clock: countdown, splits, finish and standings on both games") {
    Race host, guest;
    host.Start(kT0, Goal::medallions, 1);
    CHECK(Step(host, kT0, 1, Save(1)).empty());   // 5 s left: nothing yet
    Step(guest, kT0 + 1, 2, Save(), &host, 1);
    CHECK(guest.On());
    CHECK(guest.Counting(kT0 + 1));
    CHECK(Step(host, kT0 + 2'100'000, 1, Save(1)) == std::vector<std::string>{"3..."});
    CHECK(Step(host, kGo, 1, Save(1)).front() == "Go! Race to six medallions.");

    // The medal held before the race is no split; the next one is, here and on the other screen.
    CHECK(Step(host, kGo + 4'000'000, 1, Save(2)) == std::vector<std::string>{"You: Fire Medallion, 0:04"});
    CHECK(Step(guest, kGo + 5'000'000, 2, Save(), &host, 1).back() == "Saria: Fire Medallion, 0:04");
    CHECK(Step(guest, kGo + 6'000'000, 2, Save(), &host, 1).empty());

    Step(host, kGo + 9'000'000, 1, Save(6));
    CHECK(host.Finished());
    CHECK(host.Elapsed(kGo + 60'000'000) == 90);
    Step(guest, kGo + 10'000'000, 2, Save(1), &host, 1);
    REQUIRE(guest.Standings().size() == 2);
    CHECK(guest.Standings()[0].name == "Saria");
    CHECK(guest.Standings()[0].finish == 90);
    CHECK(guest.Standings()[1].medals == 1);
}

TEST_CASE("race clock: Ganon goal needs Ganon beaten during the race") {
    Race race;
    race.Start(kT0, Goal::ganon, 1);
    Step(race, kT0, 1, Save(0, true));
    Step(race, kGo + 1'000'000, 1, Save(0, true));
    CHECK_FALSE(race.Finished());   // beaten before the race
    race.Start(kT0, Goal::ganon, 1);
    Step(race, kT0, 1, Save());
    Read unread;
    Step(race, kGo, 1, unread);
    Step(race, kGo + 2'000'000, 1, Save(0, true));
    CHECK(race.Finished());
}

TEST_CASE("race clock: late joiner, stop and a second race") {
    Race host, late;
    host.Start(kT0, Goal::forest, 1);
    Step(host, kT0, 1, Save());
    Step(host, kGo + 3'000'000, 1, Save(1));
    // Joining mid-race: the clock is the same, nothing old is said again.
    CHECK(Step(late, kGo + 8'000'000, 2, Save(), &host, 1).empty());
    CHECK(late.Elapsed(kGo + 8'000'000) == 80);
    host.Stop();
    CHECK(Step(late, kGo + 9'000'000, 2, Save(), &host, 1) == std::vector<std::string>{"Race stopped."});
    CHECK_FALSE(late.On());
    Step(late, kGo + 10'000'000, 2, Save(), &host, 1);
    CHECK_FALSE(late.On());   // the stopped value does not start it again
    host.Start(kGo + 20'000'000, Goal::forest, 1);
    Step(late, kGo + 21'000'000, 2, Save(), &host, 1);
    CHECK(late.On());
    CHECK(late.Counting(kGo + 21'000'000));
}

TEST_CASE("race clock: result lines page past the card's rows") {
    std::vector<Standing> s(7);
    for (int i = 0; i < 7; ++i) s[i] = {"P" + std::to_string(i), i < 2 ? 600u + i : 0u, 1, false};
    const auto lines = ResultLines(Goal::ganon, s, 5);
    REQUIRE(lines.size() == 6);
    CHECK(lines[0] == "Race to Ganon");
    CHECK(lines[1] == "1. P0   1:00");
    CHECK(lines[3] == "P2   racing, 1 medallions");
    CHECK(lines[5] == "+3 more");
}
