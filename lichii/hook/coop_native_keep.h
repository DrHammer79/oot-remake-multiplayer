// SPDX-License-Identifier: GPL-3.0-or-later
//
// Row 405 (owner, rc7: "the game gets desynced for a little bit then syncs back and it looks like things just
// teleported"; "I ran across the field and sometimes the puppet teleported forward").
//
// Another player's REAL Player (row 11, the native copy) walks by itself: its player's move stick is handed to it
// each game frame (coop_player_input.h Queue) and the game's own Player code moves it. Nothing kept it on its
// player's place except a put-back past kNativeFarM (1.5 m), at once and unlogged (Director, coop_puppet.cpp). Any
// difference between the two games (frame times, a merged or repeated stick frame, a slope, a step) adds up while
// they run, so it drifted a metre and a half off unseen, then jumped there in one frame: a teleport, forward when
// it had fallen behind.
//
// Keep: each game frame the real Player is moved a little toward where its player is (the same place their puppet
// would be drawn), on the ground plane only (its own Player code keeps it on the floor), and only past a dead band
// (the stick moves it; the band is the small lead the live stick has over the show delay's place). At most
// kNudgeMaxMps, so a step of it is never seen (a 60 fps frame: 6.7 cm at most). Past the far distance it is still
// put there at once (a real stray: a lost frame, another floor), as before. No emulator code:
// tests/lichii/native_keep_test.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace CoopNativeKeep {

using Vec3 = std::array<float, 3>;  // x, y (up), z

// Off by this much on the ground plane, nothing is done (metres).
inline constexpr float kDeadM = 0.3f;
// What is past the dead band closes by 1 - e^(-dt/kTauMs) a frame.
inline constexpr float kTauMs = 150.0f;
// And by at most this many metres a second.
inline constexpr float kNudgeMaxMps = 4.0f;
// A frame counts as at most this (a hitch, a load: no big step after it).
inline constexpr double kMaxStepMs = 50.0;

enum class Kind { none, nudge, snap };

struct Keep {
    Kind kind = Kind::none;
    Vec3 to{};         // where to put it (nudge, snap)
    float gap = 0.0f;  // how far off it was (nudge: on the ground plane; snap: in space)
};

inline float Distance(const Vec3& a, const Vec3& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

// A body's own speed past this (metres a second) is not its run (a warp, a put-back read): no lead from it.
inline constexpr float kOwnMaxMps = 20.0f;

// `at`: where the real Player is now; `want`: where its player is (taken to this frame); `dt_ms`: since the last
// call (0 on the first: no nudge); `far_m`: past this, at once (the Director's kNativeFarM). `own`: the real
// Player's own velocity (m/s, from its last two reads; unset: none). review-carry-400: the game's setter may land
// a frame late, after the Player's own move of that frame; a nudge written at this frame's read would then pull a
// running Player back by one frame's move (a small rubber band). So a nudge goes on from where its own move takes
// it: + own x dt on the ground plane.
inline Keep Step(const Vec3& at, const Vec3& want, double dt_ms, float far_m,
                 const std::optional<Vec3>& own = std::nullopt) {
    Keep k;
    for (float v : at) {
        if (!std::isfinite(v)) return k;
    }
    for (float v : want) {
        if (!std::isfinite(v)) return k;
    }
    const float d = Distance(at, want);
    if (d > far_m) {
        k.kind = Kind::snap;
        k.to = want;
        k.gap = d;
        return k;
    }
    const float dx = want[0] - at[0], dz = want[2] - at[2];
    const float h = std::sqrt(dx * dx + dz * dz);
    if (h <= kDeadM || !(dt_ms > 0.0)) return k;
    const double dt = std::min(dt_ms, kMaxStepMs);
    const float excess = h - kDeadM;
    const float close = excess * (1.0f - std::exp(-static_cast<float>(dt) / kTauMs));
    const float step = std::min(close, kNudgeMaxMps * static_cast<float>(dt) / 1000.0f);
    k.kind = Kind::nudge;
    k.gap = h;
    k.to = at;
    k.to[0] += dx / h * step;
    k.to[2] += dz / h * step;
    if (own && std::isfinite((*own)[0]) && std::isfinite((*own)[2])) {
        const float speed = std::sqrt((*own)[0] * (*own)[0] + (*own)[2] * (*own)[2]);
        if (speed <= kOwnMaxMps) {
            k.to[0] += (*own)[0] * static_cast<float>(dt) / 1000.0f;
            k.to[2] += (*own)[2] * static_cast<float>(dt) / 1000.0f;
        }
    }
    return k;
}

// The proof line: every kReportMs while anything was done, how often and how far it was off.
class Meter {
public:
    static constexpr std::uint64_t kReportMs = 5000;

    std::optional<std::string> Step(const Keep& k, std::uint64_t now_ms) {
        if (start_ms_ == 0 || now_ms < start_ms_) start_ms_ = now_ms;
        ++frames_;
        if (k.kind == Kind::nudge) {
            ++nudged_;
            nudge_max_ = std::max(nudge_max_, k.gap);
        } else if (k.kind == Kind::snap) {
            ++snapped_;
            snap_max_ = std::max(snap_max_, k.gap);
        }
        if (now_ms - start_ms_ < kReportMs) return std::nullopt;
        std::optional<std::string> line;
        if (nudged_ != 0 || snapped_ != 0) {
            char buf[200];
            std::snprintf(buf, sizeof(buf),
                          "real Player kept on their place: %d of %d frames nudged (ground gap max %.2f m), "
                          "%d put there at once (max %.2f m)",
                          nudged_, frames_, nudge_max_, snapped_, snap_max_);
            line = buf;
        }
        *this = Meter();
        start_ms_ = now_ms;
        return line;
    }
    void Reset() { *this = Meter(); }

private:
    std::uint64_t start_ms_ = 0;
    int frames_ = 0;
    int nudged_ = 0;
    int snapped_ = 0;
    float nudge_max_ = 0.0f;
    float snap_max_ = 0.0f;
};

}  // namespace CoopNativeKeep
