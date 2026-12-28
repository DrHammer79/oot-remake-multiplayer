// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_boss_pieces.h"
#include "coop_enhance.h"

using namespace CoopBossPieces;

namespace {
namespace ai = CoopPivot::ai;

// An actor at 0x1000 whose AI (its BSA) runs one graph with a board of floats, laid out as the game's.
struct Game {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <typename T>
    void Put(std::uint64_t at, T v) {
        std::uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof v);
        for (std::size_t i = 0; i < sizeof v; ++i) bytes[at + i] = b[i];
    }
    void Zero(std::uint64_t at, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) bytes[at + i] = 0;
    }
    void Text(std::uint64_t at, const std::string& s) {
        for (std::size_t i = 0; i <= s.size(); ++i) bytes[at + i] = static_cast<std::uint8_t>(s.c_str()[i]);
    }
    float F(std::uint64_t at) const {
        float v = 0;
        read(at, &v, 4);
        return v;
    }
    Read read = [this](std::uint64_t at, void* out, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(at + i);
            if (it == bytes.end()) return false;
            static_cast<std::uint8_t*>(out)[i] = it->second;
        }
        return true;
    };
    Write write = [this](std::uint64_t at, float v) {
        Put(at, v);
        return true;
    };

    static constexpr std::uint64_t kActor = 0x1000, kBoard = 0x10800, kValues = 0x10a00, kBinds = 0x10b00;
    explicit Game(const std::vector<std::pair<std::string, float>>& floats) {
        Zero(0x1000, 0x7000);
        Put<std::uint64_t>(kActor + ai::kActorComponents, 0x2000);
        Put<std::uint64_t>(0x2000 + ai::kComponentAi, 0x3000);
        Put<std::uint64_t>(0x3000 + ai::kAiRunners, 0x3400);
        Put<std::uint32_t>(0x3400, 1);
        Put<std::uint64_t>(0x3400 + ai::kRunnersEntries, 0x3500);
        Put<std::uint64_t>(0x3500, 0x3600);
        Put<std::uint64_t>(0x3600 + ai::kEntryRunner, 0x3700);
        Put<std::uint64_t>(0x3700 + ai::kRunnerState, 0x3800);
        Put<std::uint64_t>(0x3800, 0x3900);
        Put<std::int32_t>(0x3900 + ai::kStateCount, 1);
        Put<std::uint64_t>(0x3900 + ai::kStateNodes, 0x3a00);
        Put<std::uint64_t>(0x3a00, 0x4000);
        Put<std::uint64_t>(0x4000 + ai::kNodeGraph, 0x10000);
        const std::uint64_t graph = 0x10000, file = 0x10100, raw = 0x10200, names = 0x10600;
        Zero(graph, 0x1000);
        Put<std::uint64_t>(graph + ai::kGraphFile, file);
        Put<std::uint64_t>(graph + ai::kGraphBoard, kBoard);
        Put<std::uint32_t>(graph + ai::kGraphNodeCount, 1);
        Put<std::uint64_t>(graph + ai::kGraphNodes, 0x10c00);
        Put<std::uint64_t>(0x10c00, 0x4000);
        Put<std::uint64_t>(file + ai::kFileBytes, raw);
        Put<std::uint64_t>(file + ai::kFileNames, names);
        Put<std::int32_t>(raw + ai::kBytesStrings, 0x100);
        Text(raw + 0x100, "Test.root");
        Put<std::uint64_t>(kBoard + ai::kBoardFile, file);
        Put<std::uint16_t>(names + board::kNamesF32, static_cast<std::uint16_t>(floats.size()));
        Put<std::uint32_t>(kBoard + board::kCount, static_cast<std::uint32_t>(floats.size()));
        Put<std::uint64_t>(kBoard + board::kValues, kValues);
        for (std::size_t i = 0; i < floats.size(); ++i) {
            const auto off = static_cast<std::uint32_t>(0x40 * (i + 1));
            Text(raw + 0x100 + off, floats[i].first);
            Put<std::uint32_t>(names + ai::kNamesEntries + 8 * i, off | 0x40000000u);
            Put<float>(kValues + 4 * i, floats[i].second);
        }
    }
};
std::size_t Turn(Tuner& t, Game& g, std::uint64_t now) {
    return t.Set(Game::kActor, kGanonTurnKeys.data(), kGanonTurnKeys.size(), Tuner::Mode::times, kGanonTurn, kTurnRange,
                 now,
                 g.read, g.write);
}
const std::vector<std::pair<std::string, float>> kGanonFloats{{"WalkRotateSpeedX", 7.0f},
                                                              {"BasicAttackMaxRotSpeed", 2.793f},
                                                              {"ClimaxBasicAttackMaxRotSpeed", 2.985f},
                                                              {"WalkRotateSpeed", 0.5236f},
                                                              {"RunRotateSpeed", 1.047f}};  // as read in the game: radians a second
}  // namespace

