// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// design-sync-all2-0152 S0 (B1): another player is shown by more than one body (their real Link in plain movement, a
// posed stand-in for actions, a form's). At a change the one drawn stops and the other starts within a frame, each at
// its own place and pose, and no other meter sees it: the new body was hidden, so its first read is skipped. Here the
// step is measured across BOTH bodies: from the place the old one was last drawn at to the first place of the new one,
// less what their player's own place moved meanwhile, and the biggest turn of a bone (one skeleton only).
// Counting only (coop_smooth_stats.h "body changes"). No emulator code: tested in tests/lichii/snap_test.cpp.

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "coop_snap.h"

namespace CoopBodyChange {

// Not drawn for longer than this between the two: they came back, no change of body.
inline constexpr std::uint64_t kAwayMs = 500;
// The new body's place is read back from the game: up to this many frames it may still be its parked spot.
inline constexpr int kParkedFrames = 10;

template <typename Bones>
class Watch {
public:
    struct Change {
        float step_m = 0.0f;  // beyond their own walk
        std::optional<Bones> before{};  // the old body's bones as last drawn (unset: not read)
        bool carried = false;           // in a carry, whose code places the body
    };
    // One player's shown body this frame: its `actor` (0: none), its place read from the game, and `theirs`, the place
    // their player is shown at. `read(actor)`: a body's bones, asked for only at a change. A change is given in the
    // first frame the new body's place is known.
    template <typename Read>
    std::optional<Change> Frame(std::uint64_t actor, const CoopSnap::Vec3& at, const CoopSnap::Vec3& theirs,
                                bool carried, std::uint64_t now_ms, Read&& read) {
        if (actor == 0) {
            return std::nullopt;
        }
        if (actor_ == 0 || now_ms < ms_ || now_ms - ms_ > kAwayMs) {
            pending_.reset();
        } else if (actor != actor_) {
            if (!pending_) {
                pending_ = Pending{at_, theirs_, read(actor_), carried_, 0};
            }
            pending_->carried = pending_->carried || carried;
            pending_->frames = 0;
            Keep(actor, at, theirs, carried, now_ms);
            return std::nullopt;  // (its place is read as it was before it was put here)
        } else if (pending_) {
            CoopSnap::Vec3 walked{};
            for (std::size_t i = 0; i < 3; ++i) {
                walked[i] = pending_->at[i] + (theirs[i] - pending_->theirs[i]);
            }
            const float step = CoopSnap::Distance(at, walked);
            if (step < CoopSnap::kWarpM) {
                Change out{step, std::move(pending_->bones), pending_->carried || carried};
                pending_.reset();
                Keep(actor, at, theirs, carried, now_ms);
                return out;
            }
            if (++pending_->frames >= kParkedFrames) {
                pending_.reset();  // a warp
            }
        }
        Keep(actor, at, theirs, carried, now_ms);
        return std::nullopt;
    }

private:
    struct Pending {
        CoopSnap::Vec3 at{};
        CoopSnap::Vec3 theirs{};
        std::optional<Bones> bones{};
        bool carried = false;
        int frames = 0;
    };
    void Keep(std::uint64_t actor, const CoopSnap::Vec3& at, const CoopSnap::Vec3& theirs, bool carried,
              std::uint64_t now_ms) {
        actor_ = actor;
        at_ = at;
        theirs_ = theirs;
        carried_ = carried;
        ms_ = now_ms;
    }
    std::uint64_t actor_ = 0;
    CoopSnap::Vec3 at_{};
    CoopSnap::Vec3 theirs_{};
    bool carried_ = false;
    std::uint64_t ms_ = 0;
    std::optional<Pending> pending_;
};

}  // namespace CoopBodyChange
