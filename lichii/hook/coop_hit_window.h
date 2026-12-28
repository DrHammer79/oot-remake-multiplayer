// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// design-boss-copies-0152 P7: our own hit on a copy of another player's boss or enemy shows one reaction, at once.
//
// Before: the copy's own AI asks its hit reaction (InterruptSmallHit / InterruptMediumHit) in the frame of our hit, and
// that ask was skipped (coop_boss_native.h: a copy runs its owner's moves only). What we saw was the owner's reaction,
// after our DAMAGE got there and its sample came back: about a quarter of a second late, more on a slower line.
// Now, for kWindowUs from our hit (CoopBossNative::Table::NoteOurHit):
// - that one ask runs, and nothing else of its AI. Its plays pass the play gate, and its owner's animation, bones and
//   hurt look wait (Playing).
// - the owner's reaction to the same hit is left out. Matched without a word from the owner: our DAMAGE leaves
//   kDamageSumUs after our hit, so an owner's state stamped before kAnswerSoonestUs after it answers another hit. That
//   one is played, and ours gives way.
// - its place is its own up to kRecoilM from its owner's, then eased back (Recoil).
// None without a hit of ours, so nothing runs solo or for a boss of ours. LICHII_COOP_BOSS_HIT_WINDOW=0: as before.
// Tested in tests/lichii/hit_window_test.cpp and boss_native_test.cpp.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coop_rejoin_ease.h"

namespace CoopHitWindow {

using Vec3 = CoopRejoinEase::Vec3;
using Quat = CoopRejoinEase::Quat;

// Start values, not measured in a game (design "Changes 2").
inline constexpr std::uint64_t kWindowUs = 750'000;       // from our hit; longer on a slow line (Sync::AnswerHoldUs)
inline constexpr std::uint64_t kAnswerSoonestUs = 70'000;  // kDamageSumUs less what two games' clocks may differ
inline constexpr std::uint64_t kBonesBackUs = 200'000;    // the owner's bones come back over this
inline constexpr std::uint64_t kStepsASecond = 60;
// Both games still in the same reaction when the window ends: ours is let finish, at most this much longer.
inline constexpr std::uint64_t kFinishSteps = 45;
inline constexpr std::uint64_t kAskedSteps = 6;  // its AI asks a running reaction on every frame: no ask this long, over
inline constexpr std::size_t kMaxHits = 8;       // hits of one window
inline constexpr float kRecoilM = 0.5f;
inline constexpr double kBackMs = 800.0;     // the way back from kRecoilM; a shorter one takes less
inline constexpr double kBackLeastMs = 200.0;

constexpr std::uint64_t Steps(std::uint64_t us) { return us * kStepsASecond / 1'000'000; }

// The copies that play their own reaction now. Written by the boss table, read at every slot play by any thread: one
// load while there is none.
class Playing {
public:
    static constexpr std::size_t kMax = 32;
    bool Has(std::uint64_t actor) const {
        if (count_.load(std::memory_order_acquire) == 0 || actor == 0) {
            return false;
        }
        return std::any_of(actors_.begin(), actors_.end(),
                           [actor](const auto& a) { return a.load(std::memory_order_acquire) == actor; });
    }
    // (one writer at a time: the boss table's lock) False: no room.
    bool Add(std::uint64_t actor) {
        if (actor == 0 || Has(actor)) {
            return actor != 0;
        }
        for (auto& a : actors_) {
            if (a.load(std::memory_order_relaxed) == 0) {
                a.store(actor, std::memory_order_release);
                count_.fetch_add(1, std::memory_order_acq_rel);
                return true;
            }
        }
        return false;
    }
    void Remove(std::uint64_t actor) {
        for (auto& a : actors_) {
            if (actor != 0 && a.load(std::memory_order_relaxed) == actor) {
                a.store(0, std::memory_order_release);
                count_.fetch_sub(1, std::memory_order_acq_rel);
            }
        }
    }
    // Every other one goes (its entry is gone: another scene, the session's end).
    void Keep(const std::vector<std::uint64_t>& actors) {
        for (auto& a : actors_) {
            const std::uint64_t v = a.load(std::memory_order_relaxed);
            if (v != 0 && std::find(actors.begin(), actors.end(), v) == actors.end()) {
                Remove(v);
            }
        }
    }

private:
    std::array<std::atomic<std::uint64_t>, kMax> actors_{};
    std::atomic<std::size_t> count_{0};
};
inline Playing& ThePlaying() {
    static Playing playing;
    return playing;
}

// Where a copy goes that plays its own reaction, and after it. Present thread.
class Recoil {
public:
    struct Put {
        bool leave = false;            // not put at all: its own game moves it
        Vec3 position{};
        std::optional<Quat> rotation{};  // unset: as its owner's
    };
    // Nothing back: put it at its owner's place, as without a hit.
    std::optional<Put> Step(std::uint64_t actor, bool reacting, const Vec3& target,
                            const std::optional<Quat>& target_rotation, const std::optional<Vec3>& actual,
                            const std::optional<Quat>& actual_rotation, double now_ms) {
        auto it = states_.find(actor);
        if (!Finite(target)) {
            return std::nullopt;
        }
        if (reacting) {
            if (!actual || !Finite(*actual)) {
                return std::nullopt;
            }
            const Vec3 off{(*actual)[0] - target[0], (*actual)[1] - target[1], (*actual)[2] - target[2]};
            const float gap = Length(off);
            if (it == states_.end()) {
                it = states_.emplace(actor, State{}).first;
                it->second.most = std::max(kRecoilM, gap);  // (still on its way back from something else: no jump)
            }
            State& s = it->second;
            s.seen = true;
            s.back_ms = -1.0;
            s.rotation = actual_rotation;
            const float keep = gap > s.most ? s.most / gap : 1.0f;
            s.off = {off[0] * keep, off[1] * keep, off[2] * keep};
            Put p;
            p.leave = keep >= 1.0f;
            p.position = {target[0] + s.off[0], target[1] + s.off[1], target[2] + s.off[2]};
            p.rotation = actual_rotation;
            return p;
        }
        if (it == states_.end()) {
            return std::nullopt;
        }
        State& s = it->second;
        s.seen = true;
        if (s.back_ms < 0.0) {
            s.back_ms = now_ms;
            s.span_ms = std::clamp(kBackMs * static_cast<double>(Length(s.off) / kRecoilM), kBackLeastMs, kBackMs);
        }
        const double f = (now_ms - s.back_ms) / s.span_ms;
        if (!(f < 1.0)) {
            states_.erase(it);
            return std::nullopt;
        }
        const float t = static_cast<float>(std::clamp(f, 0.0, 1.0));
        const float w = t * t * (3.0f - 2.0f * t);
        Put p;
        for (std::size_t i = 0; i < 3; ++i) {
            p.position[i] = target[i] + s.off[i] * (1.0f - w);
        }
        if (s.rotation && target_rotation) {
            p.rotation = CoopRejoinEase::RejoinEase::Nlerp(*s.rotation, *target_rotation, w);
        }
        return p;
    }
    // Once a frame, after its Step calls: a copy not asked about is forgotten.
    void EndFrame() {
        std::erase_if(states_, [](auto& kv) { return !std::exchange(kv.second.seen, false); });
    }

private:
    struct State {
        bool seen = false;
        float most = kRecoilM;
        Vec3 off{};
        std::optional<Quat> rotation{};
        double back_ms = -1.0;  // since when it goes back
        double span_ms = kBackMs;
    };
    static bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
    static float Length(const Vec3& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
    std::unordered_map<std::uint64_t, State> states_;
};

}  // namespace CoopHitWindow