TEST_CASE("boss pieces: Ganon turns 15% faster, once, and as the game has him afterwards") {
    Game g(kGanonFloats);
    Tuner t;
    CHECK(Turn(t, g, 1000) == 4);
    CHECK(g.F(Game::kValues) == 7.0f);  // a longer name that starts alike is not his key
    CHECK(g.F(Game::kValues + 4) == doctest::Approx(3.21195f));
    CHECK(g.F(Game::kValues + 8) == doctest::Approx(3.43275f));
    CHECK(g.F(Game::kValues + 12) == doctest::Approx(0.60214f));
    CHECK(g.F(Game::kValues + 16) == doctest::Approx(1.20405f));
    CHECK(Turn(t, g, 9000) == 0);  // never twice
    CHECK(g.F(Game::kValues + 12) == doctest::Approx(0.60214f));
    CHECK(t.RestoreAll(g.read, g.write) == 4);
    CHECK(g.F(Game::kValues + 4) == 2.793f);
    CHECK(g.F(Game::kValues + 16) == 1.047f);
    CHECK_FALSE(t.Any());
}

TEST_CASE("boss pieces: a value the game wrote since is the game's, and a new actor there gets its own") {
    Game g(kGanonFloats);
    Tuner t;
    REQUIRE(Turn(t, g, 1000) == 4);
    g.Put<float>(Game::kValues + 12, 0.5236f);  // made again at the same address: its own value once more
    CHECK(Turn(t, g, 1001) == 1);
    CHECK(g.F(Game::kValues + 12) == doctest::Approx(0.60214f));
    g.Put<float>(Game::kValues + 12, 99.0f);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 3);
    CHECK(g.F(Game::kValues + 12) == 99.0f);
}

TEST_CASE("boss pieces: a float bound to another board, or shared, is not written here") {
    Game g(kGanonFloats);
    for (std::uint64_t i = 0; i < 5; ++i) {
        g.Zero(Game::kBinds + 16 * i, 16);
        g.Put<std::int8_t>(Game::kBinds + 16 * i, -1);
        g.Put<std::int16_t>(Game::kBinds + 16 * i + 2, static_cast<std::int16_t>(i == 3 ? 0 : -1));
    }
    g.Put<std::uint32_t>(Game::kBoard + board::kBindCount, 5);
    g.Put<std::uint64_t>(Game::kBoard + board::kBinds, Game::kBinds);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "WalkRotateSpeed"));
    CHECK(FloatAt(g.read, Game::kBoard, "RunRotateSpeed") == Game::kValues + 16);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "RunRotate"));
    g.Put<std::uint64_t>(Game::kBoard + ai::kBoardShared, 0x5000);
    CHECK(FloatAt(g.read, Game::kBoard, "RunRotateSpeed") == Game::kValues + 16);  // its bit is not set
    g.Put<std::uint64_t>(0x5000 + board::kSharedF32, 1ull << 4);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "RunRotateSpeed"));  // the game's own setter leaves it alone
    CHECK_FALSE(FloatAt(g.read, 0, "RunRotateSpeed"));
}

