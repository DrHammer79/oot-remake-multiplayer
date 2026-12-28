// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_boss_pieces.h"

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
const std::vector<std::pair<std::string, float>> kFloats{{"GachaInputFrameX", 7.0f},
                                                         {"GachaInputFrame", 330.0f},
                                                         {"Second", 3.0f},
                                                         {"Third", 10.0f},
                                                         {"Fourth", 14.0f}};
std::size_t Hold(Tuner& t, Game& g, std::uint64_t actor, std::uint64_t now) {
    return t.Set(actor, kHoldKeys.data(), kHoldKeys.size(), kHoldFrames, now, g.read, g.write);
}
}  // namespace

TEST_CASE("boss pieces: a value the game wrote since is the game's, and a new actor there gets its own") {
    Game g(kFloats);
    Tuner t;
    REQUIRE(Hold(t, g, Game::kActor, 1000) == 1);
    CHECK(g.F(Game::kValues) == 7.0f);  // a longer name that starts alike is not its key
    g.Put<float>(Game::kValues + 4, 300.0f);  // made again at the same address: its own value once more
    CHECK(Hold(t, g, Game::kActor, 1001) == 1);
    CHECK(g.F(Game::kValues + 4) == 480.0f);
    g.Put<float>(Game::kValues + 4, 99.0f);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 0);
    CHECK(g.F(Game::kValues + 4) == 99.0f);
}

TEST_CASE("boss pieces: a float bound to another board, or shared, is not written here") {
    Game g(kFloats);
    for (std::uint64_t i = 0; i < 5; ++i) {
        g.Zero(Game::kBinds + 16 * i, 16);
        g.Put<std::int8_t>(Game::kBinds + 16 * i, -1);
        g.Put<std::int16_t>(Game::kBinds + 16 * i + 2, static_cast<std::int16_t>(i == 3 ? 0 : -1));
    }
    g.Put<std::uint32_t>(Game::kBoard + board::kBindCount, 5);
    g.Put<std::uint64_t>(Game::kBoard + board::kBinds, Game::kBinds);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "Third"));
    CHECK(FloatAt(g.read, Game::kBoard, "Fourth") == Game::kValues + 16);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "Four"));
    g.Put<std::uint64_t>(Game::kBoard + ai::kBoardShared, 0x5000);
    CHECK_FALSE(FloatAt(g.read, Game::kBoard, "Fourth"));
    CHECK_FALSE(FloatAt(g.read, 0, "Fourth"));
}

TEST_CASE("boss pieces: a Like Like holds 8 seconds while a friend is near, its own time otherwise") {
    Game g({{"GachaInputFrame", 330.0f}});
    Tuner t;
    const auto set = [&](std::uint64_t now) {
        return t.Set(Game::kActor, kHoldKeys.data(), kHoldKeys.size(), kHoldFrames, now, g.read, g.write);
    };
    CHECK(set(1000) == 1);
    CHECK(g.F(Game::kValues) == 480.0f);
    CHECK(set(5000) == 0);
    CHECK(t.Restore(Game::kActor, g.read, g.write) == 1);  // the friend left, or went down
    CHECK(g.F(Game::kValues) == 330.0f);
    CHECK(set(6000) == 1);  // and is back
    CHECK(g.F(Game::kValues) == 480.0f);
}

TEST_CASE("boss pieces: the Like Like's hold alone is put back when the session ends") {
    Game g({{"GachaInputFrame", 330.0f}});
    Tuner t;
    CHECK_FALSE(t.Any());  // nothing written: nothing to put back
    REQUIRE(Hold(t, g, Game::kActor, 1000) == 1);
    CHECK(t.Any());
    CHECK(t.RestoreAll(g.read, g.write) == 1);
    CHECK(g.F(Game::kValues) == 330.0f);
    CHECK_FALSE(t.Any());
}
