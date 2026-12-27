// design-sync-smoothness-0152 P0: the "coop: smooth:" counters (lichii/hook/coop_smooth_stats.h).

#include <doctest/doctest.h>

#include <string>

#include "coop_smooth_stats.h"

using CoopSmoothStats::Counts;
using CoopSmoothStats::First;
using CoopSmoothStats::Stats;

TEST_CASE("smooth stats: a copy moving at its speed is no jump, a hop past speed x time is, a carried one never") {
    Stats s;
    const coop::protocol::Vec3 v{3.0f, 0.0f, 0.0f};  // 3 m/s: 0.05 m a 16.667 ms frame
    s.Draw(1, {0.0f, 0.0f, 0.0f}, v, false, false, false, 1'000'000);
    s.Draw(1, {0.05f, 0.0f, 0.0f}, v, false, false, false, 1'016'667);
    s.Draw(1, {0.10f, 0.0f, 0.0f}, v, true, true, false, 1'033'333);  // run on, starved
    Counts c = s.Take();
    CHECK(c.draws == 3);
    CHECK(c.run_on == 1);
    CHECK(c.starved == 1);
    CHECK(c.jumps == 0);
    s.Draw(1, {0.60f, 0.0f, 0.0f}, v, false, false, false, 1'050'000);  // 0.5 m in a frame: a hop
    s.Draw(1, {0.60f, 0.0f, 2.0f}, std::nullopt, false, false, true, 1'066'667);  // carried: not judged
    s.Draw(1, {9.0f, 0.0f, 9.0f}, std::nullopt, false, false, false, 2'000'000);  // a second away: not judged
    c = s.Take();
    CHECK(c.jumps == 1);
    CHECK(c.jump_max_m == doctest::Approx(0.5f).epsilon(0.01));
}

TEST_CASE("smooth stats: first samples over 10 s are counted apart, the line reads every counter") {
    Stats s;
    s.FirstSample(120'000, First::cleared);
    s.FirstSample(380'000, First::boss);
    s.FirstSample(CoopSmoothStats::kFirstMaxUs + 1, First::other);
    s.BodyStep(2, 1.25f, 5000);
    s.Carried(2, true, 6000);
    s.BodyStep(2, 1.5f, 6016);  // the pick-up
    s.BodyStep(3, 0.9f, 6016);  // another player's own
    s.Carried(2, false, 9000);
    s.BodyStep(2, 1.5f, 9100);  // the let-go
    s.BodyStep(2, 0.8f, 9000 + CoopSmoothStats::kCarryEdgeMs + 1);
    s.BodyInTime();
    s.BodyInTime();
    s.BodyChange(0.1f, std::nullopt, false);
    s.BodyChange(0.5f, 1.0f, false);
    s.BodyChange(2.0f, 3.0f, true);
    s.Limbs(5, 3);
    s.LimbsPutBack(4);
    s.PlatformWrite(0.12f, false);
    s.PlatformWrite(0.4f, false);
    s.PlatformWrite(0.2f, true);
    s.Blend(1.5f);
    s.Draw(7, {0.0f, 0.0f, 0.0f}, std::nullopt, true, false, false, 5);
    coop::net::ClockMoves clock;
    clock.moves = 3;
    clock.max_move_us = 41'000;
    clock.held_us = 52'000;
    const std::string line = CoopSmoothStats::Line(s.Take(), clock, 30'000);
    CHECK(line ==
          "30 s: clock moved 3 (max 41 ms, held 52 ms); copies draws 1: run-on 100.0 %, starved 0.0 %, blends 1 "
          "(max 1.50 m), jumps 0 (max 0.00 m); first sample after seen 2 avg 250 max 380 ms (over 10 s 1); "
          "platforms writes 2, glided 1 frames (max drift 0.400 s); first sample by cause not sampled 0 avg 0 max 0 ms, "
          "cleared 1 avg 120 max 120 ms, boss 1 avg 380 max 380 ms, other 0 avg 0 max 0 ms; Navi jumps 0 (held 0, "
          "moved 0, body 0, switched 0; max 0.00 m); body steps 3 (max 1.25 m; carry 2, in time 2); body "
          "changes 2 (step avg 0.30 max 0.50 m, over 0.25 m 1; turn avg 57 max 57 deg; in a carry 1); limb jumps 8 "
          "(not in pose 5, late 3), put back 4 frames");
    CHECK(s.Take().draws == 0);
}

TEST_CASE("smooth stats: another player's Navi jumps are counted by cause (design-sync-all-0152 S0)") {
    using V = coop::protocol::Vec3;
    Stats s;
    std::uint64_t now = 1000;
    s.Navi(2, {0, 0, 0}, V{0, 0, 0}, false, now);
    s.Navi(2, {0.3f, 0, 0}, V{0.3f, 0, 0}, true, now += 16);  // an ordinary step
    s.Navi(2, {2.3f, 0, 0}, V{2.3f, 0, 0}, false, now += 16);  // held past her newest sample until now
    s.Navi(2, {4.3f, 0, 0}, V{4.3f, 0, 0}, false, now += 16);  // between two samples: her own dart
    s.Navi(2, {6.3f, 0, 0}, V{4.3f, 0, 0}, false, now += 16);  // her player's body moved
    s.Navi(2, {8.3f, 0, 0}, std::nullopt, false, now += 16);   // a call: placed another way
    s.Navi(2, {8.3f, 0, 1.4f}, std::nullopt, false, now += 100);  // 1.4 m in 100 ms: within the frame's time
    s.Navi(3, {50, 0, 0}, std::nullopt, false, now);           // another player's: no step
    s.NaviHidden(2);
    s.Navi(2, {0, 0, 0}, V{0, 0, 0}, false, now += 16);         // out again: no step
    s.Navi(2, {40, 0, 0}, V{40, 0, 0}, false, now += 16);       // a warp
    s.Navi(2, {45, 0, 0}, V{45, 0, 0}, false, now += 2000);     // away for 2 s
    const Counts c = s.Take();
    CHECK(c.navi_held == 1);
    CHECK(c.navi_moved == 1);
    CHECK(c.navi_body == 1);
    CHECK(c.navi_switched == 1);
    CHECK(c.navi_max_m == doctest::Approx(2.0f));
}
