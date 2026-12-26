// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// design-sync-smoothness-0152 P0: one "coop: smooth:" line beside each "coop: net: 30 s" line while joined
// (coop_hook.cpp LogNetLine), so every later smoothness phase cites a before and an after from a real game log:
//   coop: smooth: 30 s: clock moved N (max M ms, held H ms); copies draws D: run-on R %, starved S %,
//   blends B (max X m), jumps J (max Y m); first sample after seen N avg A max M ms (over 10 s L);
//   platforms writes W, glided G frames (max drift Z s)
// clock: the shared clock estimate (coop/net/clock_watch.hpp, design C1).
// copies: every copy place the enemy sharing draws (CoopObjects Place, all PoseWrites): run-on = drawn past its
//   newest sample (PoseWrite::past_newest), starved = that while it moves (PoseWrite::starved) (C3); blends = a
//   target jump taken up by an offset (P3, coop/presence/blend.hpp JumpBlend); jumps = a place drawn further from
//   the one drawn the frame before than its own speed x the frame time + kJumpSlackM (a hop or a snap: C3, C4).
// first sample: from our game first seeing a shared object (Sync::Tick makes its record) to its owner's first sample
//   (Sync::Apply), copies only, never one that was ours before (C6); over kFirstMaxUs it was asleep or nobody's
//   first: counted apart, not in avg/max.
// platforms: shared-clock words written in one go to follow the clock (a step to the eye), frames one was nudged
//   toward it instead (Write::glide, P4), and the largest drift either was fixing (C5).
// design-sync-all-0152 S0, the same line's tail: the pops and jumps by their cause.
//   first sample by cause: boss = a boss or its part (the server replays none); cleared = a sample had come, and the
//     news of its first owner threw it away; not sampled = made only after our game saw it, nothing older reached us;
//     other = made before that and still late. Until S0 a cleared one was not counted at all.
//   Navi jumps: another player's Navi placed further from the frame before than CoopSnap::AllowedM: held = she stood
//     past her newest sample until the next came; moved = her own move between two samples; body = her player's place
//     or turn moved her; switched = placed another way (a call, a lock, held, no sample).
//   body steps: a puppet's drawn step past AllowedM (CoopSnap::Meter); carry = of a player carried now or within
//     kCarryEdgeMs (a pick-up, a let-go), counted apart; in time = over kSnapM, but within it.
//   body changes (coop_body_change.h): another body of a player's drawn from one frame to the next, how far it stood
//     from the old one beyond their own walk and the biggest turn of a bone; those in a carry are only counted.
//   limb jumps (CoopPose::Evenness): not in pose = the sender left the bone out of the last pose; late = no newer pose
//     had come. put back = frames the game drew a puppet's skeleton without our
//     pose, in a second where it drew others with it (a puppet going out of view in that second counts too).
// Counters only: nothing is sent and nothing in play changes. Solo: nothing is drawn or written, and no line is
// written (not joined). Pure but for the one instance: tested in tests/lichii/smooth_stats_test.cpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include "coop/net/clock_watch.hpp"
#include "coop/protocol/messages.hpp"
#include "coop_snap.h"

