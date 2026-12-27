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
//   the carried player's game (Follower): set down by a carrier who then goes through a door event: once that event is
//   over, our Link is moved to the carrier. No message is new: both sides use what is already shared.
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
    Vec3 at{}, us{};
    std::array<float, 9> turn{}, ours{};
    Found f;
    if (door == 0 || link == 0 || !read(door + door_addr::kPosition, at.data(), sizeof at) ||
        !read(link + door_addr::kPosition, us.data(), sizeof us) ||
        !read(door + door_addr::kRotation, turn.data(), sizeof turn) ||
        !read(link + door_addr::kRotation, ours.data(), sizeof ours)) {
        return f;
    }
    f.read = true;
    const float dx = us[0] - at[0], dz = us[2] - at[2];
    f.beside = dx * turn[0] + dz * turn[6] - k.middle;  // the door's own X, by its first column
    f.before = dx * turn[2] + dz * turn[8];             // and Z, by its third: through the door
    f.above = us[1] - at[1];
    const float along = ours[2] * turn[2] + ours[8] * turn[8];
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
inline constexpr std::uint64_t kThroughMaxUs = 20'000'000;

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
    };
    struct Out {
        bool drop = false;         // set the carried player down now
        const char* said = nullptr;
        const char* missed = nullptr;  // A pressed with a player in our hands, and it was not the door's: why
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
        if (!n.can || menu_) {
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
                End();
            }
            break;
        case State::pressing:
            if (n.in_event || in >= kPressUs) Go(State::through, now_us);
            break;
        case State::through:
            if (n.in_event) saw_event_ = true;
            if ((saw_event_ && !n.in_event) || (!saw_event_ && in >= kNoEventUs) || in >= kThroughMaxUs) {
                out.said = saw_event_ ? "the door's event is over" : "no door event came";
                End();
            }
            break;
        }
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
    }
    State state_ = State::idle;
    bool a_was_ = false, ready_ = false, want_drop_ = false, swallow_ = false, saw_event_ = false;
    bool menu_ = false, carrying_ = false, missed_ = false;
    std::uint8_t who_ = 0;
    std::uint64_t since_us_ = 0, empty_us_ = 0;
};

inline constexpr std::uint64_t kDoorSoonUs = 5'000'000;  // from the set-down to the carrier's door event
inline constexpr std::uint64_t kOverUs = 200'000;        // the carrier out of the event this long
inline constexpr float kThroughM = 1.5f;   // the carrier this far from the set-down spot, and from us: it is through
inline constexpr float kFarM = 15.0f;      // further is no door: left alone
inline constexpr float kWalkedM = 3.0f;    // we walked off ourselves: left alone

inline float Flat(const Vec3& a, const Vec3& b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

// The carried player's side. A door may shut for good behind the carrier, so what only delays the move (a menu or an
// event of ours, an event of the carrier's after the door) is waited out, up to kThroughMaxUs.
class Follower {
public:
    struct Now {
        std::optional<Vec3> us;       // nothing: not read
        bool free = true;             // not out or dead, not lifted again, not lifting, no map change (downed is free)
        bool busy = false;            // an event or a menu of ours: moved once it is over
        std::optional<Vec3> carrier;  // nothing: gone, or in another scene
        bool carrier_event = false;   // in an event, loading or dead
        bool carrier_passage = false;  // that event is a door or passage of this map
    };
    void SetDown(std::uint8_t by, const Vec3& at, std::uint64_t now_us) {
        *this = Follower{};
        by_ = by;
        at_ = at;
        since_us_ = now_us;
    }
    std::uint8_t By() const { return by_; }
    // The place to move our Link to, once.
    std::optional<Vec3> Frame(const Now& n, std::uint64_t now_us) {
        if (by_ == 0) return std::nullopt;
        if (!n.free || !n.carrier || (n.us && Flat(*n.us, at_) > kWalkedM) ||
            now_us - since_us_ >= (passage_ ? kThroughMaxUs : kDoorSoonUs)) {
            by_ = 0;
            return std::nullopt;
        }
        if (n.carrier_passage) {
            passage_ = true;
            over_us_ = 0;
            to_.reset();
            return std::nullopt;
        }
        if (!passage_) return std::nullopt;
        if (!to_) {
            if (n.carrier_event) {  // (a boss's intro right after his door: its own pull may bring us in first)
                over_us_ = 0;
                return std::nullopt;
            }
            if (over_us_ == 0) over_us_ = now_us;
            if (now_us - over_us_ < kOverUs) return std::nullopt;
            const float gone = Flat(*n.carrier, at_);
            if (gone < kThroughM || gone > kFarM) {
                by_ = 0;
                return std::nullopt;
            }
            to_ = n.carrier;  // just past the door: kept while we are busy, however far they walk on
        }
        if (n.busy || !n.us) return std::nullopt;
        by_ = 0;
        if (Flat(*to_, *n.us) < kThroughM) return std::nullopt;
        return to_;
    }
    void Reset() { *this = Follower{}; }

private:
    std::uint8_t by_ = 0;
    Vec3 at_{};
    bool passage_ = false;
    std::optional<Vec3> to_;
    std::uint64_t since_us_ = 0, over_us_ = 0;
};

}  // namespace CoopCarryDoor
