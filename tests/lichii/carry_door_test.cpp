// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_carry_door.h"
#include "coop_held_bodies.h"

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
    for (std::size_t i = 0; i < at::kEndMoreSlots; ++i) m.Put<std::int32_t>(0x1000 + at::kEndMore + 4 * i, -1);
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
    std::string said;  // the last step's line
    Carrier() {
        n.carrying = true;
        n.who = 2;
        n.door_offered = true;
    }
    bool Tick(bool a) {
        const bool out = o.Pad(a, menu);
        const auto f = o.Frame(n, now += kStep);
        if (f.missed != nullptr) missed = f.missed;
        if (f.said != nullptr) said = f.said;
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
    // The one set down stands nearer ('Pick Up'): the pick still answers the door, but only one the game lists.
    CHECK(outside.Pick() == 0x3010);
    CHECK(second.Pick() == 0x3010);
    CHECK(look(Receiver({10}, 1)).Pick() == 0);
    CHECK(look(Receiver({10}, 1)).look == cd::Look::none);
    auto locked = Receiver({4}, 1);
    locked.Put<std::uint32_t>(0x1000 + CoopDbno::Body::attn::kMode, 2);
    CHECK(look(locked).look == cd::Look::mode);
    CHECK(cd::LookFor(locked.Read(), 0).look == cd::Look::unread);
    CHECK(cd::IsDoor(20));
    CHECK_FALSE(cd::IsDoor(14));
}

namespace {
constexpr std::uint64_t kDoor = 0x10000, kLink = 0x20000, kSender = 0x31000, kRecord = 0x32000;

// An actor at (x, y, z) that looks along (sin, cos) of `yaw`.
void Stand(Memory& m, std::uint64_t actor, float x, float y, float z, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    const float place[3] = {x, y, z}, turn[9] = {c, 0, s, 0, 1, 0, -s, 0, c};
    for (int i = 0; i < 3; ++i) m.Put(actor + cd::door_addr::kPosition + 4 * i, place[i]);
    for (int i = 0; i < 9; ++i) m.Put(actor + cd::door_addr::kRotation + 4 * i, turn[i]);
}

// A door at (10, 2, -5) turned by `yaw`, with an attention sender of one client.
Memory Door(float yaw, std::uint32_t action = 5) {
    Memory m;
    Stand(m, kDoor, 10.0f, 2.0f, -5.0f, yaw);
    m.Put<std::uint64_t>(kDoor + CoopDbno::Body::addr::kActorComponents, 0x30000);
    m.Put<std::uint64_t>(0x30000 + cd::sender::kComponentSender, kSender);
    m.Put<std::uint32_t>(kSender + cd::sender::kInvalid, 0);
    m.Put<std::uint8_t>(kSender + cd::sender::kActionOff + 5, 0);
    m.Put<std::uint8_t>(kSender + cd::sender::kActionsOff, 0);
    m.Put<std::uint64_t>(kSender + cd::sender::kClientsOff, 0);
    m.Put<std::int32_t>(kSender + cd::sender::kCount, 1);
    m.Put<std::uint64_t>(kSender + cd::sender::kRecords, kRecord);
    m.Put<std::uint16_t>(kRecord + CoopDbno::Body::attn::kRecordFlags, 5);
    m.Put<std::uint32_t>(kRecord + cd::sender::kRecordKind, 1);
    m.Put<std::uint32_t>(kRecord + CoopDbno::Body::attn::kRecordActionType, action);
    return m;
}

// Link at (along, before) in the door's own frame, turned by `turn` from looking along the door's +Z.
cd::Near At(Memory m, const char* name, float yaw, float along, float before, float turn, float up = 0.0f) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    Stand(m, kLink, 10.0f + along * c + before * s, 2.0f + up, -5.0f - along * s + before * c, yaw + turn);
    return cd::NearDoor(m.Read(), kDoor, *cd::KindOf(name), kLink);
}
constexpr float kPi = 3.14159265f;
constexpr const char* kPlain = "Obj_ForestTemple_Door_A_01";
constexpr const char* kShutter = "Obj_ForestTemple_SwitchShutter_A_04";
}  // namespace

