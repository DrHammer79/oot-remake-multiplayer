// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-trial-upgrade-aura-0144 P1 (lichii/hook/coop_rogue_aura.h): the upgrade looks' table and the Keeper that keeps
// a body's leaves playing.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "coop_rogue_arsenal.h"
#include "coop_rogue_aura.h"

namespace au = CoopRogueAura;
using Type = au::Op::Type;

namespace {

constexpr std::uint64_t kBody = 0x1000;
constexpr au::Kinds kPower = au::Bit(au::Kind::power);
constexpr au::Kinds kTide = au::Bit(au::Kind::tide);

std::size_t LeafOf(std::string_view key) {
    for (std::size_t i = 0; i < au::kLeaves.size(); ++i) {
        if (au::kLeaves[i].key == key) {
            return i;
        }
    }
    return au::kLeaves.size();
}

// Runs one leaf's chain from `first` with the game's answers; the ops made, in order.
std::vector<Type> Chain(au::Keeper& k, std::optional<au::Op> first, std::vector<bool> answers) {
    std::vector<Type> made;
    std::optional<au::Op> op = first;
    std::size_t n = 0;
    while (op) {
        made.push_back(op->type);
        op = k.Done(n < answers.size() ? answers[n] : false);
        ++n;
    }
    return made;
}

}  // namespace

TEST_CASE("upgrade aura table: P1 kinds, every leaf once, rows that exist") {
    CHECK(au::KindsOf("might") == kPower);
    CHECK(au::KindsOf("haste") == kTide);
    CHECK(au::KindsOf("bomb_bloom") == 0);  // (P3)
    CHECK(au::KindsOf("nope") == 0);
    std::set<std::string_view> keys;
    for (const au::Leaf& l : au::kLeaves) {
        CHECK(keys.insert(l.key).second);  // no two kinds share a leaf name
        CHECK(l.key.size() < 0x40);        // (the game block's text room)
    }
    CHECK(LeafOf("右前腕") < au::kLeaves.size());
    CHECK(LeafOf("左前腕") < au::kLeaves.size());
    CHECK(LeafOf("水ポタ_肩_左") < au::kLeaves.size());
    CHECK(LeafOf("水ポタ_肩_右") < au::kLeaves.size());
    for (const au::RowKinds& r : au::kRowKinds) {
        const auto* row = CoopRogueArsenal::Find(r.id);
        REQUIRE(row != nullptr);
        CHECK(row->kind == CoopRogueArsenal::Kind::upgrade);
        CHECK(r.kinds != 0);
    }
    const auto owned = au::KindsOwned([](std::string_view id) { return id == "haste" ? 2 : 0; });
    CHECK(owned == kTide);
}

TEST_CASE("upgrade aura keeper: want -> find, search, emit once per leaf, playing -> no start") {
    au::Keeper k;
    std::uint64_t now = 1000;
    CHECK_FALSE(k.Step(now, 0, kBody, false));  // nothing wanted: no call
    CHECK_FALSE(k.Busy());
    // Power: both forearms started, each by find (not playing), search (found), emit.
    for (int leaf = 0; leaf < 2; ++leaf) {
        const auto op = k.Step(now, kPower, kBody, false);
        REQUIRE(op);
        CHECK(au::kLeaves[op->leaf].kind == au::Kind::power);
        CHECK(Chain(k, op, {false, true, true}) == std::vector<Type>{Type::find, Type::search, Type::emit});
        CHECK(k.Started(op->leaf));
    }
    CHECK_FALSE(k.Step(now, kPower, kBody, false));  // (both asked this check)
    CHECK(k.Busy());
    // 500 ms on: asked again, both still play -> no start.
    now += au::kCheckMs;
    for (int leaf = 0; leaf < 2; ++leaf) {
        const auto op = k.Step(now, kPower, kBody, false);
        REQUIRE(op);
        CHECK(Chain(k, op, {true}) == std::vector<Type>{Type::find});
    }
    CHECK_FALSE(k.Step(now, kPower, kBody, false));
    const auto lines = k.TakeLines();
    CHECK(std::count(lines.begin(), lines.end(), "aura power 右前腕: found") == 1);
    CHECK(std::count(lines.begin(), lines.end(), "aura power 右前腕: started") == 1);
    CHECK(std::count(lines.begin(), lines.end(), "aura power 左前腕: started") == 1);
}

