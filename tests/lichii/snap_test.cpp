// Tests for the puppet's eased jumps and snap meter (lichii/hook/coop_snap.h, issue 194).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "coop_body_change.h"
#include "coop_snap.h"

using CoopSnap::Meter;
using CoopSnap::Smoother;
using CoopSnap::Vec3;

namespace {

// Draws `frames` frames 33 ms apart toward `target`, from `t0`; the longest drawn step.
float Run(Smoother& s, const Vec3& target, std::uint64_t& now, int frames, Vec3* last = nullptr) {
    Meter m;
    if (s.Drawn()) {
        m.Step(*s.Drawn());
    }
    float worst = 0.0f;
    for (int i = 0; i < frames; ++i) {
        now += 33;
        const Vec3 d = s.Step(target, now);
        if (s.Drawn()) {
            if (const auto snap = m.Step(d)) {
                worst = std::max(worst, *snap);
            }
        }
        if (last != nullptr) {
            *last = d;
        }
    }
    return worst;
}

}  // namespace

TEST_CASE("snap: the first place is drawn as given, walking is drawn as given") {
    Smoother s;
    CHECK(s.Step({1, 2, 3}, 0) == Vec3{1, 2, 3});
    CHECK(s.Step({1.2f, 2, 3}, 33) == Vec3{1.2f, 2, 3});
    CHECK_FALSE(s.Easing());
}

TEST_CASE("snap: a held puppet's cutscene end (a door, 4 m) is eased, no drawn step past kSnapM") {
    Smoother s;
    std::uint64_t now = 0;
    s.Step({0, 0, 0}, now);
    float jump = 0.0f;
    now += 33;
    // The place jumps 4 m at once (the end of their door cutscene before the fix).
    CHECK(s.Step({4, 0, 0}, now, true, &jump) == Vec3{0, 0, 0});
    CHECK(jump == doctest::Approx(4.0f));
    CHECK(s.Easing());
    Vec3 last{};
    CHECK(Run(s, {4, 0, 0}, now, 30, &last) == 0.0f);  // no snap
    CHECK(last[0] == doctest::Approx(4.0f));            // and it got there
    CHECK_FALSE(s.Easing());
}

TEST_CASE("snap: a long jump closes at kEaseSpeed, still no snap at 30 fps") {
    Smoother s;
    std::uint64_t now = 0;
    s.Step({0, 0, 0}, now);
    CHECK(CoopSnap::EaseMs(15.0f) == 1000);
    CHECK(CoopSnap::EaseMs(1.0f) == CoopSnap::kEaseMs);
    Vec3 last{};
    CHECK(Run(s, {15, 0, 0}, now, 60, &last) == 0.0f);
    CHECK(last[0] == doctest::Approx(15.0f));
}

TEST_CASE("snap: while easing, the target's own movement is followed") {
    Smoother s;
    std::uint64_t now = 0;
    s.Step({0, 0, 0}, now);
    now += 33;
    s.Step({3, 0, 0}, now);  // jump: ease starts
    // They walk on 0.2 m a frame; the drawn place keeps closing in and ends on them.
    Meter m;
    m.Step(*s.Drawn());
    float x = 3.0f;
    Vec3 d{};
    for (int i = 0; i < 20; ++i) {
        now += 33;
        x += 0.2f;
        d = s.Step({x, 0, 0}, now);
        CHECK_FALSE(m.Step(d).has_value());
    }
    CHECK(d[0] == doctest::Approx(x));
}

TEST_CASE("snap: a warp (past kWarpM) is drawn at once and counted as a warp, not a near snap") {
    Smoother s;
    Meter m;
    s.Step({0, 0, 0}, 0);
    m.Step({0, 0, 0});
    const Vec3 d = s.Step({50, 0, 0}, 33);
    CHECK(d == Vec3{50, 0, 0});
    CHECK_FALSE(s.Easing());
    const auto snap = m.Step(d);
    REQUIRE(snap.has_value());
    CHECK(*snap == doctest::Approx(50.0f));
    CHECK(m.Snaps() == 1);
    CHECK(m.NearSnaps() == 0);
}

