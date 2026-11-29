// SPDX-License-Identifier: GPL-3.0-or-later
// Each player's Navi glow on her halo (hookshot/src/coop_navi_glow.h, patch 0054's wrap).
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "coop_navi_glow.h"

using namespace CoopNaviGlow;

namespace {

// A guest: 8-byte words and a byte area for the override's floats.
struct Fake {
    std::map<std::uint64_t, std::uint64_t> words;
    std::map<std::uint64_t, std::array<float, 3>> floats;
    int writes = 0;
    auto Read() {
        return [this](std::uint64_t a, void* out, std::size_t n) {
            const auto it = words.find(a);
            if (it == words.end() || n != sizeof(std::uint64_t)) return false;
            std::memcpy(out, &it->second, n);
            return true;
        };
    }
    auto Write() {
        return [this](std::uint64_t a, const void* in, std::size_t n) {
            if (n != sizeof(std::array<float, 3>)) return false;
            std::array<float, 3> f{};
            std::memcpy(f.data(), in, n);
            floats[a] = f;
            ++writes;
            return true;
        };
    }
    // An executor whose event belongs to `user`; returns the wrap's x0..x2 (x1 the event + 0xb8, x2 `bits`).
    std::array<std::uint64_t, 32> Emit(std::uint64_t executor, std::uint64_t event, std::uint64_t user,
                                       std::uint64_t bits) {
        words[executor + addr::kExecutorEvent] = event;
        words[event + addr::kEventUser] = user;
        std::array<std::uint64_t, 32> x{};
        x[0] = executor;
        x[1] = event + 0xb8;
        x[2] = bits;
        return x;
    }
};

constexpr std::uint64_t kOurs = 0x10000;
constexpr std::uint64_t kFairy2 = 0x20000;
constexpr std::uint64_t kOther = 0x30000;  // any other ELink user (Link, an enemy, a torch)

}  // namespace

TEST_CASE("navi glow: a Navi user's effect gets her player's glow, bit 0 set") {
    Table t;
    const std::vector<Entry> e{{kOurs, 0xFF0000}, {kFairy2, 0x2A1050}};
    t.Set(e);
    Fake g;
    auto x = g.Emit(0x1000, 0x2000, kOurs, 0);
    CHECK(Apply(t, x.data(), g.Read(), g.Write()));
    CHECK(x[2] == 1);
    CHECK(g.floats[0x2000 + 0xb8] == std::array<float, 3>{1.0f, 0.0f, 0.0f});
    // The other player's fairy: her own colour, not ours (per actor: each event's owner).
    auto y = g.Emit(0x1100, 0x2100, kFairy2, 2);
    CHECK(Apply(t, y.data(), g.Read(), g.Write()));
    CHECK(y[2] == 3);  // (bit 1, the game's alpha, kept)
    const auto f = g.floats[0x2100 + 0xb8];
    CHECK(f[0] == doctest::Approx(0x2A / 255.0));
    CHECK(f[1] == doctest::Approx(0x10 / 255.0));
    CHECK(f[2] == doctest::Approx(0x50 / 255.0));
}

TEST_CASE("navi glow: every other effect, a game colour and a failed read are untouched") {
    Table t;
    const std::vector<Entry> e{{kOurs, 0x00FF00}};
    t.Set(e);
    Fake g;
    auto other = g.Emit(0x1000, 0x2000, kOther, 0);
    CHECK_FALSE(Apply(t, other.data(), g.Read(), g.Write()));
    CHECK(other[2] == 0);
    auto game_colour = g.Emit(0x1100, 0x2100, kOurs, 1);  // the game set its own (bit 0): kept
    CHECK_FALSE(Apply(t, game_colour.data(), g.Read(), g.Write()));
    std::array<std::uint64_t, 32> unread{};
    unread[0] = 0x9000;  // no event there
    unread[1] = 0x90b8;
    CHECK_FALSE(Apply(t, unread.data(), g.Read(), g.Write()));
    CHECK(unread[2] == 0);
    CHECK(g.writes == 0);
}

TEST_CASE("navi glow: an empty table (solo with no glow chosen, wrap missing, off) never reads") {
    Table t;
    Fake g;
    int reads = 0;
    auto x = g.Emit(0x1000, 0x2000, kOurs, 0);
    CHECK_FALSE(Apply(t, x.data(), [&](std::uint64_t, void*, std::size_t) { return ++reads, false; }, g.Write()));
    CHECK(reads == 0);
    CHECK(t.Empty());
    // Set, then cleared again (the glow unset, the fairy gone): the game's colour again.
    const std::vector<Entry> e{{kOurs, 0x123456}};
    t.Set(e);
    CHECK(t.Find(kOurs) == 0x123456u);
    t.Set({});
    CHECK_FALSE(t.Find(kOurs).has_value());
    CHECK(t.Empty());
    CHECK_FALSE(t.Find(0).has_value());
}

TEST_CASE("navi glow: an actor's ELink user is [[[actor + 0x270] + 0x68] + 0x70]") {
    Fake g;
    g.words[0x5000 + 0x270] = 0x6000;
    g.words[0x6000 + 0x68] = 0x7000;
    g.words[0x7000 + 0x70] = kFairy2;
    CHECK(UserOf(0x5000, g.Read()) == kFairy2);
    CHECK(UserOf(0, g.Read()) == 0);
    CHECK(UserOf(0x5100, g.Read()) == 0);  // (nothing there)
}

TEST_CASE("navi glow: the glow's floats are each channel / 255") {
    CHECK(Floats(0xFFFFFF) == std::array<float, 3>{1.0f, 1.0f, 1.0f});
    CHECK(Floats(0x000000) == std::array<float, 3>{0.0f, 0.0f, 0.0f});
    CHECK(Floats(0x8000FF)[0] == doctest::Approx(128 / 255.0));
}