TEST_CASE("carry door: only dungeon doors and shutters are looked for") {
    CHECK(cd::KindOf(kPlain));
    CHECK(cd::KindOf("Obj_FireTemple_Door_A_01"));
    CHECK(cd::KindOf("Obj_SwitchShutter_A_01"));
    CHECK(cd::KindOf(kShutter));
    CHECK_FALSE(cd::KindOf("Obj_Kakariko_Door_A_01"));  // no door event: they would be left behind
    CHECK_FALSE(cd::KindOf("Obj_DoorChainLock_A_01"));
    CHECK_FALSE(cd::KindOf("Obj_Goron_SwitchShutterCheckActor"));
    CHECK_FALSE(cd::KindOf("Player_Adult"));
    CHECK_FALSE(cd::KindOf(""));
}

TEST_CASE("carry door: with no door in the attention list, the door Link stands at and faces is found by its actor") {
    for (const float yaw : {0.0f, 0.5f * kPi, 2.0f, -1.0f}) {
        CAPTURE(yaw);
        const auto m = Door(yaw);
        // A hinge door: the way is beside the actor's place, from both rooms.
        CHECK(At(m, kPlain, yaw, -0.75f, -1.0f, 0.0f) == cd::Near::usable);
        CHECK(At(m, kPlain, yaw, -0.75f, 1.0f, kPi) == cd::Near::usable);
        CHECK(At(m, kPlain, yaw, 0.75f, -1.0f, 0.0f) == cd::Near::none);  // the wall on the hinge's other side
        // A shutter (a boss door too): the way is at its place.
        CHECK(At(m, kShutter, yaw, 0.0f, -1.2f, 0.0f) == cd::Near::usable);
        CHECK(At(m, kShutter, yaw, 0.0f, 1.2f, kPi + 0.5f) == cd::Near::usable);
        // Away from it, or on another floor: no door, A throws.
        CHECK(At(m, kShutter, yaw, 0.0f, -2.0f, 0.0f) == cd::Near::none);
        CHECK(At(m, kShutter, yaw, 1.5f, -1.0f, 0.0f) == cd::Near::none);
        CHECK(At(m, kShutter, yaw, 0.0f, -1.0f, 0.0f, 3.0f) == cd::Near::none);
        // Turned away or along the wall: A is the player's own, to set down or throw.
        CHECK(At(m, kShutter, yaw, 0.0f, -1.0f, kPi) == cd::Near::turned);
        CHECK(At(m, kShutter, yaw, 0.0f, -1.0f, 0.5f * kPi) == cd::Near::turned);
    }
}

TEST_CASE("carry door: as played, the attention list is empty while carrying: A at the door still starts it") {
    const auto press = [](const Memory& door, float turn) {
        Carrier c;
        const auto look = cd::LookFor(Receiver({}, -1).Read(), 0x1000).look;
        CHECK(look == cd::Look::none);
        c.n.look = look;
        c.n.door_offered = cd::AtDoor(look, At(door, kShutter, 0.0f, 0.0f, -1.0f, turn));
        c.Tick(false);
        const bool a = c.Tick(true);  // (true: the press is the game's: set down or throw)
        CHECK(a == (c.drops == 0));
        return c.drops;
    };
    CHECK(press(Door(0.0f), 0.0f) == 1);
    CHECK(press(Door(0.0f), kPi) == 0);
    auto barred = Door(0.0f);
    barred.Put<std::uint32_t>(kSender + cd::sender::kInvalid, 1);
    CHECK(press(barred, 0.0f) == 0);
}

TEST_CASE("carry door: a door the game does not let be opened now is not used") {
    const auto at = [](const Memory& m) { return At(m, kShutter, 0.0f, 0.0f, -1.0f, 0.0f); };
    CHECK(at(Door(0.0f)) == cd::Near::usable);
    auto barred = Door(0.0f);
    barred.Put<std::uint32_t>(kSender + cd::sender::kInvalid, 1);
    CHECK(at(barred) == cd::Near::shut);
    auto off = Door(0.0f);
    off.Put<std::uint16_t>(kRecord + CoopDbno::Body::attn::kRecordFlags, 4);
    CHECK(at(off) == cd::Near::shut);
    CHECK(at(Door(0.0f, 24)) == cd::Near::shut);  // a chain lock's own 'open'
    CHECK(at(Door(0.0f, 4)) == cd::Near::shut);
    auto unread = Door(0.0f);
    unread.Put<std::uint64_t>(0x30000 + cd::sender::kComponentSender, 0);
    CHECK(at(unread) == cd::Near::shut);
    CHECK(cd::NearDoor(unread.Read(), kDoor, *cd::KindOf(kShutter), 0) == cd::Near::none);
}