TEST_CASE("interactions-smooth P1: EaseFrom draws from the game's place and eases to the target over its time") {
    CoopSnap::Smoother s;
    s.Set({0.0f, 0.0f, 0.0f});
    s.EaseFrom({0.3f, 0.0f, 0.0f}, 200);  // a short gap (under kSnapM) is eased too, never one step
    const CoopSnap::Vec3 target{0.0f, 0.0f, 0.0f};
    auto d = s.Step(target, 1000);
    CHECK(d[0] == doctest::Approx(0.3f));
    d = s.Step(target, 1100);
    CHECK(d[0] == doctest::Approx(0.15f));
    d = s.Step(target, 1200);
    CHECK(d[0] == doctest::Approx(0.0f));
    // Far (under kWarpM): drawn from there too; past kWarpM: at once.
    s.EaseFrom({3.0f, 0.0f, 0.0f}, 200);
    CHECK(s.Step(target, 2000)[0] == doctest::Approx(3.0f));
    s.EaseFrom({CoopSnap::kWarpM + 1.0f, 0.0f, 0.0f}, 200);
    CHECK(s.Step(target, 3000)[0] == doctest::Approx(0.0f));
}

TEST_CASE("snap: the meter counts a near snap, and Set (a hide) starts again with no ease") {
    Meter m;
    m.Step({0, 0, 0});
    CHECK_FALSE(m.Step({0.5f, 0, 0}).has_value());
    CHECK(m.Step({3, 0, 0}).has_value());
    CHECK(m.NearSnaps() == 1);
    m.Reset();
    CHECK_FALSE(m.Step({100, 0, 0}).has_value());

    Smoother s;
    s.Step({0, 0, 0}, 0);
    s.Set({5, 0, 0});  // hidden at their place: shown again there, no ease from the old spot
    CHECK(s.Step({5, 0, 0}, 33) == Vec3{5, 0, 0});
    CHECK_FALSE(s.Easing());
}

TEST_CASE("snap: a broken place is passed through, not eased") {
    Smoother s;
    s.Step({0, 0, 0}, 0);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const Vec3 d = s.Step({nan, 0, 0}, 33);
    CHECK(std::isnan(d[0]));
    CHECK(s.Step({0.1f, 0, 0}, 66) == Vec3{0.1f, 0, 0});
}

TEST_CASE("snap: while held (their cutscene) a jump is a real teleport, drawn at once") {
    Smoother s;
    s.Step({0, 0, 0}, 0, false);
    float jump = 0.0f;
    CHECK(s.Step({2, 0, 0}, 33, false, &jump) == Vec3{2, 0, 0});
    CHECK(jump == doctest::Approx(2.0f));
    CHECK_FALSE(s.Easing());
    // Their event moving them smoothly is no jump.
    CHECK(s.Step({2.3f, 0, 0}, 66, false, &jump) == Vec3{2.3f, 0, 0});
    CHECK(jump == 0.0f);
}

TEST_CASE("snap: a jump is the target's own move, so running during a long ease starts no new one") {
    Smoother s;
    std::uint64_t now = 0;
    s.Step({0, 0, 0}, now);
    now += 33;
    float jump = 0.0f;
    s.Step({15, 0, 0}, now, true, &jump);  // a 15 m gap: closes over 1 s
    CHECK(jump == doctest::Approx(15.0f));
    // They run on at 0.5 m a frame: ease plus run is more than kSnapM a frame, but the target's
    // own move is not, so the ease goes on with no stop (each frame further than the last).
    float x = 15.0f;
    float last = s.Drawn()->at(0);
    for (int i = 0; i < 20; ++i) {
        now += 33;
        x += 0.5f;
        const Vec3 d = s.Step({x, 0, 0}, now, true, &jump);
        CHECK(jump == 0.0f);
        CHECK(d[0] > last);
        last = d[0];
    }
    CHECK(s.Easing());
}

