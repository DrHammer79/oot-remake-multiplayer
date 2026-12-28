// SPDX-License-Identifier: GPL-3.0-or-later
//
// carry-doors-2 (A354): a carried player goes through a door with the carrier.
//
// While Link carried a player the game offered no door at all (played twice with two players; alone he was offered them).
// Read from the doors' AI files and main+0xcb49b0: a door turns its own 'Open' off each frame while something is in the
// way in front of it, and its checker looks for sensors on the layers Object and Enemy. A player's copy has its target
// on layer Enemy while PvP is on (the default), so the player in our hands, or set down before the door, shut it. Those
// sensors are off while they are the door's passenger (BlocksDoor, Passenger; HeldBodiesCaller). A door event that did
// start while carrying did not bring the carrier through, so the hands are emptied first. The door is the game's own
// offer, or found by its actor (FindDoor): a dungeon door or shutter Link stands at and faces, which the game itself
// would let be opened now. A at such a door is:
//   the carrier's game (Opener): the carried player is set down by the game's own drop, A is held back until the hands
//   are empty, the picker is given the door (not 'Pick Up' of the one set down), then A reaches the game: its own door.
//   the carried player's game (Follower): set down by a carrier who then goes through that door: once their event is
//   over, our Link is moved past the door. No message is new: both sides use what is already shared.
// Whether the carrier went through is read off the door itself (Crossing), found at the start: his places while his
// event runs, on which side of it. Not where he stands once the event is over: many doors play a scene inside their own
// event (the Forest Temple's first door the Poe Sisters', its ChildEventList), which lasts long and may leave him far off.
// Anywhere else A throws as before. Pure (tests/lichii/carry_door_test.cpp); the glue is coop_lift_player_game.cpp.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "coop_dbno_body.h"
#include "coop_enemy_forms.h"