namespace {
cd::Found FoundAt(Memory m, float beside, float before, float turn = 0.0f) {
    Stand(m, kLink, 10.0f + beside, 2.0f, -5.0f + before, turn);
    return cd::FindDoor(m.Read(), kDoor, *cd::KindOf(kShutter), kLink);
}

// A door as its AI runs it each frame: 'Open' is on while the door may be opened and nothing is in the way, that is no
// sensor before it on a layer its checker looks at (a mask of 0: the sensor meets nothing).
struct AiDoor {
    Memory m = Door(0.0f);
    bool may_open = true;  // DoSendAttention: not locked, barred or shut in a fight
    std::uint32_t layer = 3;   // the copy's target: Enemy with PvP on, NoHit with it off
    CoopHeldBodies::Body target{0xb0, 0x7ffffff, true};
    void Frame() {
        const bool blocked = cd::BlocksDoor(layer) && target.mask != 0;
        const bool on = may_open && !blocked;
        m.Put<std::uint8_t>(kSender + cd::sender::kActionOff + 5, on ? 0 : 1);
        m.Put<std::uint16_t>(kRecord + CoopDbno::Body::attn::kRecordFlags, on ? 5 : 4);
    }
    cd::Found Look() const { return FoundAt(m, 0.0f, -1.0f); }
};
// HeldBodiesCaller's rule for the sensors, one frame.
void Sensors(CoopHeldBodies::Keeper& k, AiDoor& d, std::uint8_t player, std::uint8_t passenger) {
    const bool off = passenger != 0 && player == passenger;
    if (off || k.Keeps(0xa0)) {
        std::vector<CoopHeldBodies::Body> on_door_layers;
        if (cd::BlocksDoor(d.layer)) on_door_layers.push_back(d.target);
        k.Begin({{0xa0, 7, off, on_door_layers}});
    }
    while (const auto set = k.Next()) {
        d.target.mask = set->second;
        k.Done();
    }
    k.FrameCut();
}
}  // namespace

TEST_CASE("carry door: the carried player's own target shut the door, and with it off for them the door opens") {
    AiDoor d;
    d.Frame();
    CHECK(d.Look().near == cd::Near::shut);  // as played: carried, or set down before it
    CoopHeldBodies::Keeper k;
    Sensors(k, d, 2, cd::Passenger(0, 2, true));  // in our hands, a door near
    d.Frame();
    CHECK(d.Look().near == cd::Near::usable);
    Sensors(k, d, 2, cd::Passenger(2, 0, false));  // set down at it
    d.Frame();
    CHECK(d.Look().near == cd::Near::usable);
    Sensors(k, d, 2, cd::Passenger(0, 0, true));  // the door is done, given up, or they left: their own mask again
    CHECK(d.target.mask == 0x7ffffff);
    Sensors(k, d, 2, 0);
    CHECK(k.Size() == 0);  // (the entry goes the frame after)
}

TEST_CASE("carry door: a body no list names, and one whose layer changed meanwhile, get their own masks back") {
    CoopHeldBodies::Keeper k;
    CoopHeldBodies::Body target{0xb1, 0x2884ec1, true}, other{0xb2, 0x7, false};
    k.Begin({{0xf0, 9, true, {target}}});  // an enemy form's copy: only the PvP aim names it
    REQUIRE(k.Next());
    k.Done();
    target.mask = 0;
    k.FrameCut();
    REQUIRE(k.Actors() == std::vector<std::uint64_t>{0xf0});  // the passenger ended: still known, so it is read again
    CHECK(k.KeepsBody(0xf0, 0xb1));       // by the body, not by its layer now
    CHECK_FALSE(k.KeepsBody(0xf0, 0xb2));  // (a sensor we never took, pending for good, holds nothing up)
    CHECK_FALSE(k.KeepsBody(0xf1, 0xb1));
    std::vector<CoopHeldBodies::Body> owed;
    for (const auto& b : {target, other}) {
        if (k.KeepsBody(0xf0, b.body)) owed.push_back(b);
    }
    k.Begin({{0xf0, 9, false, owed}});
    REQUIRE(k.Next());
    CHECK(*k.Next() == CoopHeldBodies::Set{0xb1, 0x2884ec1});
    k.Done();
    k.FrameCut();
    k.Begin({{0xf0, 9, false, {}}});
    CHECK(k.Actors().empty());
}

