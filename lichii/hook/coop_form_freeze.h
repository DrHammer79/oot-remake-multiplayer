// SPDX-FileCopyrightText: Copyright 2026 OoT Remake Multiplayer contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains: an ice arrow freezes a Villain's enemy form for a short time (docs/heroes-villains.md, "Hurting
// whom"). The Villain's own game rules it, as it rules the hit's damage:
//   - Hit (present thread, each PvP hit that hurt our form): an ice arrow starts a freeze; any hit while frozen ends
//     it; after its end none starts for kNoFreezeMs.
//   - Held (any thread): our form gets no input. It compares the clock itself, so a freeze can never outlast kFreezeMs,
//     whatever else stopped running.
//   - Run (calc thread, every frame): the game's own Frozen condition on the form's actor (CoopStatus: its start and
//     heal requests), which stops the body and plays the enemy's own ice look and sound. The others see it through our
//     samples' status (PLAYER_SAMPLE component 13), as every condition of our shown body. A kind that does not take
//     Frozen gets the game's stun (CoopRogueItems::CondFor); one that takes neither is only held.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_cond_proofs.h"
#include "coop_puppet.h"  // CoopPuppet::Guest
#include "coop_rogue_items.h"  // CondFor
#include "coop_status.h"

namespace CoopFormFreeze {

inline constexpr std::uint64_t kFreezeMs = 2000;    // how long an ice arrow holds the form
inline constexpr std::uint64_t kNoFreezeMs = 5000;  // from a freeze's end: no new one
// The arrow's own damage lands a frame or more after its freeze starts: a life drop ends the freeze only after this.
inline constexpr std::uint64_t kOwnHitMs = 200;
inline constexpr int kAskFrames = 10;  // calc frames a start or heal request is asked again while the game has not taken it
inline constexpr float kFramesPerMs = 0.06f;  // the condition timers count 60 a second

enum class HitResult : std::uint8_t {
    none,     // no freeze on, not ice: nothing to do
    started,  // frozen from now
    refused,  // ice, but the last freeze ended less than kNoFreezeMs ago
    ended,    // a hit while frozen: free
};

class FormFreeze {
public:
    // A hit that took life from our form `actor` and left it alive.
    HitResult Hit(bool ice, std::uint64_t actor, std::uint64_t now_ms) {
        std::lock_guard lock(mutex_);
        Expire(now_ms);
        if (until_ms_ != 0) {
            End(now_ms, "a hit");
            return HitResult::ended;
        }
        if (!ice || actor == 0) return HitResult::none;
        if (now_ms < free_ms_) return HitResult::refused;
        actor_ = actor;
        start_ms_ = now_ms;
        until_ms_ = now_ms + kFreezeMs;
        base_life_.reset();
        Publish();
        return HitResult::started;
    }

    // Our form is frozen: no input.
    bool Held(std::uint64_t now_ms) const noexcept {
        return now_ms < held_until_.load(std::memory_order_acquire);
    }

    struct Body {
        bool allowed = false;                // the mode is on
        std::uint64_t actor = 0;             // our form's actor now (0: no form)
        std::optional<std::int32_t> life;    // its life
        std::string_view kind;               // for the log
    };
    struct Out {
        std::vector<std::string> lines;
        bool flinch = false;  // this kind takes neither condition: its own flinch shows the hit
    };
    // `alive(actor)`: the actor still exists (a form that ended is not written to).
    template <typename Alive>
    Out Run(CoopPuppet::Guest& guest, const Body& body, Alive&& alive, std::uint64_t now_ms) {
        std::lock_guard lock(mutex_);
        Out out;
        if (until_ms_ != 0) {
            if (!body.allowed) {
                End(now_ms, "the mode is off");
            } else if (body.actor != actor_) {
                End(now_ms, "the form ended");
            } else if (body.life && *body.life <= 0) {
                End(now_ms, "the form died");
            } else if (body.life && now_ms >= start_ms_ + kOwnHitMs) {
                if (base_life_ && *body.life < *base_life_) {
                    End(now_ms, "a hit");
                } else {
                    base_life_ = body.life;
                }
            }
            Expire(now_ms);
        }
        // The condition we asked for goes with its freeze, also when the next one has started on another body.
        if (worn_ && (until_ms_ == 0 || worn_->start_ms != start_ms_)) Heal(guest, alive, out);
        if (!ended_.empty()) {
            out.lines.push_back("form freeze: over after " + std::to_string(ended_after_ms_) + " ms (" + ended_ + ")");
            ended_.clear();
        }
        if (until_ms_ == 0 || worn_ || !alive(actor_)) {
            if (until_ms_ != 0 && worn_ && worn_->type >= 0) Keep(guest, now_ms, out);
            return out;
        }
        const auto type = CoopRogueItems::CondFor(
            CoopCondProofs::kFrozen, [&](int t) { return CoopStatus::Takes(guest, actor_, t); });
        worn_ = Worn{actor_, start_ms_, type.value_or(-1)};
        const char* how = !type                                ? "takes neither Frozen nor the stun: held only"
                          : *type == CoopCondProofs::kFrozen ? "the game's own Frozen"
                                                              : "takes no Frozen: the game's stun";
        out.lines.push_back("form freeze: " + std::string(body.kind) + ": " + how);
        out.flinch = !type;
        if (type) Keep(guest, now_ms, out);
        return out;
    }

private:
    struct Worn {
        std::uint64_t actor = 0;
        std::uint64_t start_ms = 0;  // the freeze it belongs to
        int type = -1;               // the game's condition type (-1: none asked)
        int asks = 0;
        int heals = 0;
        bool timed = false;  // the game took the start and its timer has our length
    };

