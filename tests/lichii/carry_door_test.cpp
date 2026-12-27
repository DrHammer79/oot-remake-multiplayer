// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_carry_door.h"

namespace cd = CoopCarryDoor;
using Opener = cd::Opener;
using Follower = cd::Follower;

namespace {
constexpr std::uint64_t kStep = 33'000;

struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <class T>
    void Put(std::uint64_t at, T v) {
        std::uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof v);
        for (std::size_t i = 0; i < sizeof v; ++i) bytes[at + i] = b[i];
    }
    CoopDbno::Body::GuestRead Read() const {
        return [this](std::uint64_t at, void* out, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i) {
                const auto it = bytes.find(at + i);
                if (it == bytes.end()) return false;
                static_cast<std::uint8_t*>(out)[i] = it->second;
            }
            return true;
        };
    }
};

// A receiver at 0x1000 with these ActionTypes; the pick range is [0, end).
Memory Receiver(const std::vector<std::uint32_t>& types, std::int32_t end) {
    namespace at = CoopDbno::Body::attn;
    Memory m;
    m.Put<std::uint32_t>(0x1000 + at::kMode, 0);
    m.Put<std::int32_t>(0x1000 + at::kCount, static_cast<std::int32_t>(types.size()));
    m.Put<std::int32_t>(0x1000 + at::kStart, 0);
    m.Put<std::int32_t>(0x1000 + at::kEnd, end);
    m.Put<std::uint64_t>(0x1000 + at::kList, 0x2000);
    for (std::size_t i = 0; i < types.size(); ++i) {
        const std::uint64_t entry = 0x3000 + 0x10 * i, record = 0x4000 + 0x100 * i;
        m.Put<std::uint64_t>(0x2000 + 8 * i, entry);
        m.Put<std::uint64_t>(entry, record);
        m.Put<std::uint16_t>(record + at::kRecordFlags, 1);
        m.Put<std::uint32_t>(record + at::kRecordActionType, types[i]);
    }
    return m;
}

struct Carrier {
    Opener o;
    Opener::Now n;
    std::uint64_t now = 1'000'000;
    int drops = 0;
    bool menu = false;
    const char* missed = nullptr;
    Carrier() {
        n.carrying = true;
        n.who = 2;
        n.door_offered = true;
    }
    bool Tick(bool a) {
        const bool out = o.Pad(a, menu);
        const auto f = o.Frame(n, now += kStep);
        if (f.missed != nullptr) missed = f.missed;
        if (f.drop) {
            ++drops;
            n.carrying = false;
            n.who = 0;
        }
        return out;
    }
};
}  // namespace

TEST_CASE("carry door: the door in the pick range is found, and why it is not the pick") {
    const auto look = [](const Memory& m) { return cd::LookFor(m.Read(), 0x1000); };
    const auto first = look(Receiver({0, 5, 10}, 3));
    CHECK(first.look == cd::Look::first);
    CHECK(first.entry == 0x3010);
    const auto second = look(Receiver({10, 4}, 2));
    CHECK(second.look == cd::Look::not_first);
    CHECK(second.entry == 0x3010);
    CHECK(second.first_action == 10);
    const auto outside = look(Receiver({10, 4}, 1));
    CHECK(outside.look == cd::Look::out_of_range);
    CHECK(outside.entry == 0);
    CHECK(look(Receiver({10}, 1)).look == cd::Look::none);
    auto locked = Receiver({4}, 1);
    locked.Put<std::uint32_t>(0x1000 + CoopDbno::Body::attn::kMode, 2);
    CHECK(look(locked).look == cd::Look::mode);
    CHECK(cd::LookFor(locked.Read(), 0).look == cd::Look::unread);
    CHECK(cd::IsDoor(20));
    CHECK_FALSE(cd::IsDoor(14));
}

TEST_CASE("carry door: A at a door sets down first, then A reaches the game") {
    Carrier c;
    c.Tick(false);
    CHECK_FALSE(c.Tick(true));
    CHECK(c.drops == 1);
    CHECK(c.o.Partner() == 2);
    CHECK(c.o.PicksDoor());
    for (int i = 0; i < 10; ++i) CHECK_FALSE(c.Tick(true));  // hands not empty yet: A held back
    c.n.hands_empty = true;
    for (int i = 0; i < 10; ++i) CHECK_FALSE(c.Tick(false));  // no door prompt yet
    c.n.door_prompt = true;
    bool pressed = false;
    for (int i = 0; i < 3 && !pressed; ++i) pressed = c.Tick(false);
    CHECK(pressed);
    c.n.in_event = true;
    c.Tick(false);
    CHECK_FALSE(c.Tick(false));
    CHECK(c.o.At() == Opener::State::through);
    CHECK(c.o.Partner() == 2);  // out of the way for the whole event
    c.n.in_event = false;
    c.Tick(false);
    CHECK(c.o.At() == Opener::State::idle);
    CHECK(c.o.Partner() == 0);
    CHECK(c.drops == 1);
}

TEST_CASE("carry door: no door, nobody carried or in an event: A is the player's own") {
    Carrier c;
    SUBCASE("no door") { c.n.door_offered = false; }
    SUBCASE("nobody carried") { c.n.carrying = false; }
    SUBCASE("in an event") { c.n.in_event = true; }
    SUBCASE("down or not connected") { c.n.can = false; }
    c.Tick(false);
    CHECK(c.Tick(true));
    CHECK(c.Tick(true));
    CHECK(c.drops == 0);
}