TEST_CASE("carry door: a locked or barred door stays shut with the passenger out of its way") {
    AiDoor d;
    d.may_open = false;
    CoopHeldBodies::Keeper k;
    Sensors(k, d, 2, cd::Passenger(0, 2, true));
    d.Frame();
    CHECK(d.target.mask == 0);
    const auto f = d.Look();
    CHECK(f.near == cd::Near::shut);
    CHECK(f.offer.why == cd::Offer::action_off);
    CHECK(f.offer.value == 1);
}

TEST_CASE("carry door: only the passenger's sensors go off, and only near a door") {
    CHECK(cd::Passenger(0, 2, false) == 0);  // carried, no door near: PvP and all else as always
    CHECK(cd::Passenger(0, 2, true) == 2);
    CHECK(cd::Passenger(3, 2, true) == 3);
    CHECK(cd::Passenger(0, 0, true) == 0);  // nobody carried
    AiDoor d;
    CoopHeldBodies::Keeper k;
    Sensors(k, d, 4, cd::Passenger(0, 2, true));  // a third player's copy
    CHECK(d.target.mask == 0x7ffffff);
    CHECK(cd::BlocksDoor(0));
    CHECK(cd::BlocksDoor(3));
    CHECK_FALSE(cd::BlocksDoor(4));  // NPC: the held princess is no obstacle to her doors
    CHECK_FALSE(cd::BlocksDoor(2));
    CHECK_FALSE(cd::BlocksDoor(70));
}

TEST_CASE("carry door: the line names the read that said no, with its value") {
    const auto why = [](const Memory& m) { return FoundAt(m, 0.0f, -1.0f).offer; };
    auto m = Door(0.0f);
    CHECK(why(m).why == cd::Offer::open);
    m.Put<std::uint16_t>(kRecord + CoopDbno::Body::attn::kRecordFlags, 4);
    CHECK(why(m).why == cd::Offer::record_off);
    CHECK(why(m).value == 4);
    m.Put<std::uint64_t>(kSender + cd::sender::kClientsOff, 1);
    CHECK(why(m).why == cd::Offer::client_off);
    m.Put<std::uint8_t>(kSender + cd::sender::kActionOff + 5, 3);
    CHECK(why(m).why == cd::Offer::action_off);
    CHECK(why(m).value == 3);
    const auto line = cd::Describe(FoundAt(m, 0.0f, -1.0f), 2);
    CHECK(line.find("1.00 m before it") != std::string::npos);
    CHECK(line.find("(+0x3c[5]) = 0x3") != std::string::npos);
    CHECK(line.find("sensors off for the door: 2") != std::string::npos);
    m.Put<std::uint8_t>(kSender + cd::sender::kActionsOff, 8);
    CHECK(why(m).why == cd::Offer::actions_off);
    m.Put<std::uint32_t>(kSender + cd::sender::kInvalid, 0x80);
    CHECK(why(m).why == cd::Offer::sender_off);
    CHECK(why(m).value == 0x80);
    CHECK(why(Door(0.0f, 24)).why == cd::Offer::no_client);
    auto none = Door(0.0f);
    none.Put<std::uint64_t>(0x30000 + cd::sender::kComponentSender, 0);
    CHECK(why(none).why == cd::Offer::no_sender);
    CHECK(why(Memory{}).why == cd::Offer::unread);  // (no door read at all: no answer)
    CHECK(cd::Describe({}, 0) == "no dungeon door within 6 m");
}

