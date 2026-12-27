// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>
#include "coop_test_paths.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "coop_held_bodies.h"

namespace hb = CoopHeldBodies;

namespace {
constexpr std::uint64_t kOwnMain = 0x1f7, kOwnWeight = 0x12;

// The setter as the game runs it: queued by the call, applied by the next physics step.
struct Game {
    std::vector<hb::Body> bodies{{0xb0, kOwnMain, true}, {0xc0, kOwnWeight, true}};
    std::vector<hb::Set> queued;
    void Physics() {
        for (const auto& q : queued) {
            for (auto& b : bodies) {
                if (b.body == q.first) b = {q.first, q.second, true};
            }
        }
        queued.clear();
    }
    int Frame(hb::Keeper& k, bool held, std::uint32_t id = 7) {
        k.Begin({{0xa0, id, held, bodies}});
        int calls = 0;
        while (const auto set = k.Next()) {
            queued.push_back(*set);
            for (auto& b : bodies) {
                if (b.body == set->first) b.settled = false;
            }
            k.Done();
            ++calls;
        }
        k.FrameCut();
        return calls;
    }
    bool Own() const { return bodies[0].mask == kOwnMain && bodies[1].mask == kOwnWeight; }
    bool Off() const { return bodies[0].mask == 0 && bodies[1].mask == 0; }
};

std::string Source(const char* name) {
    std::ifstream f(std::filesystem::path(COOP_TEST_SOURCE_DIR) / ".." / "lichii/hook" / name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
}  // namespace

TEST_CASE("held bodies (A289): a lifted player's bodies touch nothing while held, and get their own masks back") {
    hb::Keeper k;
    Game g;
    CHECK(g.Frame(k, false) == 0);  // never held: nothing asked, nothing kept
    CHECK(k.Size() == 0);
    CHECK(g.Frame(k, true) == 2);
    g.Physics();
    CHECK(g.Off());  // no layer left: neither the lintel nor the walls stop the carrier through it
    CHECK(g.Frame(k, true) == 0);
    g.bodies[0].mask = kOwnMain;  // the game wrote its own again while held
    CHECK(g.Frame(k, true) == 1);
    g.Physics();
    CHECK(g.Off());
    CHECK(g.Frame(k, false) == 2);  // let go: on this very frame, so a throw meets the walls
    g.Physics();
    CHECK(g.Own());
    CHECK(g.Frame(k, false) == 0);
    CHECK(k.Size() == 0);
}

TEST_CASE("held bodies (A289): let go before our own change was applied, the bodies still come back") {
    hb::Keeper k;
    Game g;
    CHECK(g.Frame(k, true) == 2);
    CHECK(g.Frame(k, false) == 0);  // no physics step yet (a pause): wait, do not take the old mask for the game's
    CHECK(k.Size() == 1);
    g.Physics();
    CHECK(g.Off());
    CHECK(g.Frame(k, false) == 2);
    g.Physics();
    CHECK(g.Own());
}

TEST_CASE("held bodies (A289): unread for a while it is kept, another actor at its address is not touched") {
    hb::Keeper k;
    Game g;
    g.Frame(k, true);
    g.Physics();
    k.Begin({});  // a load: not seen
    CHECK_FALSE(k.Next());
    k.FrameCut();
    k.Begin({{0xa0, 7, false, {}}});  // seen, its bodies not read
    CHECK_FALSE(k.Next());
    k.FrameCut();
    CHECK(k.Size() == 1);
    Game other = g;
    CHECK(other.Frame(k, false, 8) == 0);  // same address, another id
    CHECK(k.Size() == 0);
}

TEST_CASE("held bodies (A289): held with its bodies not read yet, it stays one entry until let go") {
    hb::Keeper k;
    k.Begin({{0xa0, 7, true, {}}});
    k.FrameCut();
    CHECK(k.Size() == 1);
    k.Begin({{0xa0, 7, false, {{0xb0, 5, true}}}});
    CHECK_FALSE(k.Next());
    CHECK(k.Size() == 0);
}

TEST_CASE("held bodies (A289): two held players at once, one let go") {
    hb::Keeper k;
    k.Begin({{0xa0, 1, true, {{0xb0, 5, true}}}, {0xa1, 2, true, {{0xb1, 6, true}}}});
    std::vector<hb::Set> calls;
    while (const auto s = k.Next()) {
        calls.push_back(*s);
        k.Done();
    }
    k.FrameCut();
    CHECK(calls == std::vector<hb::Set>{{0xb0, 0}, {0xb1, 0}});
    k.Begin({{0xa0, 1, false, {{0xb0, 0, true}}}, {0xa1, 2, true, {{0xb1, 0, true}}}});
    REQUIRE(k.Next());
    CHECK(*k.Next() == hb::Set{0xb0, 5});
    k.Done();
    CHECK_FALSE(k.Next());
    k.FrameCut();
    // The one let go is forgotten on the frame after its last call; the other stays off.
    k.Begin({{0xa0, 1, false, {{0xb0, 5, true}}}, {0xa1, 2, true, {{0xb1, 0, true}}}});
    CHECK_FALSE(k.Next());
    k.FrameCut();
    CHECK(k.Size() == 1);
}

TEST_CASE("held bodies: the one set down at a door leaves the players' layers only and keeps the ground") {
    namespace ad = CoopFormAnchor::addr;
    constexpr std::uint64_t kGround = 1;
    static_assert((CoopHvPossess::kCarriedOffBits & kGround) == 0);
    hb::Keeper k{CoopHvPossess::kCarriedOffBits};
    const std::uint64_t own = kGround | ad::kCharacterBit | ad::kPlayerBit;
    CHECK_FALSE(k.Keeps(0xa0));
    k.Begin({{0xa0, 7, true, {{0xb0, own, true}}}});
    REQUIRE(k.Next());
    CHECK(*k.Next() == hb::Set{0xb0, kGround});
    k.Done();
    k.FrameCut();
    CHECK(k.Keeps(0xa0));
    k.Begin({{0xa0, 7, false, {{0xb0, kGround, true}}}});
    REQUIRE(k.Next());
    CHECK(*k.Next() == hb::Set{0xb0, own});
}

TEST_CASE("held bodies (A289): the step runs for our Link and for every copy, on the game's own word") {
    const std::string src = Source("coop_objects.cpp");
    CHECK(src.find("CoopCallerOrders::kHeldBodies") != std::string::npos);
    const auto a = src.find("std::optional<CoopPuppet::Call> HeldBodiesCaller(CoopPuppet::Guest& guest, bool after_call) {");
    REQUIRE(a != std::string::npos);
    const std::string fn = src.substr(a, src.find("\n}\n", a) - a);
    CHECK(fn.find("CoopPuppet::OurLinkLifterHeld()") != std::string::npos);
    CHECK(fn.find("CoopPuppet::TakeLiftCopies()") != std::string::npos);
    CHECK(fn.find("kStatePresent") != std::string::npos);
    // carry-doors-2: the passenger's sensors on the layers a door's checker looks at, every call and every end wired.
    CHECK(fn.find("SensorsOnLayers(guest, actor, CoopCarryDoor::kDoorCheckMask)") != std::string::npos);
    CHECK(fn.find("door_sensor_keeper.KeepsBody(actor, body)") != std::string::npos);
    CHECK(fn.find("for (const u64 actor : door_sensor_keeper.Actors()) see_sensors(actor, false);") != std::string::npos);
    CHECK(fn.find("CoopLiftPlayerGame::DoorPassenger()") != std::string::npos);
    for (const char* call : {"door_sensor_keeper.Reset()", "door_sensor_keeper.FrameCut()", "door_sensor_keeper.Begin(",
                             "door_sensor_keeper.Next()", ": door_sensor_keeper).Done()"}) {
        CAPTURE(call);
        CHECK(fn.find(call) != std::string::npos);
    }
}