TEST_CASE("snap: a new puppet eases from where the game made it (no 0.8 m spawn pop)") {
    Smoother s;
    std::uint64_t now = 0;
    // The game made it where its player was a few frames ago; the player is 0.835 m on now.
    s.Spawned({0, 0, 0}, {0.835f, 0, 0});
    float jump = 0.0f;
    CHECK(s.Step({0.835f, 0, 0}, now, true, &jump) == Vec3{0, 0, 0});  // drawn where it was made
    CHECK(s.FromSpawn());
    CHECK(jump == doctest::Approx(0.835f));
    Vec3 last{};
    CHECK(Run(s, {0.835f, 0, 0}, now, 15, &last) == 0.0f);  // no drawn step past kSnapM
    CHECK(last[0] == doctest::Approx(0.835f));
    CHECK_FALSE(s.FromSpawn());  // later steps are ordinary
    // Spawned after the first Step changes nothing (only a new puppet).
    s.Spawned({50, 0, 0}, {0.9f, 0, 0});
    CHECK(s.Step({0.9f, 0, 0}, now + 33) == Vec3{0.9f, 0, 0});
    // Reset (a new puppet in the slot) forgets it.
    s.Spawned({1.5f, 1, 1}, {1, 1, 1});
    s.Reset();
    CHECK(s.Step({1, 1, 1}, now + 66) == Vec3{1, 1, 1});
    CHECK_FALSE(s.FromSpawn());
    // A made spot farther than kSpawnLagM (a half-made actor's place): drawn at the target at once.
    Smoother far;
    far.Spawned({0, 0, 0}, {4, 5, 6});
    CHECK(far.Step({4, 5, 6}, 0) == Vec3{4, 5, 6});
    CHECK_FALSE(far.FromSpawn());
}

// jitter-b (owner-deku 20261114-100649): at 7 fps a running player moves about 0.9 m a frame.
// That is no jump: drawn where they are, not eased (each ease held the puppet back again).
TEST_CASE("snap: a long frame's run is no jump") {
    Smoother s;
    std::uint64_t now = 1000;
    float jump = 0.0f;
    s.Step({0, 0, 0}, now);
    for (int i = 1; i <= 10; ++i) {
        now += 143;  // 7 frames a second
        const Vec3 at{0.86f * static_cast<float>(i), 0, 0};
        CHECK(s.Step(at, now, true, &jump) == at);
        CHECK(jump == 0.0f);
        CHECK_FALSE(s.Easing());
    }
    // The same move in one 33 ms frame is a jump, eased.
    now += 33;
    CHECK(s.Step({8.6f + 1.5f, 0, 0}, now, true, &jump) == Vec3{8.6f, 0, 0});
    CHECK(jump > 0.0f);
    CHECK(s.Easing());
}

// fix-194-cutscene-snapback: the pose stream across a whole short event, as DrawAt feeds the smoother: no drawn step
// back toward where the event began when it ends, and no drawn step longer than one walking step plus kSnapM.
TEST_CASE("snap: issue 194: our event (a hide) while they walk 6 m: shown again where they are, no step back") {
    Smoother s;
    Meter m;
    std::uint64_t now = 0;
    Vec3 at{0, 0, 0};
    m.Step(s.Step(at, now));
    for (int f = 0; f < 30; ++f) {  // our event: hidden, Set to their place each frame (coop_puppet.cpp hide branch)
        now += 33;
        at[0] += 0.2f;
        s.Set(at);
        m.Reset();
    }
    float worst = 0.0f;
    Vec3 last = s.Step(at, now += 33);
    CHECK(last[0] == doctest::Approx(at[0]));  // drawn where they are, not where our event began
    for (int f = 0; f < 30; ++f) {
        at[0] += 0.2f;
        const Vec3 d = s.Step(at, now += 33);
        CHECK(d[0] >= last[0]);  // never back
        if (const auto snap = m.Step(d)) worst = std::max(worst, *snap);
        last = d;
    }
    CHECK(worst == 0.0f);
}