    void Publish() noexcept { held_until_.store(until_ms_, std::memory_order_release); }
    void Expire(std::uint64_t now_ms) {
        if (until_ms_ != 0 && now_ms >= until_ms_) End(until_ms_, "its time");
    }
    void End(std::uint64_t at_ms, const char* why) {
        // (Run's clock may be read just before a Hit on the other thread: never less than 0)
        ended_after_ms_ = at_ms > start_ms_ ? at_ms - start_ms_ : 0;
        ended_ = why;
        until_ms_ = 0;
        free_ms_ = at_ms + kNoFreezeMs;
        Publish();
    }
    // The start request until the game took it, then its timer once: the time our freeze has left.
    void Keep(CoopPuppet::Guest& guest, std::uint64_t now_ms, Out& out) {
        Worn& w = *worn_;
        if (w.timed) return;
        const auto c = CoopStatus::Read(guest, w.actor);
        if (!c) return;
        if ((c->active & (1u << w.type)) == 0) {
            if (w.asks < kAskFrames) {
                CoopStatus::RequestBit(guest, w.actor, CoopStatus::kStartRequest, w.type);
                if (++w.asks == kAskFrames) out.lines.push_back("form freeze: the game did not take the condition: held only");
            }
            return;
        }
        w.timed = true;
        if (auto t = CoopStatus::TimerOf(guest, c->component, w.type)) {
            t->second = static_cast<float>(until_ms_ - now_ms) * kFramesPerMs;
            t->total = std::max(t->total, t->second);
            guest.Write(c->component + CoopStatus::kTimers + 8 * static_cast<std::uint64_t>(w.type), &*t, sizeof *t);
        }
    }
    // The game's own heal request, asked until the condition is off.
    template <typename Alive>
    void Heal(CoopPuppet::Guest& guest, Alive&& alive, Out& out) {
        Worn& w = *worn_;
        if (w.type < 0 || !alive(w.actor)) {
            worn_.reset();
            return;
        }
        const auto c = CoopStatus::Read(guest, w.actor);
        const bool on = c && (c->active & (1u << w.type)) != 0;
        // (a start the game has not run yet is healed too: at least one ask, one frame before the off is believed)
        if (!c || (!on && w.heals > 0)) {
            worn_.reset();
            return;
        }
        if (w.heals++ >= kAskFrames) {
            out.lines.push_back("form freeze: the game did not end the condition: it ends by its own timer");
            worn_.reset();
            return;
        }
        CoopStatus::RequestBit(guest, w.actor, CoopStatus::kHealRequest, w.type);
    }

    std::mutex mutex_;
    std::atomic<std::uint64_t> held_until_{0};
    std::uint64_t actor_ = 0;
    std::uint64_t start_ms_ = 0;
    std::uint64_t until_ms_ = 0;  // 0: no freeze
    std::uint64_t free_ms_ = 0;   // no new freeze before this
    std::optional<std::int32_t> base_life_;
    std::optional<Worn> worn_;
    std::string ended_;
    std::uint64_t ended_after_ms_ = 0;
};

inline FormFreeze& Ours() {
    static FormFreeze f;
    return f;
}
inline bool Held() noexcept { return Ours().Held(CoopStatus::BoardNowMs()); }

// What the log says of a PvP hit on our form ("" nothing).
inline const char* HitLine(HitResult r) noexcept {
    switch (r) {
    case HitResult::started: return "an ice arrow: our form is frozen";
    case HitResult::refused: return "an ice arrow: frozen a moment ago, damage only";
    case HitResult::ended: return "a hit on our frozen form: free";
    case HitResult::none: break;
    }
    return "";
}

}  // namespace CoopFormFreeze