TEST_CASE("boss pieces: Ganon's fight is asked open, told its first lost life, and over when he is gone") {
    std::vector<std::string> calls;
    bool on = false;
    const FightCalls fight{[&](std::uint64_t id) { calls.push_back("on " + std::to_string(id)); return on; },
                           [&](std::uint64_t id) { calls.push_back("hurt " + std::to_string(id)); },
                           [&](std::uint64_t id) { calls.push_back("over " + std::to_string(id)); }};
    OpenFights f;
    CHECK_FALSE(f.Step(7, false, fight));  // alone so far: nothing fixes it
    f.Keep({7}, fight);
    on = true;                             // the second game is in before the first damage
    CHECK(f.Step(7, false, fight));
    CHECK(f.Step(7, true, fight));
    CHECK(calls == std::vector<std::string>{"on 7", "on 7", "on 7", "hurt 7"});
    calls.clear();
    f.Keep({}, fight);                     // dead or gone
    f.Keep({}, fight);
    CHECK(calls == std::vector<std::string>{"over 7"});
}

TEST_CASE("boss pieces: a Like Like holds 8 seconds while a friend is near, its own time otherwise") {
    Game g({{"GachaInputFrame", 330.0f}});
    Tuner t;
    const auto set = [&](std::uint64_t now) {
        return t.Set(Game::kActor, kHoldKeys.data(), kHoldKeys.size(), Tuner::Mode::value, kHoldFrames, kHoldRange,
                 now, g.read, g.write);
    };
    CHECK(set(1000) == 1);
    CHECK(g.F(Game::kValues) == 480.0f);
    CHECK(set(5000) == 0);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 1);  // the friend left, or went down
    CHECK(g.F(Game::kValues) == 330.0f);
    CHECK(set(6000) == 1);  // and is back
    CHECK(g.F(Game::kValues) == 480.0f);
}

namespace {
constexpr std::uint64_t kParam = 0x20000;  // a parameter file's object
// As the game has GachaInputFrame: 0 on the board, the file's value behind its bind, its bit set in the shared mask.
Game FromFile(const std::string& key, float value) {
    Game g({{key, 0.0f}});
    g.Zero(Game::kBinds, 16);
    g.Put<std::int8_t>(Game::kBinds, -1);
    g.Put<std::int16_t>(Game::kBinds + 2, -1);
    g.Put<std::uint64_t>(Game::kBinds + board::kBindParam, kParam);
    g.Put<std::uint32_t>(Game::kBoard + board::kBindCount, 1);
    g.Put<std::uint64_t>(Game::kBoard + board::kBinds, Game::kBinds);
    g.Put<std::uint64_t>(Game::kBoard + ai::kBoardShared, 0x5000);
    g.Put<std::uint64_t>(0x5000 + board::kSharedF32, 1);
    g.Put<float>(kParam, value);
    // A second actor with the same AI file, so the same parameter object.
    g.Zero(0x9000, 0x400);
    g.Put<std::uint64_t>(0x9000 + ai::kActorComponents, 0x2000);
    return g;
}
}  // namespace

TEST_CASE("boss pieces: a Like Like's hold time is its parameter file's, put back after the actor is gone") {
    Game g = FromFile("GachaInputFrame", 330.0f);
    Tuner t;
    CHECK(t.Set(Game::kActor, kHoldKeys.data(), kHoldKeys.size(), Tuner::Mode::value, kHoldFrames, kHoldRange,
                 1000, g.read, g.write) == 1);
    CHECK_FALSE(t.Missed(Game::kActor, 1000));
    CHECK(g.F(kParam) == 480.0f);
    CHECK(g.F(Game::kValues) == 0.0f);
    g.Zero(Game::kBoard, 0x200);  // the actor and its board are gone, the file is still loaded
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 1);
    CHECK(g.F(kParam) == 330.0f);
}

TEST_CASE("boss pieces: a float that is not found is told once per actor, after 5 s of looks") {
    Game g({{"Other", 1.0f}});
    Tuner t;
    const auto missed = [&](std::uint64_t now) {
        CHECK(t.Set(Game::kActor, kHoldKeys.data(), kHoldKeys.size(), Tuner::Mode::value, kHoldFrames, kHoldRange,
                 now,
                    g.read, g.write) == 0);
        return t.Missed(Game::kActor, now);
    };
    CHECK_FALSE(missed(1000));
    CHECK_FALSE(missed(5900));
    CHECK(missed(6000));
    CHECK_FALSE(missed(7000));
    t.Restore(Game::kActor, g.read, g.write);  // the friend walks off and comes back
    CHECK_FALSE(missed(8000));
    CHECK_FALSE(missed(14000));
    t.Forget();
    CHECK_FALSE(missed(20000));
    CHECK(missed(25000));
}

