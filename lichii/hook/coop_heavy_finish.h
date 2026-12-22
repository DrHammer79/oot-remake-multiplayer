// SPDX-License-Identifier: GPL-3.0-or-later
//
// Iron Knuckle's heavy finish (multiplayer fights, coop_enhance.h): when his attack (BasicAttack, verb 112) ended by
// itself, his own big swing follows (LargeAttack, verb 113: the game's action root has it and his fight AI never asks
// it, its module plays 'WeaponAttack' with its own wind-up and turn), then he stands open for a moment.
// The idea and its numbers: OOTRR (deanrather/ootrr, GPL-3.0), "Iron Knuckle: heavy finish"; no code of it is here.
//
// Only the owner's game runs this. The swing is asked through the game's own request function, so it is recorded and
// sent as any move of his, and every copy makes it (CoopBossNative::Table). While it runs his AI's own asks are
// answered busy: his AI waits at that ask and asks it again. A reaction (any verb his fight AI does not ask itself: a
// hit, a stun, a death) is never held and ends it.
//
// Pure. Tests: tests/lichii/heavy_finish_test.cpp.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace CoopHeavyFinish {

inline constexpr std::int32_t kAttackVerb = 112;  // BasicAttack
inline constexpr std::int32_t kFinishVerb = 113;  // LargeAttack

inline constexpr std::uint64_t kGapSteps = 6;       // after his attack ended, before the swing's wind-up
inline constexpr std::uint64_t kOpeningSteps = 36;  // he stands open after the swing
inline constexpr std::uint64_t kLeastAttack = 20;   // an attack shorter than this was no attack (refused, cut)
inline constexpr std::uint64_t kAskSteps = 10;      // asked again while busy, this long
inline constexpr std::uint64_t kStillSteps = 8;     // his animation's frame stands still this long: the swing is over
inline constexpr std::uint64_t kMostSwing = 240;    // the swing's end never seen: let go

// Not Nabooru (Enemy_MiddleBoss_IronKnuckle_Nabooru), and not a mod's own knuckles (other names).
constexpr bool Takes(std::string_view name) {
    return name == "Enemy_IronKnuckle_White" || name == "Enemy_IronKnuckle_Black" || name == "Enemy_IronKnuckle_Silver";
}

// What his fight AI asks by itself: walk, run, turn, wait, his two attacks.
constexpr bool IsOwnMove(std::int32_t verb) {
    return verb == 1 || verb == 4 || verb == 22 || verb == 40 || verb == kAttackVerb || verb == 118;
}

class Finish {
public:
    // His AI asks `verb` in the main slot at `step` (`start`: a new move, not the running one again). `on`: the
    // fight's changes are on. True: hold it (answered busy).
    bool OnAsk(std::int32_t verb, bool start, bool on, std::uint64_t step) {
        if (!IsOwnMove(verb)) {
            Reset();
            return false;
        }
        if (Holding()) {
            return true;
        }
        if (!start) {
            return false;
        }
        const bool ended = stage_ == Stage::attack && step - since_ >= kLeastAttack;
        if (ended && on) {
            Go(Stage::gap, step);
            return true;
        }
        if (verb != kAttackVerb) {
            stage_ = Stage::none;
        } else if (stage_ != Stage::attack || ended) {
            Go(Stage::attack, step);
        }
        return false;
    }
    // Whether the swing is to be asked now.
    bool Due(std::uint64_t step) {
        if (stage_ != Stage::gap || step - since_ < kGapSteps) {
            return false;
        }
        if (step - since_ >= kGapSteps + kAskSteps) {
            Reset();  // (never taken: his AI goes on)
            return false;
        }
        return true;
    }
    void Taken(std::uint64_t step) {
        if (stage_ == Stage::gap) {
            Go(Stage::swing, step);
            seen_.clear();
            frame_.reset();
        }
    }
    // Once a frame: his body's animation and its frame.
    void Watch(std::string_view animation, std::optional<float> frame, std::uint64_t step) {
        if (stage_ == Stage::swing) {
            if (step - since_ >= kMostSwing) {
                Reset();
            } else if (animation != seen_ || frame != frame_) {
                seen_ = animation;
                frame_ = frame;
                moved_ = step;
            } else if (frame && step - since_ >= kLeastAttack && step - moved_ >= kStillSteps) {
                Go(Stage::opening, step);
            }
        } else if (stage_ == Stage::opening && step - since_ >= kOpeningSteps) {
            Reset();
        }
    }
    bool Holding() const { return stage_ == Stage::gap || stage_ == Stage::swing || stage_ == Stage::opening; }
    // Another game runs him now, his death, an event.
    void Reset() { stage_ = Stage::none; }

private:
    enum class Stage : std::uint8_t { none, attack, gap, swing, opening };
    void Go(Stage stage, std::uint64_t step) {
        stage_ = stage;
        since_ = step;
        moved_ = step;
    }
    Stage stage_ = Stage::none;
    std::uint64_t since_ = 0;
    std::uint64_t moved_ = 0;
    std::string seen_;
    std::optional<float> frame_;
};

}  // namespace CoopHeavyFinish
