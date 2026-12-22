// SPDX-License-Identifier: GPL-3.0-or-later
// The view held still while the Trial of Courage party's pause holds the world (owner-trial-pick-camera-zoom-0152;
// dauro 12-22: "when choosing a perk, the screen goes to like a zoomed out image of the arena while choosing").
//
// The party's pause takes the game's GamePause hold with no menu over it (coop_pause_world.h PartyHoldStep: "no menu,
// no capture: only the hold"). The game's own + menu covers the world with a still capture for as long as it has that
// hold, so what the game's camera shows under the hold is never seen there; under our hold it is on screen. So the
// module does what the capture does: the gameplay view (hos_coop_view) stays the last one built before our hold, and
// goes back to the game's once the hold is let go and the game's view is back at it (at most kTailMs later).
// Not proven in a game: that it is the camera's place that leaves under the hold. The 'moved' and 'off' lines say it:
// a place that never moved while the picture still changed is the lens or a layer, not this.
//
// Pure: no game memory. One game thread (the view hook's).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace CoopHoldView {

// free: nothing holds the world for a run: the game's view, remembered. other: a hold that is not ours is in (a menu
// that stops the world: its own capture covers the world), or ours is wanted and not in: the game's view, NOT
// remembered (it may be the one under a hold). ours: our hold is in: the remembered view is shown.
enum class Mode : std::uint8_t { free = 0, other = 1, ours = 2 };

inline constexpr double kMovedM = 0.05;          // eye or aim farther than this from the held view: the game's view left it
inline constexpr std::uint64_t kTailMs = 400;    // after the let go: the longest wait for the game's view to come back
// No Step for this long (the game built no view: a load, another camera), and our hold is no longer in at the next one:
// let go at once, with no tail (the held view may be of a scene that is gone).
inline constexpr std::uint64_t kGapMs = 1000;

enum class Line : std::uint8_t { none, on, moved, off };

struct Out {
    bool replaced = false;      // eye and target are the held view now
    Line line = Line::none;     // what to say (each at most once a hold)
    double away_m = 0.0;        // moved: the game's view from the held one now; off: the most it was during the hold
    double back_m = 0.0;        // off: the game's view from the held one as it is let go
    std::uint64_t held_ms = 0;  // off: how long it was held
    std::array<double, 3> eye{}, target{};   // on: the held view; moved: the game's own
};

class Keeper {
public:
    Out Step(double eye[3], double target[3], Mode mode, std::uint64_t now_ms) {
        Out out;
        bool finite = true;
        for (std::size_t i = 0; i < 3; ++i) finite = finite && std::isfinite(eye[i]) && std::isfinite(target[i]);
        const bool gap = now_ms - last_ms_ > kGapMs;
        last_ms_ = now_ms;
        if (!holding_) {
            if (mode != Mode::ours || !have_) {
                if (mode == Mode::free && finite) Remember(eye, target);
                return out;
            }
            holding_ = true;
            released_ = false;
            said_moved_ = false;
            since_ms_ = now_ms;
            most_m_ = 0.0;
            out.line = Line::on;
            out.eye = eye_;
            out.target = target_;
        }
        const double away = finite ? std::max(Distance(eye, eye_), Distance(target, target_)) : 0.0;
        if (mode == Mode::ours) {
            released_ = false;
        } else {
            if (!released_) {
                released_ = true;
                released_ms_ = now_ms;
            }
            if (gap || away <= kMovedM || now_ms - released_ms_ >= kTailMs) {
                holding_ = false;
                out.line = Line::off;
                out.away_m = most_m_;
                out.back_m = away;
                out.held_ms = now_ms - since_ms_;
                if (mode == Mode::free && finite) Remember(eye, target);
                return out;
            }
        }
        most_m_ = std::max(most_m_, away);
        if (away > kMovedM && !said_moved_ && out.line == Line::none) {
            said_moved_ = true;
            out.line = Line::moved;
            out.away_m = away;
            for (std::size_t i = 0; i < 3; ++i) {
                out.eye[i] = eye[i];
                out.target[i] = target[i];
            }
        }
        for (std::size_t i = 0; i < 3; ++i) {
            eye[i] = eye_[i];
            target[i] = target_[i];
        }
        out.replaced = true;
        return out;
    }
    // Another view took this frame (the Customize page's, a watching player's): nothing held, nothing remembered.
    void Drop() {
        holding_ = false;
        have_ = false;
    }
    bool Holding() const { return holding_; }

private:
    void Remember(const double eye[3], const double target[3]) {
        for (std::size_t i = 0; i < 3; ++i) {
            eye_[i] = eye[i];
            target_[i] = target[i];
        }
        have_ = true;
    }
    static double Distance(const double a[3], const std::array<double, 3>& b) {
        return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    }

    std::array<double, 3> eye_{}, target_{};
    bool have_ = false;
    bool holding_ = false;
    bool released_ = false;
    bool said_moved_ = false;
    std::uint64_t since_ms_ = 0;
    std::uint64_t released_ms_ = 0;
    std::uint64_t last_ms_ = 0;
    double most_m_ = 0.0;
};

}  // namespace CoopHoldView
