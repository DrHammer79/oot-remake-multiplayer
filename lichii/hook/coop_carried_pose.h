// SPDX-License-Identifier: GPL-3.0-or-later
//
// lift-anim-0131 (row 312, owner 2026-12-01: "add the native hold animation" ... "just have it built like how the game
// holds Ruto"): our own carried Link's pose on our own screen.
//
// Cause (owner-final2 A log, rc 6ed24e5e6, 'carried: our own Link plays ...'): while a lift places our Link, its own
// action AI is in the air (the lifter's places keep it off the ground) and plays Fall / Slide on its AS slot 0, and with
// lift-hold-0131's gravity 0 it stays in Fall: the game has no "carried" action for a Player. Its copies on the other
// screens already play the carried pose (kCarriedPose, "Eaten": Ruto's Act_LiftRest_Wait on a _Carry twin, Link's own
// Eaten_F / Eaten_B, the Like Like's hold, on a plain copy).
// Fix, the way the downed adult's lying pose is held (coop_dbno_body.h, rows 44 + 190): while our Link is carried
// (CoopLiftPlayerGame::Carried: asked yes, held or flying, until the landed place) the game's own AS command "Eaten"
// is played on his slot 0 through the game's play call (main+0x2022a0, the puppets' kPlayAs), and the game's own
// slot-0 plays for him are answered "played" and skipped (the same two wraps: patch 0049/0057's play request,
// patch 0059's slot play), so his Fall / Slide / Land never draw over it: no flashing between two poses. His action
// AI still runs (input is off; gravity 0); only what it draws on slot 0 is held. At the lift's end the hold lets go at
// once: the game's next play (its Fall, then Land) goes through.
// Never while our downed Link is held in its lying pose (that hold wins: one held Link at a time), never in solo play
// (no lift exists), only our own Link (the copies are the director's).
// Flicker guard: the pose is played only when slot 0 shows something else. If the game still puts another command
// on slot 0 past the skips (a play path neither wrap sees), the pose is played again at most kMaxReplays times a
// carry, then left to the game for the rest of it (logged), so a missed path can never flash every frame; a pose the
// AS does not take (slot 0 never shows it after kMaxFirstTries plays) is left the same way.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace CoopPuppet {
class Guest;
struct Call;
}

namespace CoopCarriedPose {

inline constexpr std::string_view kPose = "Eaten";  // = CoopLiftPlayer::kCarriedPose (static_assert in the .cpp)
inline constexpr int kMaxFirstTries = 3;   // plays before slot 0 first shows the pose; then: not taken
inline constexpr int kMaxReplays = 20;     // plays after it was shown once, a carry; then: left to the game

// The pure rule, one frame of our Link (the tests run it without a game).
class Rule {
public:
    enum class Do : std::uint8_t {
        nothing,
        play,      // play kPose on our Link's slot 0
        release,   // the hold is over (the lift ended, another hold, a new Link): the game's plays go through again
        refused,   // the pose never showed after kMaxFirstTries plays: left to the game this carry (say it once)
        flicker,   // kMaxReplays replays this carry: left to the game this carry (say it once)
    };
    // `carried`: a lift places our Link now; `actor`: our Link (0 none); `other_hold`: our downed Link is held in its
    // lying pose (CoopDbno::Body::Crawl::HeldActor); `slot0`: our Link's slot-0 command (nothing: not read).
    Do Frame(bool carried, std::uint64_t actor, bool other_hold, const std::optional<std::string>& slot0) {
        const bool want = carried && actor != 0 && !other_hold;
        if (!carried) {
            given_up_ = false;  // the next carry tries again
            first_tries_ = 0;
            replays_ = 0;
            shown_ = false;
        }
        if (!want || given_up_ || (held_ != 0 && actor != held_)) {
            const bool was = held_ != 0;
            held_ = 0;
            if (want && !given_up_) {  // a new Link actor mid-carry (a load): starts over on it next frame
                first_tries_ = 0;
                replays_ = 0;
                shown_ = false;
            }
            return was ? Do::release : Do::nothing;
        }
        held_ = actor;
        if (!slot0) return Do::nothing;  // not read: nothing played blind
        if (*slot0 == kPose) {
            shown_ = true;
            return Do::nothing;
        }
        if (!shown_) {
            if (first_tries_ >= kMaxFirstTries) return GiveUp(Do::refused);
            ++first_tries_;
            return Do::play;
        }
        if (replays_ >= kMaxReplays) return GiveUp(Do::flicker);
        ++replays_;
        return Do::play;
    }
    // The Link whose slot-0 plays are skipped now (0: none).
    std::uint64_t Held() const { return held_; }
    // Whether the game's play of `command` on `slot` of the held Link is skipped (the pose itself never is).
    bool Skips(std::int32_t slot, std::string_view command) const {
        return held_ != 0 && slot == 0 && command != kPose;
    }
    int Replays() const { return replays_; }

private:
    Do GiveUp(Do why) {
        given_up_ = true;
        held_ = 0;
        return why;
    }
    std::uint64_t held_ = 0;
    int first_tries_ = 0;
    int replays_ = 0;
    bool shown_ = false;
    bool given_up_ = false;
};

// The calc thread's caller (CoopCallerOrders::kCarriedPose) and the game threads' skips (hookshot's play wraps).
class Body {
public:
    std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t main_base, bool carried, std::uint64_t actor, bool other_hold);
    // Game threads: lock-free unless `actor` / `controller` is the held one (one compare for every other play).
    std::uint64_t HeldActor() const noexcept { return held_actor_.load(std::memory_order_acquire); }
    std::uint64_t HeldController() const noexcept { return held_controller_.load(std::memory_order_acquire); }
    bool SkipPlay(std::uint64_t actor, std::int32_t slot, std::string_view command);
    bool SkipSlotPlay(std::uint64_t controller, std::int32_t slot, std::string_view command);

private:
    enum class Pending : std::uint8_t { none, malloc, play };
    std::optional<CoopPuppet::Call> Play(CoopPuppet::Guest& guest, std::uint64_t actor, std::uint64_t main_base);

    std::mutex mutex_;
    Rule rule_;
    Pending pending_ = Pending::none;
    std::uint64_t block_ = 0;
    bool tried_ = false;         // this frame's step done
    bool skip_said_ = false;     // the first skip of a carry logged
    std::uint64_t skipped_ = 0;  // the game's plays skipped this carry
    std::string last_seen_;      // slot 0 when the hold began (logged)
    std::atomic<std::uint64_t> held_actor_{0};
    std::atomic<std::uint64_t> held_controller_{0};
};

Body& TheBody();

}  // namespace CoopCarriedPose