namespace CoopCarryDoor {

using Vec3 = std::array<float, 3>;

// The attention ActionTypes that are a door in front of Link.
constexpr bool IsDoor(std::uint32_t action) {
    namespace a = CoopEnemyForms::action;
    return action == a::kOpenDoor || action == a::kOpenShutter || action == a::kOpenForEvent;
}

// What the attention says of a door, and why A at one is not the door's.
enum class Look : std::uint8_t { unread, mode, none, not_first, out_of_range, first };
constexpr const char* Word(Look l) {
    switch (l) {
    case Look::unread: return "the attention was not read";
    case Look::mode: return "the attention receiver is in mode 2 or 3";
    case Look::none: return "no door in the attention list";
    case Look::not_first: return "a door is in the pick range, but not its first entry";
    case Look::out_of_range: return "a door is in the attention list, but outside the pick range";
    case Look::first: return "a door is the first entry";
    }
    return "?";
}
struct Seen {
    Look look = Look::unread;
    std::uint64_t entry = 0;         // the first door in the pick range (the entry the game's pick answers)
    std::uint64_t outside = 0;       // none there: the first door elsewhere in the list
    std::uint32_t first_action = 0;  // the ActionType the pick takes now (its first record with one)
    // What the pick answers while the door is opened. The one set down stands nearer than the door ('Pick Up'), so the
    // door counts wherever it is in the list; the game lists only what it offers.
    std::uint64_t Pick() const { return entry != 0 ? entry : outside; }
};

// The receiver's list and pick range (attn, coop_dbno_body.h). The game's own sender decides range and facing: a door is
// in the range only when Link stands at it and faces it.
inline Seen LookFor(const CoopDbno::Body::GuestRead& read, std::uint64_t receiver) {
    namespace at = CoopDbno::Body::attn;
    Seen seen;
    std::int32_t count = 0, start = -1, end = -1;
    std::uint32_t mode = 0;
    std::uint64_t list = 0;
    if (receiver == 0 || !read(receiver + at::kMode, &mode, sizeof mode)) return seen;
    if ((mode & ~1u) == 2) {
        seen.look = Look::mode;
        return seen;
    }
    if (!read(receiver + at::kCount, &count, sizeof count) || !read(receiver + at::kStart, &start, sizeof start) ||
        !read(receiver + at::kEnd, &end, sizeof end) || !read(receiver + at::kList, &list, sizeof list)) {
        return seen;
    }
    for (std::size_t i = 0; end == -1 && i < at::kEndMoreSlots; ++i) {
        if (!read(receiver + at::kEndMore + 4 * i, &end, sizeof end)) return seen;
    }
    if (end == -1 || end > count) end = count;
    seen.look = Look::none;
    if (list == 0) return seen;
    for (std::int32_t i = 0; i < count && i < CoopDbno::Body::kPickEntries; ++i) {
        std::uint64_t entry = 0, record = 0;
        std::uint16_t flags = 0;
        std::uint32_t type = 0;
        if (!read(list + 8 * static_cast<std::uint64_t>(i), &entry, sizeof entry) || entry == 0 ||
            !read(entry, &record, sizeof record) || record == 0 ||
            !read(record + at::kRecordFlags, &flags, sizeof flags) || (flags & 1) == 0 ||
            !read(record + at::kRecordActionType, &type, sizeof type) || type == 0) {
            continue;
        }
        const bool in_range = start >= 0 && i >= start && i < end;
        if (in_range && seen.first_action == 0) seen.first_action = type;
        if (!IsDoor(type)) continue;
        if (in_range) {
            seen.entry = entry;
            seen.look = seen.first_action == type ? Look::first : Look::not_first;
            return seen;
        }
        if (seen.outside == 0) seen.outside = entry;
    }
    if (seen.outside != 0) seen.look = Look::out_of_range;
    return seen;
}

// The dungeon doors and shutters by their actor's name: how far along the door the middle of the way is from the actor's
// place (a hinge door stands at its hinge), and half the way's width. From the doors' ClientParam files (CheckTypeAreaBox;
// the shutters' width is the model's there: half of the 2.5 m opening, less a margin). Not the town doors (OpenDoor): they
// open without a door event, and a player set down there would be left behind.
struct DoorKind {
    float middle = 0.0f, half = 0.0f;
};
inline constexpr std::size_t kDoorNameMax = 63;
constexpr std::optional<DoorKind> KindOf(std::string_view name) {
    if (!name.starts_with("Obj_")) return std::nullopt;
    if (name == "Obj_ForestTemple_Door_A_01" || name == "Obj_ShadowTemple_Door_A_01") return DoorKind{-0.75f, 0.625f};
    if (name == "Obj_FireTemple_Door_A_01") return DoorKind{-1.0f, 1.0f};
    if (name.find("_SwitchShutter_") != std::string_view::npos) return DoorKind{0.0f, 1.0f};
    return std::nullopt;
}

// The attention sender of an actor, as the game's own valid switch (main+0x6b9890, OneShotAttentionSenderChangeValid)
// walks it: a client's record has kRecordFlags bit 0 while it may be offered, which needs all four 'off' words at 0. A
// door's AI writes kActionOff[OpenShutter] every frame (OneShotAttentionSenderChangeClientValid): on while its logic
// says DoSendAttention (not locked, barred or shut in a fight) and nothing is in the way.
namespace sender {
inline constexpr std::uint64_t kComponentSender = 0x160;
inline constexpr std::uint64_t kInvalid = 0x38, kCount = 0x90, kRecords = 0x98, kRecordSize = 0x90;
inline constexpr std::uint64_t kActionOff = 0x3c;   // u8 per ActionType: why this action is off
inline constexpr std::uint64_t kActionsOff = 0x59;  // u8: why every action is off
inline constexpr std::uint64_t kClientsOff = 0x60;  // u64: bit n, client n is off
inline constexpr std::uint64_t kRecordKind = 0x30;  // 1: an action
inline constexpr std::int32_t kMaxRecords = 16;
}  // namespace sender

namespace door_addr {
inline constexpr std::uint64_t kPosition = 0x31c, kRotation = 0x328;  // Vec3; 9 x f32, rows of 3
}  // namespace door_addr

// Whether the game would offer this door's 'Open' (OpenShutter) to a Link in front of it now, and if not, the read that
// said no, with its value.
enum class Offer : std::uint8_t { open, no_components, no_sender, unread, sender_off, no_client, actions_off, action_off, client_off, record_off };
struct Offered {
    Offer why = Offer::unread;
    std::uint64_t value = 0;
};
constexpr const char* Word(Offer o) {
    switch (o) {
    case Offer::open: return "it offers 'Open'";
    case Offer::no_components: return "its components are not read";
    case Offer::no_sender: return "it has no attention sender";
    case Offer::unread: return "its attention sender is not read";
    case Offer::sender_off: return "its whole sender is off, reasons (+0x38)";
    case Offer::no_client: return "no 'Open' among its clients, count (+0x90)";
    case Offer::actions_off: return "all its actions are off, reasons (+0x59)";
    case Offer::action_off: return "the door itself has 'Open' off (locked, barred or something in the way), reasons (+0x3c[5])";
    case Offer::client_off: return "its 'Open' client is off, clients (+0x60)";
    case Offer::record_off: return "its 'Open' record is not valid, flags (+0x20)";
    }
    return "?";
}
inline Offered SenderOffer(const CoopDbno::Body::GuestRead& read, std::uint64_t door) {
    namespace at = CoopDbno::Body::attn;
    constexpr std::uint32_t kOpen = CoopEnemyForms::action::kOpenShutter;
    std::uint64_t parts = 0, s = 0, records = 0, clients_off = 0;
    std::uint32_t invalid = 0;
    std::int32_t count = 0;
    std::uint8_t actions_off = 0, action_off = 0;
    if (door == 0 || !read(door + CoopDbno::Body::addr::kActorComponents, &parts, sizeof parts) || parts == 0) {
        return {Offer::no_components, 0};
    }
    if (!read(parts + sender::kComponentSender, &s, sizeof s)) return {Offer::unread, 0};
    if (s == 0) return {Offer::no_sender, 0};
    if (!read(s + sender::kInvalid, &invalid, sizeof invalid) || !read(s + sender::kCount, &count, sizeof count) ||
        !read(s + sender::kRecords, &records, sizeof records) ||
        !read(s + sender::kActionsOff, &actions_off, sizeof actions_off) ||
        !read(s + sender::kActionOff + kOpen, &action_off, sizeof action_off) ||
        !read(s + sender::kClientsOff, &clients_off, sizeof clients_off)) {
        return {Offer::unread, 0};
    }
    if (invalid != 0) return {Offer::sender_off, invalid};
    Offered no{Offer::no_client, static_cast<std::uint32_t>(count)};
    for (std::int32_t i = 0; records != 0 && i < count && i < sender::kMaxRecords; ++i) {
        const std::uint64_t record = records + sender::kRecordSize * static_cast<std::uint64_t>(i);
        std::uint16_t flags = 0;
        std::uint32_t kind = 0, type = 0;
        if (!read(record + at::kRecordFlags, &flags, sizeof flags) ||
            !read(record + sender::kRecordKind, &kind, sizeof kind) || kind != 1 ||
            !read(record + at::kRecordActionType, &type, sizeof type) || type != kOpen) {
            continue;
        }
        if ((flags & 1) != 0) return {Offer::open, 0};
        no = actions_off != 0                 ? Offered{Offer::actions_off, actions_off}
             : action_off != 0                ? Offered{Offer::action_off, action_off}
             : ((clients_off >> i) & 1u) != 0 ? Offered{Offer::client_off, clients_off}
                                              : Offered{Offer::record_off, flags};
    }
    return no;
}

// What stands before the carrier, for the start and for the log.
enum class Near : std::uint8_t { none, turned, shut, usable };
constexpr const char* Word(Near n) {
    switch (n) {
    case Near::none: return "no dungeon door here";
    case Near::turned: return "at a dungeon door, but not facing it";
    case Near::shut: return "at a dungeon door the game does not let be opened now";
    case Near::usable: return "at a dungeon door that can be opened";
    }
    return "?";
}

// Whether A is a door's now: the game's own offer, or (while carrying it has none) the door by its actor.
constexpr bool AtDoor(Look l, Near n) { return l == Look::first || n == Near::usable; }

inline constexpr float kDoorDeepM = 1.5f;   // in front of the door, either side (the doors' box)
inline constexpr float kDoorHighM = 1.0f;
inline constexpr float kFacingCos = 0.7f;   // Link faces the door within about 45 degrees (the doors' own 90 degree fan)
inline constexpr float kDoorWalkM = 6.0f;   // the actor walk keeps the doors this near for the next frames

inline constexpr float kMarginM = 0.1f;     // the box's own margin (AutoMarginDefault)

// A door as it stands, kept from the start: the actor may be gone (a room unloaded) when the event is over.
struct Door {
    std::string name;
    Vec3 at{};
    std::array<float, 9> turn{};  // rows of 3
    DoorKind kind{};
};
// A place in the door's own frame: beside the middle of the way, before (+) or behind (-) it, above it.
struct Spot {
    float beside = 0.0f, before = 0.0f, above = 0.0f;
};
inline Spot SpotAt(const Door& d, const Vec3& p) {
    const float dx = p[0] - d.at[0], dz = p[2] - d.at[2];
    return {dx * d.turn[0] + dz * d.turn[6] - d.kind.middle,  // the door's own X, by its first column
            dx * d.turn[2] + dz * d.turn[8],                  // and Z, by its third: through the door
            p[1] - d.at[1]};
}
inline std::optional<Door> ReadDoorPlace(const CoopDbno::Body::GuestRead& read, std::uint64_t door, const DoorKind& k) {
    Door d;
    d.kind = k;
    if (door == 0 || !read(door + door_addr::kPosition, d.at.data(), sizeof d.at) ||
        !read(door + door_addr::kRotation, d.turn.data(), sizeof d.turn)) {
        return std::nullopt;
    }
    return d;
}

inline constexpr float kPastM = 1.0f;       // this far behind the door: through it (its event walks Link 3.5 m on)
inline constexpr float kBackM = 0.3f;       // this far before it again: back
inline constexpr float kPastHighM = 2.0f;   // a place by the door is on its floor
inline constexpr float kWayM = 1.0f;        // this far beside the way is still through the door (its event walks straight on)
inline constexpr float kStartM = 3.0f;      // whoever opens the door stands this near before it when the event starts

// Whether someone went through the door found at the start, from their places by it. A place further off says nothing: a
// scene inside the door's event may set them anywhere, and a missed door is never taken for a crossing.
class Crossing {
public:
    void Start(std::optional<Door> door, const Vec3& from) {
        *this = Crossing{};
        door_ = std::move(door);
        from_ = last_ = from;
        started_ = true;
        if (door_) side_ = SpotAt(*door_, from).before < 0.0f ? -1.0f : 1.0f;
    }
    void See(const Vec3& p) {
        last_ = p;
        if (!door_) return;
        const Spot s = SpotAt(*door_, p);
        if (!(std::hypot(s.beside, s.before) <= kDoorWalkM && std::abs(s.above) <= kPastHighM)) return;
        const float before = s.before * side_;
        if (before >= kBackM) past_.reset();
        else if (before <= -kPastM && InWay(s)) past_ = p;  // (not beside it: the next door, or a wall between)
    }
    // Before the door, where whoever opens it stands.
    bool Before(const Vec3& p) const {
        if (!door_) return false;
        const Spot s = SpotAt(*door_, p);
        const float before = s.before * side_;
        return before >= -kBackM && before <= kStartM && InWay(s) && std::abs(s.above) <= kPastHighM;
    }
    bool Behind(const Vec3& p) const { return door_ && SpotAt(*door_, p).before * side_ <= -kPastM; }
    bool Started() const { return started_; }
    bool HasDoor() const { return door_.has_value(); }
    // The last place by the door on its other side: they went through (and did not come back).
    const std::optional<Vec3>& Past() const { return past_; }
    // On the other side of the door's plane, however far off.
    bool Beyond(const Vec3& p) const { return door_ && SpotAt(*door_, p).before * side_ < 0.0f; }
    // For the log: the door found at the start, both places and what they say.
    std::string Words() const {
        char text[224];
        std::snprintf(text, sizeof text, "from %.2f %.2f %.2f to %.2f %.2f %.2f", static_cast<double>(from_[0]),
                      static_cast<double>(from_[1]), static_cast<double>(from_[2]), static_cast<double>(last_[0]),
                      static_cast<double>(last_[1]), static_cast<double>(last_[2]));
        const std::string way = text;
        if (!door_) return "no dungeon door was found at the start; " + way;
        std::snprintf(text, sizeof text, " at %.2f %.2f %.2f; ", static_cast<double>(door_->at[0]),
                      static_cast<double>(door_->at[1]), static_cast<double>(door_->at[2]));
        return "the door at the start: " + door_->name + text + way +
               (past_ ? ": through it" : ": not seen behind it");
    }

private:
    bool InWay(const Spot& s) const { return std::abs(s.beside) <= door_->kind.half + kWayM; }
    std::optional<Door> door_;
    std::optional<Vec3> past_;
    Vec3 from_{}, last_{};
    float side_ = 1.0f;
    bool started_ = false;
};

// A door against Link: in the door's own frame, how far beside the middle of the way, before it and above it he is, and
// how far he faces it (cosine).
struct Found {
    Near near = Near::none;
    float beside = 0.0f, before = 0.0f, above = 0.0f, facing = 0.0f;
    Offered offer;  // read only when he stands at it and faces it
    bool read = false;
};

// Link (its place and rotation) against the door `door` of kind `k`.
inline Found FindDoor(const CoopDbno::Body::GuestRead& read, std::uint64_t door, const DoorKind& k, std::uint64_t link) {
    Vec3 us{};
    std::array<float, 9> ours{};
    Found f;
    const auto d = ReadDoorPlace(read, door, k);
    if (!d || link == 0 || !read(link + door_addr::kPosition, us.data(), sizeof us) ||
        !read(link + door_addr::kRotation, ours.data(), sizeof ours)) {
        return f;
    }
    f.read = true;
    const Spot spot = SpotAt(*d, us);
    f.beside = spot.beside;
    f.before = spot.before;
    f.above = spot.above;
    const float along = ours[2] * d->turn[2] + ours[8] * d->turn[8];
    f.facing = f.before > 0.0f ? -along : along;
    // (written so that a reading that is no number is no door)
    if (!(std::abs(f.beside) <= k.half + kMarginM && std::abs(f.before) <= kDoorDeepM + kMarginM &&
          std::abs(f.above) <= kDoorHighM + kMarginM)) {
        return f;
    }
    if (!(f.facing >= kFacingCos)) {
        f.near = Near::turned;
        return f;
    }
    f.offer = SenderOffer(read, door);
    f.near = f.offer.why == Offer::open ? Near::usable : Near::shut;
    return f;
}
inline Near NearDoor(const CoopDbno::Body::GuestRead& read, std::uint64_t door, const DoorKind& k, std::uint64_t link) {
    return FindDoor(read, door, k, link).near;
}
// The one of two that says more: the better answer, else the nearer door.
inline bool Better(const Found& a, const Found& b) {
    if (a.near != b.near) return a.near > b.near;
    if (a.read != b.read) return a.read;
    return std::hypot(a.beside, a.before) < std::hypot(b.beside, b.before);
}
// For the log: every read the answer came from. `sensors_off`: the passenger's sensors we have off (BlocksDoor).
inline std::string Describe(const Found& f, std::size_t sensors_off) {
    if (!f.read) return "no dungeon door within 6 m";
    char where[160];
    std::snprintf(where, sizeof where, "%s: %.2f m beside the way, %.2f m before it, %.2f m above, facing %.2f", Word(f.near),
                  static_cast<double>(f.beside), static_cast<double>(std::abs(f.before)), static_cast<double>(f.above),
                  static_cast<double>(f.facing));
    std::string out = where;
    if (f.near == Near::shut || f.near == Near::usable) {
        out += std::string("; ") + Word(f.offer.why);
        if (f.offer.why != Offer::open) {
            char value[32];
            std::snprintf(value, sizeof value, " = 0x%llx", static_cast<unsigned long long>(f.offer.value));
            out += value;
        }
    }
    return out + "; the player's sensors off for the door: " + std::to_string(sensors_off);
}

// What a door takes for something in its way: its checkers (RigidBodySensorParam ObstacleCheckerPlusZ / MinusZ, layer
// CustomReceiver) have the mask HitToObjectAndEnemy, 0x80009 in the game's PhiveConfig: the SENSOR layers 0 Object, 3
// Enemy, 19 CustomReceiver. The query over them (main+0xcb49b0) leaves out an actor whose main body is on SmallObject
// and a thing held by a Lifter, the latter for contacts on Object and NPC only: a held copy's Enemy target still counts.
inline constexpr std::uint64_t kDoorCheckMask = 0x80009;
constexpr bool BlocksDoor(std::uint32_t sensor_layer) {
    return sensor_layer < 64 && ((kDoorCheckMask >> sensor_layer) & 1u) != 0;
}
// The player whose copy must not be in the door's way: the one set down at it until the door is done, else the one in our
// hands while a dungeon door is near. 0: none.
constexpr std::uint8_t Passenger(std::uint8_t set_down, std::uint8_t in_hands, bool door_near) {
    return set_down != 0 ? set_down : door_near ? in_hands : std::uint8_t{0};
}

inline constexpr std::uint64_t kEmptyUs = 100'000;       // the hands read empty this long before A goes on
inline constexpr std::uint64_t kPressUs = 100'000;       // A held for the game
inline constexpr std::uint64_t kGiveUpUs = 3'000'000;    // no empty hands or no door prompt: A is the player's again
inline constexpr std::uint64_t kNoEventUs = 2'000'000;   // pressed and no event: a door without one, or it stayed shut
inline constexpr std::uint64_t kThroughMaxUs = 20'000'000;  // our own menu or event is waited out this long
inline constexpr std::uint64_t kSceneMaxUs = 180'000'000;   // the carrier's event with its scene: a guard only

// The carrier's side. Pad and Frame run on different threads: the glue's lock covers both.
class Opener {
public:
    enum class State : std::uint8_t { idle, dropping, pressing, through };
    struct Now {
        bool carrying = false;  // a player is in our hands (answered yes)
        std::uint8_t who = 0;
        bool hands_empty = false;  // our Lifter and verbs say so
        bool door_offered = false;  // a door is the attention's target (LookFor), or Link is at a usable one (NearDoor)
        bool door_prompt = false;   // the game's do action is a door
        bool in_event = false;
        bool can = true;            // connected, up, no menu or pause in our status
        Look look = Look::unread;   // for the log line of a press that is no door's
        std::optional<Door> door;   // the dungeon door by our Link now: the one at the start is kept
        Vec3 us{};                  // our Link's place
    };
    struct Out {
        bool drop = false;         // set the carried player down now
        const char* said = nullptr;
        const char* missed = nullptr;  // A pressed with a player in our hands, and it was not the door's: why
        std::string trip;              // with a `said` once a door was started: Crossing::Words
    };