TEST_CASE("upgrade aura keeper: a leaf that ended is started again and counted") {
    au::Keeper k;
    std::uint64_t now = 1000;
    const std::size_t right = LeafOf("右前腕");
    for (int leaf = 0; leaf < 2; ++leaf) {
        Chain(k, k.Step(now, kPower, kBody, false), {false, true, true});
    }
    now += au::kCheckMs;
    auto op = k.Step(now, kPower, kBody, false);
    REQUIRE(op);
    CHECK(op->leaf == right);
    CHECK(Chain(k, op, {false, true, true}) == std::vector<Type>{Type::find, Type::search, Type::emit});  // ended
    Chain(k, k.Step(now, kPower, kBody, false), {true});
    k.TakeLines();
    // The count line after 60 s: power restarted once (only one "started" line ever: once per body).
    now = 1000 + au::kCountMs;
    k.Step(now, kPower, kBody, false);  // (the first Step set the clock at 1000)
    const auto lines = k.TakeLines();
    REQUIRE_FALSE(lines.empty());
    CHECK(lines.front() == "aura: kinds 0x01, playing 2, restarted in 60 s: power 1");
}

TEST_CASE("upgrade aura keeper: a kind that goes kills its own handles only") {
    au::Keeper k;
    std::uint64_t now = 1000;
    for (int leaf = 0; leaf < 2; ++leaf) {
        Chain(k, k.Step(now, kPower | kTide, kBody, false), {false, true, true});
    }
    for (int leaf = 0; leaf < 2; ++leaf) {
        Chain(k, k.Step(now, kPower | kTide, kBody, false), {false, true, true});
    }
    // Power goes: each forearm killed by our own handle (its leaf index); Tide untouched.
    std::set<std::size_t> killed;
    for (int i = 0; i < 2; ++i) {
        const auto op = k.Step(now, kTide, kBody, false);
        REQUIRE(op);
        CHECK(op->type == Type::kill);
        CHECK(au::kLeaves[op->leaf].kind == au::Kind::power);
        killed.insert(op->leaf);
        CHECK_FALSE(k.Done(true));
    }
    CHECK(killed.size() == 2);
    CHECK_FALSE(k.Step(now, kTide, kBody, false));
    // A leaf the game itself plays but we never started is never killed.
    au::Keeper k2;
    const auto op = k2.Step(now, kPower, kBody, false);
    Chain(k2, op, {true});  // (already playing: the game's own state)
    CHECK_FALSE(k2.Started(op->leaf));
    k2.Step(now, kPower, kBody, false);
    k2.Done(true);
    CHECK_FALSE(k2.Step(now + au::kCheckMs, 0, kBody, false));  // nothing of ours to kill
    CHECK_FALSE(k2.Busy());
}

TEST_CASE("upgrade aura keeper: held -> no call, run over -> killed, idle -> no call") {
    au::Keeper k;
    std::uint64_t now = 1000;
    CHECK_FALSE(k.Step(now, kTide, kBody, true));  // held (menu, event, downed): nothing asked
    for (int leaf = 0; leaf < 2; ++leaf) {
        Chain(k, k.Step(now, kTide, kBody, false), {false, true, true});
    }
    CHECK_FALSE(k.Step(now + 10 * au::kCheckMs, 0, kBody, true));  // held: not killed yet
    CHECK(k.Busy());
    auto op = k.Step(now + 10 * au::kCheckMs, 0, kBody, false);  // (the run ends / a form: want 0)
    REQUIRE(op);
    CHECK(op->type == Type::kill);
    k.Done(true);
    op = k.Step(now + 10 * au::kCheckMs, 0, kBody, false);
    REQUIRE(op);
    CHECK(op->type == Type::kill);
    k.Done(true);
    CHECK_FALSE(k.Step(now + 20 * au::kCheckMs, 0, kBody, false));
    CHECK_FALSE(k.Busy());
}

TEST_CASE("upgrade aura keeper: a new body starts again, a refused key is asked once per body") {
    au::Keeper k;
    std::uint64_t now = 1000;
    // The left shoulder is not in this body's user (N1 false for it): said once, never asked again here.
    for (int leaf = 0; leaf < 2; ++leaf) {
        const auto op = k.Step(now, kTide, kBody, false);
        REQUIRE(op);
        const bool left = op->Key() == "水ポタ_肩_左";
        Chain(k, op, {false, !left, true});
    }
    now += au::kCheckMs;
    auto op = k.Step(now, kTide, kBody, false);
    REQUIRE(op);
    CHECK(op->Key() == "水ポタ_肩_右");
    k.Done(true);
    CHECK_FALSE(k.Step(now, kTide, kBody, false));
    auto lines = k.TakeLines();
    CHECK(std::count(lines.begin(), lines.end(), "aura tide 水ポタ_肩_左: not in this body's user") == 1);
    // A new body (a load, an age change): nothing killed (its leaves went with the old one), both asked again.
    constexpr std::uint64_t kNew = 0x2000;
    std::set<std::string_view> asked;
    for (int leaf = 0; leaf < 2; ++leaf) {
        op = k.Step(now, kTide, kNew, false);
        REQUIRE(op);
        CHECK(op->type == Type::find);
        asked.insert(op->Key());
        Chain(k, op, {false, true, true});
    }
    CHECK(asked.size() == 2);
    lines = k.TakeLines();
    CHECK(std::count(lines.begin(), lines.end(), "aura tide 水ポタ_肩_左: started") == 1);  // (once per body)
    // Forget (the Link was made again): the same.
    k.Forget();
    op = k.Step(now, kTide, kNew, false);
    REQUIRE(op);
    CHECK(op->type == Type::find);
}