TEST_CASE("snap: issue 194: their event (held, followed) through a door: its end draws no step back") {
    Smoother s;
    Meter m;
    std::uint64_t now = 0;
    Vec3 at{0, 0, 0};
    m.Step(s.Step(at, now));
    for (int f = 0; f < 45; ++f) {  // held: the event walks them 4.5 m through the door, followed at once
        at[0] += 0.1f;
        m.Step(s.Step(at, now += 33, false));
    }
    float worst = 0.0f;
    Vec3 last = at;
    for (int f = 0; f < 30; ++f) {  // the event ends: shown, they walk on
        at[0] += 0.2f;
        const Vec3 d = s.Step(at, now += 33);
        CHECK(d[0] >= last[0]);
        if (const auto snap = m.Step(d)) worst = std::max(worst, *snap);
        last = d;
    }
    CHECK(worst == 0.0f);
    CHECK_FALSE(s.Easing());
}

// design-sync-all-0152 S0: the meter judges a step with the frame's own time, as the smoother does.
TEST_CASE("snap: a run at 7 m/s with one long frame draws no snap, a real one still does") {
    Meter m;
    std::uint64_t now = 0;
    float x = 0.0f;
    const auto frame = [&](std::uint64_t ms) {
        now += ms;
        x += 7.0f * static_cast<float>(ms) / 1000.0f;
        return m.Step({x, 0, 0}, now);
    };
    m.Step({0, 0, 0}, 0);
    for (int i = 0; i < 10; ++i) CHECK_FALSE(frame(16));
    CHECK_FALSE(frame(100));
    CHECK_FALSE(m.InTime());  // 0.70 m: under kSnapM as it is
    CHECK_FALSE(frame(120));  // 0.84 m in 120 ms: the run, not a snap
    CHECK(m.InTime());
    CHECK_FALSE(frame(16));
    CHECK_FALSE(m.InTime());
    CHECK(m.Snaps() == 0);
    // Read back from the game, the long frame's step is seen one frame later.
    m.Step({x, 0, 0}, now += 120);
    x += 0.84f;
    CHECK_FALSE(m.Step({x, 0, 0}, now += 16));
    CHECK(m.InTime());
    // 1.5 m in one ordinary frame is a snap; so is 3 m in the long one.
    for (int i = 0; i < 2; ++i) frame(16);
    x += 1.5f;
    CHECK(frame(16));
    x += 3.0f;
    CHECK(frame(120));
    CHECK(m.Snaps() == 2);
    // After a reset the time before it says nothing.
    m.Reset();
    m.Step({0, 0, 0}, now += 200);
    CHECK(m.Step({1.2f, 0, 0}, now += 16));
}

// design-sync-all2-0152 S0 (B1): the step across two bodies of one player, which no body's own meter sees.
TEST_CASE("body change: the step from their real Link to the stand-in is measured across both, less their own walk") {
    using Watch = CoopBodyChange::Watch<int>;
    constexpr std::uint64_t kLink = 0x10, kStandIn = 0x20;
    int reads = 0;
    const auto bones = [&](std::uint64_t actor) -> std::optional<int> {
        ++reads;
        return static_cast<int>(actor);
    };
    // They walk 0.1 m a frame; the real Link stands `ahead` of the place they are shown at.
    struct Result {
        std::optional<Watch::Change> got{};
        int changes = 0;
    };
    const auto run = [&](float ahead, float parked, bool carried, std::uint64_t gap_ms) {
        Watch w;
        Result out;
        std::uint64_t now = 1000;
        float x = 0.0f;
        const auto frame = [&](std::uint64_t actor, float at, float y) {
            if (auto c = w.Frame(actor, {at, y, 0}, {x, 0, 0}, carried, now, bones)) {
                out.got = c;
                ++out.changes;
            }
            now += 16;
            x += 0.1f;
        };
        for (int i = 0; i < 10; ++i) frame(kLink, x + ahead, 0);
        now += gap_ms;
        frame(kStandIn, x, parked);  // read before it is put at its place
        for (int i = 0; i < 10; ++i) frame(kStandIn, x, 0);
        return out;
    };
    const Result hop = run(0.9f, -500.0f, false, 0);
    REQUIRE(hop.changes == 1);
    CHECK(hop.got->step_m == doctest::Approx(0.9f).epsilon(0.01));
    CHECK(hop.got->before == static_cast<int>(kLink));
    CHECK_FALSE(hop.got->carried);
    CHECK(reads == 1);  // bones are read at a change only
    const Result even = run(0.0f, 0.0f, false, 0);
    REQUIRE(even.changes == 1);
    CHECK(even.got->step_m < 0.01f);  // two frames of walking are no step
    CHECK(run(0.9f, 0.0f, true, 0).got->carried);
    CHECK(run(0.9f, 0.0f, false, 2000).changes == 0);  // away for 2 s: shown again, not changed
    CHECK(run(60.0f, 0.0f, false, 0).changes == 0);    // a warp
}

