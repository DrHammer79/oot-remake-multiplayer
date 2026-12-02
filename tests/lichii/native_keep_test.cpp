// SPDX-License-Identifier: GPL-3.0-or-later
//
// Row 405 (coop_native_keep.h): another player's real Player kept on their place in small ground steps, never a
// hidden drift that ends in a one-frame teleport.
#include <doctest/doctest.h>

#include <cmath>

#include "coop_native_keep.h"

using namespace CoopNativeKeep;

namespace {
constexpr float kFar = 1.5f;  // the Director's kNativeFarM
}

TEST_CASE("native keep: inside the dead band nothing is done") {
    const Keep k = Step({0, 0, 0}, {kDeadM * 0.9f, 0, 0}, 16.7, kFar);
    CHECK(k.kind == Kind::none);
}

TEST_CASE("native keep: the first frame (no dt) never nudges") {
    const Keep k = Step({0, 0, 0}, {1.0f, 0, 0}, 0.0, kFar);
    CHECK(k.kind == Kind::none);
}

TEST_CASE("native keep: past the far distance it is put there at once, as before") {
    const Keep k = Step({0, 0, 0}, {2.0f, 0.5f, 0}, 16.7, kFar);
    CHECK(k.kind == Kind::snap);
    CHECK(k.to[0] == doctest::Approx(2.0f));
    CHECK(k.to[1] == doctest::Approx(0.5f));
    CHECK(k.gap == doctest::Approx(std::sqrt(4.25f)));
}

TEST_CASE("native keep: a nudge moves on the ground plane only, toward the place, never past the dead band") {
    const Keep k = Step({0, 1.0f, 0}, {0.6f, 3.0f /* other floor height: the game's */, 0.8f}, 16.7, 5.0f);
    REQUIRE(k.kind == Kind::nudge);
    CHECK(k.to[1] == doctest::Approx(1.0f));  // height left to its own Player code
    const float moved = std::hypot(k.to[0], k.to[2]);
    CHECK(moved > 0.0f);
    CHECK(moved <= kNudgeMaxMps * 0.0167f + 1e-5f);
    CHECK(k.to[0] / k.to[2] == doctest::Approx(0.6f / 0.8f));  // straight toward it
    CHECK(1.0f - moved >= kDeadM - 1e-5f);                     // the gap was 1.0 m: it stays outside the band
}

TEST_CASE("native keep: a body that falls behind a run is pulled along in invisible steps, never snapped") {
    // Their player runs 7 m/s; the real Player covers 20 % less (a slower game, merged stick frames): before row
    // 405 that put it 1.5 m behind in ~1 s and then teleported it forward. Now it ends a little behind, in even
    // steps, with no put-back at all.
    Vec3 body{0, 0, 0};
    Vec3 them{0, 0, 0};
    const double dt = 1000.0 / 60.0;
    float worst_step = 0.0f, worst_gap = 0.0f;
    int snaps = 0;
    for (int f = 0; f < 600; ++f) {
        them[0] += 7.0f * static_cast<float>(dt) / 1000.0f;
        const Vec3 before = body;
        body[0] += 0.8f * 7.0f * static_cast<float>(dt) / 1000.0f;  // the game's own move from the stick
        const Keep k = Step(body, them, dt, kFar);
        if (k.kind == Kind::snap) ++snaps;
        if (k.kind != Kind::none) body = k.to;
        worst_step = std::max(worst_step, std::fabs(body[0] - before[0]));
        worst_gap = std::max(worst_gap, them[0] - body[0]);
    }
    CHECK(snaps == 0);
    CHECK(worst_gap < 1.0f);
    // A frame's step: the run's own plus at most kNudgeMaxMps: never a jump.
    CHECK(worst_step <= (0.8f * 7.0f + kNudgeMaxMps) * static_cast<float>(dt) / 1000.0f + 1e-4f);
}

TEST_CASE("native keep: a hitch counts as at most kMaxStepMs") {
    const Keep k = Step({0, 0, 0}, {1.4f, 0, 0}, 1000.0, kFar);
    REQUIRE(k.kind == Kind::nudge);
    CHECK(k.to[0] <= kNudgeMaxMps * static_cast<float>(kMaxStepMs) / 1000.0f + 1e-5f);
}

TEST_CASE("native keep: a place that is not a number does nothing") {
    CHECK(Step({0, 0, 0}, {NAN, 0, 0}, 16.7, kFar).kind == Kind::none);
    CHECK(Step({INFINITY, 0, 0}, {0, 0, 0}, 16.7, kFar).kind == Kind::none);
}

TEST_CASE("native keep: the meter's line every 5 s while anything was done, none while quiet") {
    Meter m;
    Keep nudge;
    nudge.kind = Kind::nudge;
    nudge.gap = 0.42f;
    Keep snap;
    snap.kind = Kind::snap;
    snap.gap = 1.7f;
    CHECK_FALSE(m.Step(nudge, 1000).has_value());
    CHECK_FALSE(m.Step(snap, 2000).has_value());
    const auto line = m.Step(Keep{}, 6000);
    REQUIRE(line.has_value());
    CHECK(line->find("1 of 3 frames nudged (ground gap max 0.42 m)") != std::string::npos);
    CHECK(line->find("1 put there at once (max 1.70 m)") != std::string::npos);
    CHECK_FALSE(m.Step(Keep{}, 12000).has_value());  // a quiet 5 s: no line
}

TEST_CASE("native keep: a nudge goes on by the body's own move (review-carry-400: a setter a frame late)") {
    const double dt = 1000.0 / 60.0;
    const Keep plain = Step({0, 0, 0}, {1.0f, 0, 0}, dt, kFar);
    const Keep led = Step({0, 0, 0}, {1.0f, 0, 0}, dt, kFar, Vec3{6.0f, -9.0f, 1.2f});
    REQUIRE(plain.kind == Kind::nudge);
    REQUIRE(led.kind == Kind::nudge);
    CHECK(led.to[0] - plain.to[0] == doctest::Approx(6.0f * dt / 1000.0));
    CHECK(led.to[2] - plain.to[2] == doctest::Approx(1.2f * dt / 1000.0));
    CHECK(led.to[1] == doctest::Approx(0.0f));  // height still its own
    // A read across a warp or a put-back (90 m/s) is no run: no lead.
    const Keep warp = Step({0, 0, 0}, {1.0f, 0, 0}, dt, kFar, Vec3{90.0f, 0, 0});
    CHECK(warp.to[0] == doctest::Approx(plain.to[0]));
    // No nudge, no lead (inside the band nothing is written).
    CHECK(Step({0, 0, 0}, {0.1f, 0, 0}, dt, kFar, Vec3{6.0f, 0, 0}).kind == Kind::none);
}