TEST_CASE("upgrade aura P4: Guard / Life / Magic wear the pack key, the game's pulse only when it is missing") {
    constexpr au::Kinds kGuard = au::Bit(au::Kind::guard);
    constexpr au::Kinds kLife = au::Bit(au::Kind::life);
    constexpr au::Kinds kMagic = au::Bit(au::Kind::magic);
    for (const char* key : {"Coop_Aura_Guard", "Coop_Aura_Life", "Coop_Aura_Magic"}) {
        REQUIRE(LeafOf(key) < au::kLeaves.size());
        CHECK(au::kLeaves[LeafOf(key)].pulse_ms == 0);  // (lasting)
        CHECK_FALSE(au::kLeaves[LeafOf(key)].fallback);
    }
    for (const au::Leaf& l : au::kLeaves) {
        CHECK(l.fallback == (l.pulse_ms != 0));  // (every pulsed leaf is a fallback of a lasting key of its kind)
        if (l.fallback) {
            CHECK(std::any_of(au::kLeaves.begin(), au::kLeaves.end(),
                              [&](const au::Leaf& o) { return o.kind == l.kind && !o.fallback; }));
        }
    }
    CHECK(au::kLeaves.size() <= au::kLeavesMax);
    // The pack is in: one lasting key a kind, started once, never the game's pulse.
    {
        au::Keeper k;
        std::uint64_t now = 1000;
        std::set<std::string_view> started;
        for (int round = 0; round < 40; ++round, now += au::kCheckMs) {
            while (auto op = k.Step(now, kGuard | kLife | kMagic, kBody, false)) {
                if (op->type == Type::find && !k.Started(op->leaf)) {
                    started.insert(op->Key());
                    Chain(k, op, {false, true, true});
                } else {
                    Chain(k, op, {true});  // (still playing)
                }
            }
        }
        CHECK(started == std::set<std::string_view>{"Coop_Aura_Guard", "Coop_Aura_Life", "Coop_Aura_Magic"});
        // Guard goes: its own key killed, nothing else.
        auto op = k.Step(now, kLife | kMagic, kBody, false);
        REQUIRE(op);
        CHECK(op->type == Type::kill);
        CHECK(op->Key() == "Coop_Aura_Guard");
        k.Done(true);
    }
    // No pack (an old pack): the key is refused once, the game's leaves pulse instead, on their period.
    {
        au::Keeper k;
        std::uint64_t now = 1000;
        auto op = k.Step(now, kGuard, kBody, false);
        REQUIRE(op);
        CHECK(op->Key() == "Coop_Aura_Guard");
        CHECK(Chain(k, op, {false, false}) == std::vector<Type>{Type::find, Type::search});
        std::vector<std::string_view> emitted;
        for (int round = 0; round < 30; ++round, now += au::kCheckMs) {  // 15 s
            while (auto next = k.Step(now, kGuard, kBody, false)) {
                CHECK(next->Key() != "Coop_Aura_Guard");  // (asked once per body)
                const auto made = Chain(k, next, {false, true, true});  // (a one-shot: ended by the next check)
                if (made.back() == Type::emit) {
                    emitted.push_back(next->Key());
                }
            }
        }
        CHECK(std::count(emitted.begin(), emitted.end(), "NayruTrigger_01_L") == 3);  // (0, 6, 12 s)
        CHECK(std::count(emitted.begin(), emitted.end(), "NayruTrigger_01_R") == 3);
        const auto lines = k.TakeLines();
        CHECK(std::count(lines.begin(), lines.end(), "aura guard Coop_Aura_Guard: not in this body's user") == 1);
    }
}

TEST_CASE("upgrade aura keeper: a dropped call is asked again, no body -> no call") {
    au::Keeper k;
    std::uint64_t now = 1000;
    CHECK_FALSE(k.Step(now, kPower, 0, false));
    auto op = k.Step(now, kPower, kBody, false);
    REQUIRE(op);
    CHECK_FALSE(k.Step(now, kPower, kBody, false));  // (one call at a time)
    k.Dropped();
    auto again = k.Step(now, kPower, kBody, false);
    REQUIRE(again);
    CHECK(again->type == Type::find);
}