    // The pad's A as the game gets it. `menu`: a menu or card has the pad this frame, and A is the menu's: nothing starts,
    // and what goes on ends with the next Frame.
    bool Pad(bool a, bool menu) {
        const bool fresh = a && !a_was_;
        a_was_ = a;
        menu_ = menu;
        if (!a) swallow_ = false;
        if (menu) return a && !swallow_;
        if (state_ == State::idle && fresh && carrying_ && !ready_) missed_ = true;
        if (state_ == State::idle && fresh && ready_) {
            state_ = State::dropping;
            want_drop_ = true;
            since_us_ = 0;
            empty_us_ = 0;
            swallow_ = true;
        }
        if (state_ == State::dropping) return false;
        if (state_ == State::pressing) return true;
        return a && !swallow_;  // (the press that began it never reaches the game as the player's own)
    }

    Out Frame(const Now& n, std::uint64_t now_us) {
        Out out;
        carrying_ = n.carrying;
        ready_ = n.can && !menu_ && n.carrying && n.door_offered && !n.in_event;
        if (std::exchange(missed_, false)) {
            out.missed = !n.can      ? "not connected, down, or a menu"
                         : n.in_event ? "in an event"
                                      : Word(n.look);
        }
        if (state_ == State::idle) return out;
        if (crossing_.Started()) crossing_.See(n.us);
        if (!n.can || menu_) {
            if (crossing_.Started()) out.trip = crossing_.Words();
            End();
            out.said = "stopped (not connected, down or a menu)";
            return out;
        }
        if (since_us_ == 0) since_us_ = now_us;
        const std::uint64_t in = now_us - since_us_;
        switch (state_) {
        case State::idle: break;
        case State::dropping:
            if (want_drop_) {
                want_drop_ = false;
                if (!n.carrying) {
                    End();
                    out.said = "stopped (nobody in our hands any more)";
                    break;
                }
                who_ = n.who;
                crossing_.Start(n.door, n.us);
                out.drop = true;
                out.said = "A at a door: set down first, then the door opens";
                break;
            }
            if (!n.hands_empty) empty_us_ = 0;
            else if (empty_us_ == 0) empty_us_ = now_us;
            if (empty_us_ != 0 && now_us - empty_us_ >= kEmptyUs && n.door_prompt) {
                Go(State::pressing, now_us);
                out.said = "hands empty, the game's door prompt is up: A goes to the door";
            } else if (in >= kGiveUpUs) {
                out.said = empty_us_ == 0 ? "gave up (the hands not empty in 3 s): A is the player's again"
                                          : "gave up (hands empty, but no door prompt in 3 s): A is the player's again";
                out.trip = crossing_.Words();
                End();
            }
            break;
        case State::pressing:
            if (n.in_event || in >= kPressUs) Go(State::through, now_us);
            break;
        case State::through:
            if (n.in_event) saw_event_ = true;
            if (saw_event_ ? !n.in_event || in >= kSceneMaxUs : in >= kNoEventUs) {
                out.said = !saw_event_  ? "no door event came"
                           : n.in_event ? "still in the event after 3 minutes"
                                        : "the door's event, with any scene in it, is over";
                out.trip = crossing_.Words();
                End();
            }
            break;
        }
        if (out.said != nullptr && out.trip.empty() && crossing_.Started()) out.trip = crossing_.Words();
        return out;
    }