// design-sync-all2-0152 S8: the stand-in appears at the late place while the real Player was ahead of it.
TEST_CASE("snap: S8: a stand-in starts where the real Player was drawn and closes the gap with no hop") {
    const float walk = 7.0f * 0.016f;
    Smoother s;
    std::uint64_t now = 1000;
    float late = 0.0f;
    Vec3 last{0.9f, 0, 0};  // the real Player, 0.9 m ahead of the late place
    s.EaseFrom(last, CoopSnap::BodyEaseMs(0.9f));
    float worst = 0.0f, back = 0.0f;
    for (int i = 0; i < 20; ++i, now += 16) {
        late += walk;
        const Vec3 d = s.Step({late, 0, 0}, now);
        worst = std::max(worst, d[0] - last[0]);
        back = std::max(back, last[0] - d[0]);
        last = d;
    }
    CHECK(worst <= walk + 0.1f);
    CHECK(back <= 1e-4f);
    CHECK(last[0] == doctest::Approx(late));  // closed within 150 ms
    CHECK(CoopSnap::BodyEaseMs(0.9f) == CoopSnap::kBodyEaseMs);
    CHECK(CoopSnap::BodyEaseMs(2.0f) == 200);  // a longer gap at 10 m/s
}

TEST_CASE("snap: S8: the real Player starts at its stand-in's place, goes its own way and the gap is gone in the end") {
    using CoopSnap::BodyChange;
    const float walk = 7.0f * 0.016f;
    BodyChange c;
    std::uint64_t now = 1000;
    CHECK_FALSE(c.Shows(BodyChange::Body::stand_in, 2, now));  // the first body: nothing to ease from
    now += 16;
    REQUIRE(c.Shows(BodyChange::Body::real, 1, now));
    CHECK(c.LastActor() == 2);
    c.Begin({-0.6f, 0.4f, 0}, 1.0f, now);  // the stand-in is 0.6 m behind, on a step
    CHECK(c.YawLeft(now) == doctest::Approx(1.0f));
    Vec3 body{0, 0, 0};
    float own = 0.0f, last = -0.6f, worst = 0.0f;
    for (int i = 0; i < 20; ++i, now += 16) {
        if (i > 0) CHECK_FALSE(c.Shows(BodyChange::Body::real, 1, now));
        if (c.Easing(1)) body = c.StepReal(body, now);
        // On the step its stand-in stood on, not inside it; from there its height is its own code's.
        CHECK(body[1] == (i == 0 ? 0.4f : 0.0f));
        body[1] = 0.0f;
        worst = std::max(worst, body[0] - last);
        CHECK(body[0] >= last - 1e-4f);
        last = body[0];
        body[0] += walk;  // its own move by the stick
        own += walk;
    }
    CHECK(worst <= walk + 0.1f);
    CHECK_FALSE(c.Easing(1));
    CHECK(body[0] == doctest::Approx(own));
    // Further off than the keep's far distance (a stray): not eased, the keep puts it on its place.
    REQUIRE(c.Shows(BodyChange::Body::stand_in, 2, now));
    REQUIRE(c.Shows(BodyChange::Body::real, 1, now));
    c.Begin({body[0] - CoopSnap::kBodyRealM - 1.0f, 0, 0}, 0.0f, now);
    CHECK(c.StepReal(body, now)[0] == body[0]);
    CHECK_FALSE(c.Easing(1));
    // Hidden, carried, their cutscene: no change is seen after it.
    c.Shows(BodyChange::Body::none, 0, now);
    CHECK_FALSE(c.Shows(BodyChange::Body::stand_in, 2, now + 16));
    // Not drawn for a while: at once.
    CHECK_FALSE(c.Shows(BodyChange::Body::real, 1, now + 16 + CoopSnap::kBodySeenMs + 1));
}