TEST_CASE("carry door: A in a menu at a door is the menu's") {
    Carrier c;
    c.Tick(false);
    c.menu = true;
    CHECK(c.Tick(true));  // the menu came up this very frame
    c.Tick(false);
    CHECK(c.Tick(true));
    c.menu = false;
    CHECK(c.Tick(true));  // still held as the menu goes: no new press
    CHECK(c.drops == 0);
    CHECK(c.missed == nullptr);
    c.Tick(false);
    CHECK_FALSE(c.Tick(true));
    CHECK(c.drops == 1);
    c.menu = true;  // a menu while it goes on ends it
    c.Tick(false);
    CHECK(c.o.At() == Opener::State::idle);
    CHECK(c.Tick(true));
}

TEST_CASE("carry door: a press that is not the door's says why, once") {
    Carrier c;
    c.n.door_offered = false;
    c.n.look = cd::Look::not_first;
    c.Tick(false);
    CHECK(c.Tick(true));
    REQUIRE(c.missed != nullptr);
    CHECK(std::string(c.missed) == cd::Word(cd::Look::not_first));
    c.missed = nullptr;
    c.Tick(true);
    CHECK(c.missed == nullptr);
    c.n.carrying = false;
    c.Tick(false);
    c.Tick(true);
    CHECK(c.missed == nullptr);  // empty hands: no line
}

TEST_CASE("carry door: A held from before the door is no new press") {
    Carrier c;
    c.n.door_offered = false;
    c.Tick(true);
    c.n.door_offered = true;
    CHECK(c.Tick(true));
    CHECK(c.Tick(true));
    CHECK(c.drops == 0);
}

TEST_CASE("carry door: it gives up and A comes back, but not the press that began it") {
    Carrier c;
    c.Tick(false);
    c.Tick(true);
    SUBCASE("the prompt never comes") {
        for (std::uint64_t t = 0; t < cd::kGiveUpUs + 3 * kStep; t += kStep) c.Tick(true);
    }
    SUBCASE("we go down or the session ends") {
        c.n.can = false;
        c.Tick(true);
    }
    CHECK(c.o.At() == Opener::State::idle);
    CHECK_FALSE(c.Tick(true));
    c.Tick(false);
    c.n.can = true;
    CHECK(c.Tick(true));
}

namespace {
struct Carried {
    Follower f;
    Follower::Now n;
    std::uint64_t now = 1'000'000;
    std::optional<cd::Vec3> to;
    Carried() {
        f.SetDown(1, {0, 0, 0}, now);
        n.us = cd::Vec3{0, 0, 0};
        n.carrier = cd::Vec3{0, 0, 0.5f};
    }
    void Run(int frames) {
        for (int i = 0; i < frames && !to; ++i) to = f.Frame(n, now += kStep);
    }
    void Door(bool on) { n.carrier_event = n.carrier_passage = on; }
};
}  // namespace

TEST_CASE("carry door: the one set down goes to the carrier once the door is behind them") {
    Carried c;
    c.Run(5);
    c.Door(true);
    c.Run(100);
    CHECK_FALSE(c.to);
    c.n.carrier = cd::Vec3{0, 0, -4};
    c.Door(false);
    c.Run(20);
    REQUIRE(c.to);
    CHECK((*c.to)[2] == doctest::Approx(-4));
    c.to.reset();
    c.Run(20);
    CHECK_FALSE(c.to);  // once
}

TEST_CASE("carry door: the one set down stays where nothing calls for a move") {
    Carried c;
    SUBCASE("a plain set-down: no door follows") { c.Run(300); }
    SUBCASE("the carrier did not get through") {
        c.Door(true);
        c.Run(30);
        c.Door(false);
        c.Run(30);
    }
    SUBCASE("a boss's intro follows the door, and its own pull brings us in") {
        c.Door(true);
        c.Run(30);
        c.n.carrier = cd::Vec3{0, 0, -4};
        c.n.carrier_passage = false;
        c.Run(5);
        c.n.us = cd::Vec3{0, 0, -8};
        c.Run(5);
        c.n.carrier_event = false;
        c.Run(30);
    }
    SUBCASE("the carrier left") {
        c.Door(true);
        c.Run(30);
        c.n.carrier.reset();
        c.Run(5);
        c.Door(false);
        c.n.carrier = cd::Vec3{0, 0, -4};
        c.Run(30);
    }
    SUBCASE("we are out or lifted again") {
        c.Door(true);
        c.Run(30);
        c.n.free = false;
        c.Run(2);
        c.n.free = true;
        c.n.carrier = cd::Vec3{0, 0, -4};
        c.Door(false);
        c.Run(30);
    }
    CHECK_FALSE(c.to);
}

TEST_CASE("carry door: what only delays the move does not leave the carried player behind a door that shut") {
    Carried c;
    c.Door(true);
    c.Run(30);
    c.n.carrier = cd::Vec3{0, 0, -4};
    SUBCASE("another event of the carrier's right after the door") {
        c.n.carrier_passage = false;
        c.Run(100);
        CHECK_FALSE(c.to);
        c.n.carrier_event = false;
    }
    SUBCASE("our own menu or event, and the carrier walks on") {
        c.Door(false);
        c.n.busy = true;
        c.Run(20);
        CHECK_FALSE(c.to);
        c.n.carrier = cd::Vec3{0, 0, -40};
        c.Run(20);
        c.n.busy = false;
    }
    SUBCASE("our place not read for a moment") {
        c.n.us.reset();
        c.Door(false);
        c.Run(20);
        CHECK_FALSE(c.to);
        c.n.us = cd::Vec3{0, 0, 0};
    }
    c.Run(20);
    REQUIRE(c.to);
    CHECK((*c.to)[2] == doctest::Approx(-4));
}