    State At() const { return state_; }
    // The one set down at the door: its copy's bodies stay off until the door is done, so it does not block the way.
    std::uint8_t Partner() const { return state_ == State::idle ? 0 : who_; }
    // The game's pick is given the door over the one set down.
    bool PicksDoor() const { return state_ == State::dropping || state_ == State::pressing; }
    void Reset() {
        const bool a = a_was_, menu = menu_;
        *this = Opener{};
        a_was_ = a;
        menu_ = menu;
    }

private:
    void Go(State s, std::uint64_t now_us) {
        state_ = s;
        since_us_ = now_us;
    }
    void End() {
        state_ = State::idle;
        want_drop_ = ready_ = saw_event_ = false;
        who_ = 0;
        crossing_ = Crossing{};
    }
    State state_ = State::idle;
    bool a_was_ = false, ready_ = false, want_drop_ = false, swallow_ = false, saw_event_ = false;
    bool menu_ = false, carrying_ = false, missed_ = false;
    std::uint8_t who_ = 0;
    Crossing crossing_;
    std::uint64_t since_us_ = 0, empty_us_ = 0;
};

inline constexpr std::uint64_t kDoorSoonUs = 5'000'000;  // from the set-down to the carrier's door event
inline constexpr std::uint64_t kOverUs = 200'000;        // the carrier out of the event this long
inline constexpr float kThroughM = 1.5f;   // the carrier this far from the set-down spot, and from us: it is through
inline constexpr float kFarM = 15.0f;      // further is no door: left alone
inline constexpr float kSetDownM = 3.0f;   // the door we were set down at is this near (the carrier stood within 1.6 m)
inline constexpr float kWalkedM = 3.0f;    // we walked off ourselves: left alone

inline float Flat(const Vec3& a, const Vec3& b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

// The carried player's side. A door may shut for good behind the carrier, so what only delays the move (a menu or an
// event of ours, the carrier's event with a scene in it) is waited out. The carrier went through when he was seen behind
// the door found by our own Link when we were set down (Crossing); with no such door, by how far he is once it is over.
class Follower {
public:
    struct Now {
        std::optional<Vec3> us;       // nothing: not read
        bool free = true;             // not out or dead, not lifted again, not lifting, no map change (downed is free)
        bool busy = false;            // an event or a menu of ours: moved once it is over
        std::optional<Vec3> carrier;  // nothing: gone, or in another scene
        bool carrier_event = false;   // in an event, loading or dead
        bool carrier_passage = false;  // that event is a door or passage of this map
        bool carrier_dead = false;     // dead (or down): he may come back at an entrance
        std::optional<Door> door;      // the dungeon door by our Link (asked for while WantsDoor)
    };
    void SetDown(std::uint8_t by, const Vec3& at, std::uint64_t now_us) {
        *this = Follower{};
        by_ = by;
        at_ = from_ = at;
        since_us_ = now_us;
    }
    std::uint8_t By() const { return by_; }
    bool WantsDoor() const { return by_ != 0 && !crossing_.Started(); }
    // The place to move our Link to, once.
    std::optional<Vec3> Frame(const Now& n, std::uint64_t now_us) {
        if (by_ == 0) return std::nullopt;
        if (WantsDoor() && n.door && AtIt(*n.door)) {
            // (his place says the side best: we may have been set down right at the door)
            crossing_.Start(n.door, n.carrier && !began_ && !n.carrier_event ? *n.carrier : at_);
        }
        if (!n.free) return End("we are out, lifted again, lifting or leaving");
        if (!n.carrier) return End("the carrier left or is on another map");
        // An event of ours may move us (a scene we joined): only what we walk ourselves counts.
        if (n.busy && n.us) from_ = *n.us;
        if (!n.busy && n.us && Flat(*n.us, from_) > kWalkedM) return End("we are not where we were set down any more");
        // Any event of his with a door known: not every door's event is a passage by its name (a scene's own door). It
        // must start before that door: one that starts elsewhere (the next door, or on past an open one) is not its.
        const bool in_event = n.carrier_event || n.carrier_passage;
        if (!in_event) {
            stood_ = n.carrier;
            elsewhere_ = false;
        } else if (!began_ && !elsewhere_ && (n.carrier_passage || (crossing_.HasDoor() && !n.carrier_dead))) {
            began_ = !crossing_.HasDoor() || crossing_.Before(stood_ ? *stood_ : *n.carrier);
            elsewhere_ = !began_;
            began_us_ = now_us;
        }
        if (!began_) {
            return now_us - since_us_ >= kDoorSoonUs ? End("the carrier opened no door in 5 s") : std::nullopt;
        }
        if (n.carrier_passage) {
            passage_ = true;
            to_.reset();
        }
        if (!to_) {
            if (n.carrier_dead) died_ = true;
            else crossing_.See(*n.carrier);  // (where he died may be no floor)
            if (in_event) {  // (a boss's intro: its own pull may bring us in first)
                over_us_ = 0;
                return now_us - began_us_ >= kSceneMaxUs ? End("the carrier is still in an event after 3 minutes")
                                                         : std::nullopt;
            }
            if (over_us_ == 0) over_us_ = now_us;
            if (now_us - over_us_ < kOverUs) return std::nullopt;
            const float gone = Flat(*n.carrier, at_);
            if (died_ && gone > kFarM) return End("the carrier went down and is far off now");
            if (crossing_.Past()) {
                to_ = crossing_.Past();  // just past the door, wherever a scene left him
            } else if (gone >= kThroughM && gone <= kFarM &&
                       (!crossing_.HasDoor() || (passage_ && crossing_.Beyond(*n.carrier)))) {
                to_ = n.carrier;  // (a hitch: a door's own event, and no place of his behind it came)
            } else {
                return End("the carrier did not go through");
            }
        }
        if (n.busy || !n.us) {
            return now_us - over_us_ >= kThroughMaxUs ? End("an event or menu of ours did not end in 20 s") : std::nullopt;
        }
        // With the door known its plane says it: just before it we may be nearer than 1.5 m to the place just behind.
        const bool there = crossing_.HasDoor()
                               ? crossing_.Behind(*n.us) ||
                                     (Flat(*n.us, at_) > kWalkedM && Flat(*n.us, *n.carrier) < kWalkedM)
                               : Flat(*to_, *n.us) < kThroughM;
        if (there) {
            return End("we are past the door already");
        }
        const auto to = to_;
        End("we go after the carrier");
        return to;
    }
    // Why the last try ended, once (nothing: it goes on, or ended before the carrier opened anything).
    std::optional<std::string> TakeSaid() { return std::exchange(said_, std::nullopt); }
    void Reset() { *this = Follower{}; }

private:
    // The door we were set down at, not another one a few metres on.
    bool AtIt(const Door& d) const {
        const Spot s = SpotAt(d, at_);
        return std::hypot(s.beside, s.before) <= kSetDownM && std::abs(s.above) <= kPastHighM;
    }
    std::optional<Vec3> End(const char* why) {
        by_ = 0;
        if (began_ || crossing_.HasDoor()) {
            said_ = std::string(why) + " (the carrier: " +
                    (crossing_.Started() ? crossing_.Words() : "no dungeon door was found by us") + ")";
        }
        return std::nullopt;
    }
    std::uint8_t by_ = 0;
    Vec3 at_{}, from_{};  // where we were set down; where we stood when an event of ours last had us
    std::optional<Vec3> stood_;  // the carrier's last place outside an event
    bool began_ = false, died_ = false, passage_ = false;
    bool elsewhere_ = false;  // the event he is in did not start at the door
    Crossing crossing_;
    std::optional<Vec3> to_;
    std::optional<std::string> said_;
    std::uint64_t since_us_ = 0, began_us_ = 0, over_us_ = 0;
};

}  // namespace CoopCarryDoor