TEST_CASE("carry door: it reaches as far as the game's own box and margin, and says how far a missed door was") {
    CHECK(FoundAt(Door(0.0f), 0.0f, -1.55f).near == cd::Near::usable);
    CHECK(FoundAt(Door(0.0f), 0.0f, -1.65f).near == cd::Near::none);
    const auto beside = FoundAt(Door(0.0f), 2.0f, -1.1f);
    CHECK(beside.near == cd::Near::none);
    CHECK(cd::Describe(beside, 0).find("2.00 m beside the way, 1.10 m before it") != std::string::npos);
    CHECK(cd::Better(FoundAt(Door(0.0f), 0.0f, -1.0f), beside));
    CHECK(cd::Better(beside, FoundAt(Door(0.0f), 3.0f, -3.0f)));
    CHECK(cd::Better(beside, cd::Found{}));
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

TEST_CASE("carry door: the line of a start that is given up says what was missing, the empty hands or the door's prompt") {
    for (const bool empty : {false, true}) {
        CAPTURE(empty);
        Carrier c;
        c.Tick(false);
        c.Tick(true);
        CHECK(c.drops == 1);
        c.n.hands_empty = empty;
        for (std::uint64_t t = 0; t < cd::kGiveUpUs + 3 * kStep; t += kStep) c.Tick(false);
        CHECK(c.o.At() == Opener::State::idle);
        CHECK(c.drops == 1);  // set down once, no door
        CHECK((c.said.find("no door prompt") != std::string::npos) == empty);
        CHECK((c.said.find("hands not empty") != std::string::npos) == !empty);
    }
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

namespace {
// The Forest Temple's first door: its event walks Link 3.5 m on and then plays the Poe Sisters' scene inside itself.
cd::Door HallDoor() {
    cd::Door d;
    d.name = "Obj_ForestTemple_Door_A_01";
    d.at = {0.75f, 100.0f, 25.5f};
    d.turn = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    d.kind = {-0.75f, 0.625f};
    return d;
}
struct AtHall : Carried {
    AtHall() {
        f.SetDown(1, {0, 100, 26.2f}, now);
        n.us = cd::Vec3{0, 100, 26.2f};
        n.carrier = cd::Vec3{0, 100, 26.9f};
        n.door = HallDoor();
        Run(3);
    }
    void Walk() {  // the door's own part of the event
        Door(true);
        for (float z = 26.9f; z > 22.0f; z -= 0.1f) {
            n.carrier = cd::Vec3{0, 100, z};
            Run(1);
        }
    }
};
}  // namespace

TEST_CASE("carry door: a scene inside the door's event, long and far off, does not leave the carried player behind") {
    AtHall c;
    bool passage = true;
    SUBCASE("the scene keeps the door's name") {}
    SUBCASE("the scene is another request") { passage = false; }
    c.Walk();
    c.n.carrier_passage = passage;
    c.n.carrier = cd::Vec3{0, 100, 0};  // 26 m from where we were set down
    c.Run(40 * 30);                     // 40 s
    CHECK_FALSE(c.to);
    c.Door(false);
    c.Run(20);
    REQUIRE(c.to);
    CHECK((*c.to)[2] == doctest::Approx(22.0f).epsilon(0.01));  // just past the door, not in the middle of the hall
    CHECK(c.f.TakeSaid().value_or("").find("Obj_ForestTemple_Door_A_01") != std::string::npos);
}

TEST_CASE("carry door: a door whose event has a scene's name (Darunia's, Dark Link's) brings the carried player too") {
    AtHall d;
    d.n.carrier_event = true;
    for (float z = 26.9f; z > 22.0f; z -= 0.1f) {
        d.n.carrier = cd::Vec3{0, 100, z};
        d.Run(1);
    }
    d.n.carrier_event = false;
    d.Run(20);
    CHECK(d.to);
}

TEST_CASE("carry door: with the door known, a carrier who did not go through brings nobody") {
    AtHall c;
    SUBCASE("the door's event ends on this side") {
        c.Door(true);
        c.Run(60);
    }
    SUBCASE("a scene on this side moves them, further than a door's way") {
        c.Door(true);
        c.Run(30);
        c.n.carrier = cd::Vec3{0, 100, 36};
        c.Run(30);
    }
    SUBCASE("through and back again") {
        c.Walk();
        for (float z = 22.0f; z < 27.0f; z += 0.1f) {
            c.n.carrier = cd::Vec3{0, 100, z};
            c.Run(1);
        }
    }
    SUBCASE("through, died there, and back at the entrance") {
        c.Walk();
        c.n.carrier_dead = true;
        c.Run(30);
        c.n.carrier_dead = false;
        c.n.carrier = cd::Vec3{0, 100, 80};
    }
    c.Door(false);
    c.Run(30);
    CHECK_FALSE(c.to);
    CHECK(c.f.By() == 0);
    CHECK(c.f.TakeSaid());
}

TEST_CASE("carry door: an event that is not this door's brings nobody") {
    AtHall c;
    SUBCASE("he walked on past the open door, and a scene starts there") {
        for (float z = 26.9f; z > 22.0f; z -= 0.1f) {
            c.n.carrier = cd::Vec3{0, 100, z};
            c.Run(1);
        }
        c.n.carrier_event = true;
        c.Run(30);
    }
    SUBCASE("he goes through the next door in the same wall") {
        for (float x = 0.0f; x < 4.0f; x += 0.1f) {
            c.n.carrier = cd::Vec3{x, 100, 26.9f};
            c.Run(1);
        }
        c.Door(true);
        for (float z = 26.9f; z > 22.0f; z -= 0.1f) {
            c.n.carrier = cd::Vec3{4, 100, z};
            c.Run(1);
        }
    }
    SUBCASE("a scene that starts before the door sets him beside it, past its plane") {
        c.n.carrier_event = true;
        c.Run(30);
        c.n.carrier = cd::Vec3{5, 100, 22};
        c.Run(30);
    }
    c.Door(false);
    c.Run(200);
    CHECK_FALSE(c.to);
    CHECK(c.f.By() == 0);
}

TEST_CASE("carry door: right before the door is not past it, however near the place behind it is") {
    AtHall c;
    c.n.us = cd::Vec3{0, 100, 25.8f};
    c.Door(true);
    c.Run(10);
    c.n.carrier = cd::Vec3{0, 100, 24.45f};
    c.Run(10);
    c.Door(false);
    c.Run(20);
    REQUIRE(c.to);
    CHECK((*c.to)[2] == doctest::Approx(24.45f));
}

TEST_CASE("carry door: the place where the carrier died is not where we are put") {
    AtHall c;
    c.Walk();
    c.n.carrier_dead = true;
    c.n.carrier = cd::Vec3{0, 98.5f, 21};
    c.Run(30);
    c.n.carrier_dead = false;
    c.n.carrier = cd::Vec3{0, 100, 14};
    c.Door(false);
    c.Run(20);
    REQUIRE(c.to);
    CHECK((*c.to)[1] == doctest::Approx(100));
    CHECK((*c.to)[2] == doctest::Approx(22.0f).epsilon(0.01));
}

TEST_CASE("carry door: another dungeon door a few metres off is not the one we were set down at") {
    Carried c;
    c.n.door = HallDoor();
    c.n.door->at = {0.75f, 0, 5};  // 5 m off; the door that opens is one we do not know by its name
    c.Run(3);
    c.Door(true);
    c.Run(30);
    c.n.carrier = cd::Vec3{0, 0, -4};
    c.Door(false);
    c.Run(20);
    CHECK(c.to);
}

TEST_CASE("carry door: a scene we joined ourselves") {
    AtHall c;
    c.Walk();
    c.n.busy = true;
    SUBCASE("it left us past the door: we stay there") {
        c.n.us = cd::Vec3{0, 100, 4};
        c.Run(30);
        c.n.busy = false;
        c.Door(false);
        c.Run(30);
        CHECK_FALSE(c.to);
    }
    SUBCASE("it left us before the door: we go through") {
        c.n.us = cd::Vec3{0, 100, 32};
        c.Run(30);
        c.n.busy = false;
        c.Door(false);
        c.Run(30);
        CHECK(c.to);
    }
}

TEST_CASE("carry door: the end line names the door found at the start, both places and the reason") {
    Carrier c;
    c.n.door = HallDoor();
    c.n.us = {0, 100, 26.9f};
    c.Tick(false);
    c.Tick(true);
    c.n.hands_empty = c.n.door_prompt = true;
    for (int i = 0; i < 20 && c.o.At() != Opener::State::through; ++i) c.Tick(false);
    REQUIRE(c.o.At() == Opener::State::through);
    c.n.in_event = true;
    c.n.us = {0, 100, 22};
    c.Tick(false);
    c.n.door.reset();
    c.n.us = {0, 100, 0};
    for (int i = 0; i < 40 * 30; ++i) c.Tick(false);
    CHECK(c.o.At() == Opener::State::through);  // the scene goes on: not over yet
    c.n.in_event = false;
    const auto end = c.o.Frame(c.n, c.now += kStep);
    REQUIRE(end.said != nullptr);
    CHECK(end.trip == "the door at the start: Obj_ForestTemple_Door_A_01 at 0.75 100.00 25.50; from 0.00 100.00 26.90 to "
                      "0.00 100.00 0.00: through it");
}
