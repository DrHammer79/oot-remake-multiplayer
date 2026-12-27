// SPDX-License-Identifier: GPL-3.0-or-later
//
// carry-doors-2 (A354): a carried player goes through a door with the carrier.
//
// While Link carries, the game's do-action picker (main+0x203b70) offers a door only for one kind of thing (LiftableType
// 7, Ruto's, as a lifted player's) and after more checks of its own; without the offer A is the throw. And a door event
// that did start while carrying did not bring the carrier through. Alone he gets through. So A at a door is:
//   the carrier's game (Opener): the carried player is set down by the game's own drop, A is held back until the hands
//   are empty, the picker is given the door (not 'Pick Up' of the one set down), then A reaches the game: its own door.
//   the carried player's game (Follower): set down by a carrier who then goes through a door event: once that event is
//   over, our Link is moved to the carrier. No message is new: both sides use what is already shared.
// Anywhere else A throws as before. Pure (tests/lichii/carry_door_test.cpp); the glue is coop_lift_player_game.cpp.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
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
    std::uint32_t first_action = 0;  // the ActionType the pick takes now (its first record with one)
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
    bool outside = false;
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
        outside = true;
    }
    if (outside) seen.look = Look::out_of_range;
    return seen;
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
        bool door_offered = false;  // a door is the attention's target (DoorEntry)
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
                End();
                out.said = "gave up (no empty hands or no door prompt in 3 s): A is the player's again";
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