namespace CoopSmoothStats {

// As P3's own slack (blend.hpp kJumpSlackM): a step this much over speed x time is a jump.
inline constexpr float kJumpSlackM = 0.05f;
// Two draws of one copy further apart than this are not two frames (it was away): no jump is judged.
inline constexpr std::uint64_t kNextFrameUs = 100'000;
inline constexpr std::uint64_t kFirstMaxUs = 10'000'000;
inline constexpr std::size_t kMaxTracked = 1024;  // copies remembered for the jump check (cleared past it)

// Two frames of one Navi further apart than this are not two frames (she was away): no jump is judged.
inline constexpr std::uint64_t kNaviGapMs = 1000;

// A body step this soon after a carry began or ended is the carry's.
inline constexpr std::uint64_t kCarryEdgeMs = 500;
// A change of body that steps further than this beyond their own walk is seen (S8's number).
inline constexpr float kChangeSeenM = 0.25f;

// Why a copy waited for its first sample.
enum class First : std::uint8_t { not_sampled, cleared, boss, other };
inline constexpr std::size_t kFirstCauses = 4;
struct Waits {
    std::uint64_t n = 0;
    std::uint64_t sum_us = 0;
    std::uint64_t max_us = 0;
};

struct Counts {
    std::uint64_t draws = 0;
    std::uint64_t run_on = 0;
    std::uint64_t starved = 0;
    std::uint64_t blends = 0;
    float blend_max_m = 0.0f;
    std::uint64_t jumps = 0;
    float jump_max_m = 0.0f;
    std::uint64_t firsts = 0;
    std::uint64_t first_sum_us = 0;
    std::uint64_t first_max_us = 0;
    std::uint64_t firsts_late = 0;  // over kFirstMaxUs
    std::array<Waits, kFirstCauses> first_by{};  // by First; together firsts
    std::uint64_t navi_held = 0;
    std::uint64_t navi_moved = 0;
    std::uint64_t navi_body = 0;
    std::uint64_t navi_switched = 0;
    float navi_max_m = 0.0f;
    std::uint64_t body_steps = 0;
    float body_step_max_m = 0.0f;
    std::uint64_t body_carry_steps = 0;
    std::uint64_t body_in_time = 0;
    std::uint64_t changes = 0;  // not in a carry
    std::uint64_t changes_seen = 0;  // over kChangeSeenM
    double change_sum_m = 0.0;
    float change_max_m = 0.0f;
    std::uint64_t change_turns = 0;  // with bones read on both
    double change_turn_sum = 0.0;  // radians
    float change_turn_max = 0.0f;
    std::uint64_t changes_carried = 0;
    std::uint64_t limbs_not_in_pose = 0;
    std::uint64_t limbs_late = 0;
    std::uint64_t limbs_put_back = 0;  // frames
    std::uint64_t platform_writes = 0;
    std::uint64_t platform_glides = 0;
    float platform_drift_max_s = 0.0f;
};

class Stats {
public:
    // One copy place drawn at `now_us` (server time). `still`: held still on purpose (carried): no jump judged.
    void Draw(std::uint64_t address, const coop::protocol::Vec3& position,
              const std::optional<coop::protocol::Vec3>& velocity, bool run_on, bool starved, bool still,
              std::uint64_t now_us) {
        std::lock_guard lock(mutex_);
        ++counts_.draws;
        counts_.run_on += run_on ? 1 : 0;
        counts_.starved += starved ? 1 : 0;
        const float speed = Speed(velocity);
        if (last_.size() >= kMaxTracked && !last_.contains(address)) {
            last_.clear();
        }
        Last& l = last_[address];
        if (l.seen && !still && now_us > l.time_us && now_us - l.time_us <= kNextFrameUs) {
            float d2 = 0.0f;
            for (std::size_t i = 0; i < 3; ++i) {
                const float d = position[i] - l.position[i];
                d2 += d * d;
            }
            const float step = std::sqrt(d2);
            const float allowed =
                std::max(speed, l.speed) * (static_cast<float>(now_us - l.time_us) / 1e6f) + kJumpSlackM;
            if (std::isfinite(step) && step > allowed) {
                ++counts_.jumps;
                counts_.jump_max_m = std::max(counts_.jump_max_m, step);
            }
        }
        l = Last{true, position, speed, now_us};
    }
    // A target jump taken up by an offset (design P3), of `m` metres.
    void Blend(float m) {
        std::lock_guard lock(mutex_);
        ++counts_.blends;
        if (std::isfinite(m)) counts_.blend_max_m = std::max(counts_.blend_max_m, m);
    }
    // A copy's first owner sample `waited_us` after our game first saw it, and why it had to wait.
    void FirstSample(std::uint64_t waited_us, First why) {
        std::lock_guard lock(mutex_);
        if (waited_us > kFirstMaxUs) {
            ++counts_.firsts_late;
            return;
        }
        ++counts_.firsts;
        counts_.first_sum_us += waited_us;
        counts_.first_max_us = std::max(counts_.first_max_us, waited_us);
        Waits& w = counts_.first_by[static_cast<std::size_t>(why)];
        ++w.n;
        w.sum_us += waited_us;
        w.max_us = std::max(w.max_us, waited_us);
    }
    // Player `number`'s Navi placed at `at` this frame. `offset`: from her player's body, in its frame, when her sample
    // places her (unset: a call, a lock, held, no sample). `past_newest`: shown later than her newest sample.
    void Navi(std::uint8_t number, const coop::protocol::Vec3& at, const std::optional<coop::protocol::Vec3>& offset,
              bool past_newest, std::uint64_t now_ms) {
        std::lock_guard lock(mutex_);
        const auto it = navis_.find(number);
        if (it != navis_.end() && now_ms > it->second.ms && now_ms - it->second.ms <= kNaviGapMs) {
            const LastNavi& was = it->second;
            const float step = CoopSnap::Distance(at, was.at);
            if (std::isfinite(step) && step > CoopSnap::AllowedM(now_ms - was.ms) && step < CoopSnap::kWarpM) {
                counts_.navi_max_m = std::max(counts_.navi_max_m, step);
                if (offset.has_value() != was.offset.has_value()) {
                    ++counts_.navi_switched;
                } else if (!offset || CoopSnap::Distance(*offset, *was.offset) <= step / 2.0f) {
                    ++counts_.navi_body;
                } else {
                    ++(was.past_newest ? counts_.navi_held : counts_.navi_moved);
                }
            }
        }
        navis_[number] = LastNavi{at, offset, past_newest, now_ms};
    }
    // Not drawn this frame: her next place is no step.
    void NaviHidden(std::uint8_t number) {
        std::lock_guard lock(mutex_);
        navis_.erase(number);
    }
    // A puppet's drawn step past its frame's allowance, and one over kSnapM within it (CoopSnap::Meter).
    void BodyStep(std::uint8_t number, float m, std::uint64_t now_ms) {
        std::lock_guard lock(mutex_);
        if (const auto it = carries_.find(number);
            it != carries_.end() && (it->second.on || (it->second.edge_ms != 0 && now_ms >= it->second.edge_ms &&
                                                       now_ms - it->second.edge_ms <= kCarryEdgeMs))) {
            ++counts_.body_carry_steps;
            return;
        }
        ++counts_.body_steps;
        if (std::isfinite(m)) counts_.body_step_max_m = std::max(counts_.body_step_max_m, m);
    }
    void BodyInTime() {
        std::lock_guard lock(mutex_);
        ++counts_.body_in_time;
    }
    // Whether player `number` is carried now (by anyone); told before BodyStep and once a frame.
    void Carried(std::uint8_t number, bool on, std::uint64_t now_ms) {
        std::lock_guard lock(mutex_);
        Carry& c = carries_[number];
        if (c.on != on) c.edge_ms = now_ms;
        c.on = on;
    }
    // Player's shown body changed: `m` beyond their own walk, `turn` the biggest turn of a bone (radians).
    void BodyChange(float m, std::optional<float> turn, bool carried) {
        std::lock_guard lock(mutex_);
        if (carried) {
            ++counts_.changes_carried;
            return;
        }
        ++counts_.changes;
        counts_.changes_seen += m > kChangeSeenM ? 1 : 0;
        counts_.change_sum_m += static_cast<double>(m);
        counts_.change_max_m = std::max(counts_.change_max_m, m);
        if (turn) {
            ++counts_.change_turns;
            counts_.change_turn_sum += static_cast<double>(*turn);
            counts_.change_turn_max = std::max(counts_.change_turn_max, *turn);
        }
    }
    // Limb jumps of a puppet's shown pose by cause (CoopPose::Evenness), and frames the game drew it without ours.
    void Limbs(std::uint64_t not_in_pose, std::uint64_t late) {
        std::lock_guard lock(mutex_);
        counts_.limbs_not_in_pose += not_in_pose;
        counts_.limbs_late += late;
    }
    void LimbsPutBack(std::uint64_t frames) {
        std::lock_guard lock(mutex_);
        counts_.limbs_put_back += frames;
    }
    // A shared-clock word written to follow the clock, `drift_s` seconds off: in one go, or one frame's nudge (glide).
    void PlatformWrite(float drift_s, bool glide) {
        std::lock_guard lock(mutex_);
        ++(glide ? counts_.platform_glides : counts_.platform_writes);
        if (std::isfinite(drift_s)) counts_.platform_drift_max_s = std::max(counts_.platform_drift_max_s, drift_s);
    }
    // What came since the last Take, and clears it (the copies' last places stay for the next jump check).
    Counts Take() {
        std::lock_guard lock(mutex_);
        const Counts out = counts_;
        counts_ = {};
        return out;
    }
    void Forget() {
        std::lock_guard lock(mutex_);
        counts_ = {};
        last_.clear();
        navis_.clear();
        carries_.clear();
    }

private:
    struct Carry {
        bool on = false;
        std::uint64_t edge_ms = 0;  // when it last began or ended
    };
    struct LastNavi {
        coop::protocol::Vec3 at{};
        std::optional<coop::protocol::Vec3> offset{};
        bool past_newest = false;
        std::uint64_t ms = 0;
    };
    struct Last {
        bool seen = false;
        coop::protocol::Vec3 position{};
        float speed = 0.0f;
        std::uint64_t time_us = 0;
    };
    static float Speed(const std::optional<coop::protocol::Vec3>& v) {
        if (!v) return 0.0f;
        const float s = std::sqrt((*v)[0] * (*v)[0] + (*v)[1] * (*v)[1] + (*v)[2] * (*v)[2]);
        return std::isfinite(s) ? s : 0.0f;
    }
    std::mutex mutex_;
    Counts counts_;
    std::unordered_map<std::uint64_t, Last> last_;
    std::unordered_map<std::uint8_t, LastNavi> navis_;
    std::unordered_map<std::uint8_t, Carry> carries_;
};

inline Stats& Instance() {
    static Stats stats;
    return stats;
}

// design-sync-all-0152 S0: the line's tail, by cause.
inline std::string CauseText(const Counts& c) {
    constexpr std::array<const char*, kFirstCauses> kNames{"not sampled", "cleared", "boss", "other"};
    const auto n = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    constexpr double kDeg = 57.29578;
    std::string out = "; first sample by cause";
    char text[512];
    for (std::size_t i = 0; i < kFirstCauses; ++i) {
        const Waits& w = c.first_by[i];
        std::snprintf(text, sizeof text, "%s %s %llu avg %llu max %llu ms", i == 0 ? "" : ",", kNames[i], n(w.n),
                      n(w.n != 0 ? w.sum_us / w.n / 1000 : 0), n(w.max_us / 1000));
        out += text;
    }
    std::snprintf(text, sizeof text,
                  "; Navi jumps %llu (held %llu, moved %llu, body %llu, switched %llu; max %.2f m); body steps %llu "
                  "(max %.2f m; carry %llu, in time %llu); body changes %llu (step avg %.2f max %.2f m, over %.2f m %llu; "
                  "turn avg %.0f max %.0f deg; in a carry %llu); limb jumps %llu (not in pose %llu, late %llu), put back "
                  "%llu frames",
                  n(c.navi_held + c.navi_moved + c.navi_body + c.navi_switched), n(c.navi_held), n(c.navi_moved),
                  n(c.navi_body), n(c.navi_switched), static_cast<double>(c.navi_max_m), n(c.body_steps),
                  static_cast<double>(c.body_step_max_m), n(c.body_carry_steps), n(c.body_in_time), n(c.changes),
                  c.changes != 0 ? c.change_sum_m / static_cast<double>(c.changes) : 0.0,
                  static_cast<double>(c.change_max_m), static_cast<double>(kChangeSeenM), n(c.changes_seen),
                  c.change_turns != 0 ? c.change_turn_sum / static_cast<double>(c.change_turns) * kDeg : 0.0,
                  static_cast<double>(c.change_turn_max) * kDeg, n(c.changes_carried),
                  n(c.limbs_not_in_pose + c.limbs_late), n(c.limbs_not_in_pose), n(c.limbs_late),
                  n(c.limbs_put_back));
    return out + text;
}

// The line after "coop: smooth: " for `ms` of play.
inline std::string Line(const Counts& c, const coop::net::ClockMoves& clock, std::uint64_t ms) {
    const auto pct = [&c](std::uint64_t n) {
        return c.draws != 0 ? 100.0 * static_cast<double>(n) / static_cast<double>(c.draws) : 0.0;
    };
    char text[512];
    std::snprintf(text, sizeof text,
                  "%llu s: clock moved %u (max %llu ms, held %llu ms); copies draws %llu: run-on %.1f %%, starved "
                  "%.1f %%, blends %llu (max %.2f m), jumps %llu (max %.2f m); first sample after seen %llu avg %llu "
                  "max %llu ms (over 10 s %llu); platforms writes %llu, glided %llu frames (max drift %.3f s)",
                  static_cast<unsigned long long>(ms / 1000), clock.moves,
                  static_cast<unsigned long long>(clock.max_move_us / 1000),
                  static_cast<unsigned long long>(clock.held_us / 1000), static_cast<unsigned long long>(c.draws),
                  pct(c.run_on), pct(c.starved), static_cast<unsigned long long>(c.blends),
                  static_cast<double>(c.blend_max_m), static_cast<unsigned long long>(c.jumps),
                  static_cast<double>(c.jump_max_m), static_cast<unsigned long long>(c.firsts),
                  static_cast<unsigned long long>(c.firsts != 0 ? c.first_sum_us / c.firsts / 1000 : 0),
                  static_cast<unsigned long long>(c.first_max_us / 1000),
                  static_cast<unsigned long long>(c.firsts_late), static_cast<unsigned long long>(c.platform_writes),
                  static_cast<unsigned long long>(c.platform_glides),
                  static_cast<double>(c.platform_drift_max_s));
    return text + CauseText(c);
}

}  // namespace CoopSmoothStats
