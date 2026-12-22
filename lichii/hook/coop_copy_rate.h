// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// same-feints: the speed an enemy copy's animation runs at is its owner's, in a randomizer seed.
//
// A seed with Enhanced Enemies lets an enemy fake a swing now and then: the attack's animation is held, or rocked back
// and forth, for up to a second, by the slot's rate (AS slot +0xd4: 0, or -0.5 and +0.5 in turn). Each game rolls that
// by itself, so a copy faked when its owner did not, and the owner's fake never reached the copies: a rate of 0 or
// less was read as 1, and a copy already in the animation was never given a rate at all.
//
// The rate is written by AI nodes, every frame they run, so a write at the frame's start is lost. It is used in one
// place: the controller's advance of its slots (main+0x37b7250, Hookshot wrap 0, patch 0104 / patches-v4 0099,
// hos_coop_slot_advance.h). For a gated copy that shows its owner's animation the module puts the owner's rate in slot 0
// for the length of that call and the slot's own value back after it. So the copy's own fake is not seen, its AI
// reads and saves only values of its own, and nothing is left behind when the copy is made ours.
//
// Only in a seed (On): without one every enemy runs as before. Bosses' other slots are as before too (a fake is slot 0's).
//
// Threads: one writer, the Mover at its frame start (Update). Readers: any game thread, loads only; with no copy, one.

#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "coop_shop_sale.h"

namespace CoopCopyRate {

inline constexpr float kMaxRate = 10.0f;    // (a fake's is 0.5 at most, a fast attack's 2 or 3)
inline constexpr float kSameRate = 0.01f;

// An owner's rate that a copy may run at: 0 and below too.
inline bool Usable(float rate) { return std::isfinite(rate) && std::fabs(rate) <= kMaxRate; }
inline bool Moved(float a, float b) { return !(std::fabs(a - b) <= kSameRate); }

// What the owner showed at a time (our clock): its frame there and the rate it ran on at.
struct Shown {
    float frame = 0.0f;
    float rate = 1.0f;
    std::int64_t age_us = 0;  // since that sample (below 0: it is newer than the time shown)
    // The owner's rate changed around this time, or is 0 or below: `frame` runs on at `rate`, not at the speed the last
    // two samples' frames show.
    bool by_rate = false;
};

// `samples`: an owner's, oldest first (Sync::Received). The newest one at or before `shown_us` that is of the same play
// as the last; none: the last has no usable rate. A fake begins and ends when its pose is shown, not when it arrives.
template <class Samples>
std::optional<Shown> At(const Samples& samples, std::uint64_t shown_us, std::int64_t run_on_us) {
    if (samples.empty() || !samples.back().animation || !Usable(samples.back().animation->rate)) {
        return std::nullopt;
    }
    const auto same_play = [](const auto& a, const auto& b) {
        return a.animation && a.animation->name == b.animation->name && Usable(a.animation->rate) &&
               (a.anim_plays.empty() || b.anim_plays.empty() || a.anim_plays[0] == b.anim_plays[0]);
    };
    const std::size_t last = samples.size() - 1;
    std::size_t i = last;
    while (i > 0 && samples[i].time > shown_us && same_play(samples[i - 1], samples[i])) {
        --i;
    }
    const auto& s = samples[i];
    Shown out{s.animation->frame, s.animation->rate, static_cast<std::int64_t>(shown_us - s.time)};
    if (i == last && out.age_us > run_on_us) {
        out.age_us = run_on_us;  // (between two samples it is known how long it ran)
    }
    const float newest = samples[last].animation->rate;
    out.by_rate = out.rate <= 0.0f || Moved(out.rate, newest) ||
                  (last > 0 && same_play(samples[last - 1], samples[last]) &&
                   Moved(samples[last - 1].animation->rate, newest));
    return out;
}

struct Entry {
    std::uint64_t controller = 0;  // the copy's AS controller (the advance's x0)
    float rate = 1.0f;             // its owner's rate now
};

class Table {
public:
    static constexpr std::size_t kSlots = 128;  // (as the copy gate's)

    // Writer: this frame's copies; any other goes.
    void Update(const std::vector<Entry>& entries) {
        std::size_t n = 0;
        for (const Entry& e : entries) {
            if (n == kSlots) {
                break;
            }
            if (e.controller == 0 || !Usable(e.rate)) {
                continue;
            }
            if (controller_[n].load(std::memory_order_relaxed) != e.controller) {
                controller_[n].store(0, std::memory_order_release);
            }
            rate_[n].store(e.rate, std::memory_order_release);
            controller_[n].store(e.controller, std::memory_order_release);
            ++n;
        }
        count_.store(n, std::memory_order_release);
    }
    // Any thread: a new scene.
    void Clear() { count_.store(0, std::memory_order_release); }

    // Any game thread: the owner's rate for this controller's copy.
    std::optional<float> RateOf(std::uint64_t controller) const {
        const std::size_t n = count_.load(std::memory_order_acquire);
        for (std::size_t i = 0; i < n; ++i) {
            if (controller_[i].load(std::memory_order_acquire) == controller) {
                return rate_[i].load(std::memory_order_acquire);
            }
        }
        return std::nullopt;
    }
    std::size_t Count() const { return count_.load(std::memory_order_acquire); }

    // `wrapped`: this game carries the advance's wrap.
    void SetWrapped(bool wrapped) { wrapped_.store(wrapped, std::memory_order_relaxed); }
    bool On() const { return wrapped_.load(std::memory_order_relaxed) && CoopShopSale::PlaysSeed(); }

private:
    std::array<std::atomic<std::uint64_t>, kSlots> controller_{};
    std::array<std::atomic<float>, kSlots> rate_{};
    std::atomic<std::size_t> count_{0};
    std::atomic<bool> wrapped_{false};
};

inline Table& TheTable() {
    static Table table;
    return table;
}

// One thread's slot that holds an owner's rate during its advance. The call's own stack pointer pairs its two phases.
class Lent {
public:
    // Before the advance; false: an outer advance of this thread still holds one (left alone, no write).
    bool Begin(std::uint64_t sp, std::uint64_t at, float own, float lent) {
        if (at_ != 0 && sp < sp_) {
            return false;
        }
        sp_ = sp;
        at_ = at;
        own_ = own;
        lent_ = lent;
        return true;
    }
    struct Back {
        std::uint64_t at = 0;
        float own = 0.0f;
        float lent = 0.0f;
        // Put back only over our own value: a play started inside the advance wrote its own.
        bool Over(float now) const { return std::bit_cast<std::uint32_t>(now) == std::bit_cast<std::uint32_t>(lent); }
    };
    // After it: what to put back; none when this call lent nothing.
    std::optional<Back> End(std::uint64_t sp) {
        if (at_ == 0 || sp != sp_) {
            return std::nullopt;
        }
        const Back back{at_, own_, lent_};
        at_ = 0;
        return back;
    }

private:
    std::uint64_t sp_ = 0;
    std::uint64_t at_ = 0;
    float own_ = 0.0f;
    float lent_ = 0.0f;
};

}  // namespace CoopCopyRate