TEST_CASE("boss pieces: the log has the old and new value, and a value out of range is left alone") {
    Game g = FromFile("GachaInputFrame", 330.0f);
    Tuner t;
    const auto set = [&](std::uint64_t now) {
        return t.Set(Game::kActor, kHoldKeys.data(), kHoldKeys.size(), Tuner::Mode::value, kHoldFrames, kHoldRange,
                     now, g.read, g.write);
    };
    CHECK(set(1000) == 1);
    CHECK(t.Wrote() == "GachaInputFrame 330 to 480");
    CHECK(t.Odd().empty());
    CHECK(set(1100) == 0);
    CHECK(t.Wrote().empty());
    t.Restore(Game::kActor, g.read, g.write);
    g.Put<float>(kParam, 0.25f);
    CHECK(set(2000) == 0);
    CHECK(t.Odd() == "GachaInputFrame 0.25");
    CHECK(g.F(kParam) == 0.25f);
    CHECK(set(9000) == 0);
    CHECK(t.Odd().empty());                       // told once
    CHECK_FALSE(t.Missed(Game::kActor, 9000));  // (it was found)
}

TEST_CASE("boss pieces: two bodies of one parameter file change it once, and the last one puts it back") {
    Game g = FromFile("WalkRotateSpeed", 0.5236f);
    Tuner t;
    const auto turn = [&](std::uint64_t actor, std::uint64_t now) {
        return t.Set(actor, kGanonTurnKeys.data(), kGanonTurnKeys.size(), Tuner::Mode::times, kGanonTurn, kTurnRange,
                 now, g.read, g.write);
    };
    CHECK(turn(Game::kActor, 1000) == 1);
    CHECK(turn(0x9000, 1000) == 0);
    CHECK(turn(0x9000, 9000) == 0);
    CHECK(g.F(kParam) == doctest::Approx(0.60214f));
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 0);
    CHECK(g.F(kParam) == doctest::Approx(0.60214f));
    CHECK(t.Restore(0x9000, g.read, g.write) == 1);
    CHECK(g.F(kParam) == 0.5236f);
    // Loaded again with both there: set once more, and still put back only by the last.
    CHECK(turn(Game::kActor, 12000) == 1);
    CHECK(turn(0x9000, 12000) == 0);
    g.Put<float>(kParam, 0.5236f);
    CHECK(turn(Game::kActor, 13000) == 1);
    CHECK(turn(0x9000, 13000) == 0);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 0);
    CHECK(t.Restore(0x9000, g.read, g.write) == 1);
    CHECK(g.F(kParam) == 0.5236f);
    // Loaded again meanwhile: the game's value is not touched, and is what the next change starts from.
    CHECK(turn(Game::kActor, 20000) == 1);
    g.Put<float>(kParam, 20.0f);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 0);
    CHECK(g.F(kParam) == 20.0f);
}

TEST_CASE("boss pieces: after a load Ganon's hurt fight is over and asked anew") {
    CoopEnhance::Fights fights;
    const auto key = [](std::uint64_t id) { return CoopEnhance::Key{CoopEnhance::Kind::enemy, id}; };
    const FightCalls calls{[&](std::uint64_t id) { return fights.Ask(key(id), 16, true).on; },
                           [&](std::uint64_t id) { fights.Hurt(key(id)); },
                           [&](std::uint64_t id) { fights.End(key(id)); }};
    OpenFights f;
    f.Step(7, true, calls);  // hurt: fixed
    fights.TakeOut();
    fights.Scene(std::nullopt);  // one frame without a scene is no load: the fight goes on
    f.Step(7, true, calls);
    CHECK(fights.TakeOut().empty());
    for (int i = 0; i < CoopEnhance::Fights::kNoSceneFrames; ++i) fights.Scene(std::nullopt);  // the load
    f.Step(7, false, calls);
    const auto out = fights.TakeOut();
    REQUIRE(out.size() == 2);
    CHECK(out[0].state == coop::protocol::EnhanceState::over);
    CHECK(out[1].state == coop::protocol::EnhanceState::start);
}
