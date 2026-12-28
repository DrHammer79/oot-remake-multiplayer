// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// design-sync-all-0152 S4: our own hit on a copy of another player's ordinary enemy shows its flinch at once.
//
// Before: the play gate (coop_copy_gate.h) refused the flinch the copy's own AI asked for, so it was seen only as its
// owner's: after our DAMAGE got there, its next sample, the way back and the show delay.
// Now one flinch of its own AI for each new hit of ours is shown (PlayWish::own_hit, Sync::Plays):
// - asked in the frame of the hit, before our walk has read the hit: the gate refused it; it is played as soon as the
//   hit is known (kLateAskMs). Asked after that: it passes the gate, once.
// - while it runs its owner's animation is not put over it. It ends when it is over, when its AI asks for something
//   else, after kLongestMs, or when its owner shows a death, a stun or another player's hit.
// - its owner's flinch for the same hit is not started again (matched by time, as coop_hit_window.h does).
// Its place stays its owner's. A reaction its AI makes by an action verb is coop_hit_window.h's: that one goes first.
// Used by the Mover under its lock. Tested in tests/lichii/own_hit_test.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coop_hit_window.h"
#include "coop_objects_sync.h"

namespace CoopOwnHit {

// Start values, not measured in a game.
inline constexpr std::uint64_t kLateAskMs = 150;  // an ask refused this long before the hit was known is that hit's
inline constexpr std::uint64_t kLongestMs = 800;
inline constexpr std::uint64_t kStoppedMs = 150;  // its frame stands this long: over (a hit's short freeze is less)
inline constexpr std::uint64_t kStartMs = 100;    // asked, not in the slot this long: it did not start
inline constexpr std::uint64_t kForgetMs = 2000;

class Flinches {
public:
    using PlayWish = CoopObjects::PlayWish;
    struct Ask {
        std::uint64_t pass = 0;  // for GateEntry::own_hit: one flinch may pass for this hit (0: none)
        std::string give{};      // the refused flinch to play now (empty: none)
    };

    // The gate refused this slot-0 ask of the copy's own AI.
    void Refused(std::uint64_t address, const std::string& name, std::uint64_t now_ms) {
        if (const auto s = states_.find(address); s != states_.end() && s->second.Playing() && !Same(s->second.name, name)) {
            s->second.End();  // its AI is past it
        }
        if (CoopObjects::IsFlinch(name)) {
            refused_[address] = {name, now_ms};
        } else {
            refused_.erase(address);  // (nor is an older one wanted any more)
        }
    }

    // A game frame's start, for each gated copy's slot-0 wish. `by_verb`: coop_hit_window.h shows its reaction.
    Ask Frame(const PlayWish& w, bool by_verb, std::uint64_t now_ms) {
        const auto it = states_.find(w.address);
        if (w.own_hit == 0 && it == states_.end()) {
            return {};
        }
        State& s = it != states_.end() ? it->second : states_[w.address];
        s.at_ms = now_ms;
        if (w.own_hit != 0 && s.hit != w.own_hit) {
            s.hit = w.own_hit;
            s.used = false;
        }
        See(s, w);
        if (by_verb) {
            s.End();
            s.used = true;
        }
        if (!w.own_hit_opens || w.own_hit == 0) {
            s.used = true;
        }
        if (s.used) {
            return {};
        }
        if (const auto r = refused_.find(w.address); r != refused_.end()) {
            const auto [name, at] = std::exchange(r->second, {});
            refused_.erase(r);
            if (now_ms - std::min(now_ms, at) <= kLateAskMs) {
                s.Start(name, now_ms);
                return {0, name};
            }
        }
        return {s.hit, {}};
    }

    // The walk over the plays: is the owner's play `w` left out? `slot_name`, `frame`: what the copy's slot 0 shows;
    // `passed`: the hit whose flinch the gate let through last (Table::PassedHit).
    bool Keeps(const PlayWish& w, std::string_view slot_name, std::uint64_t passed, float frame, std::uint64_t now_ms) {
        const auto it = states_.find(w.address);
        if (it == states_.end() || w.slot != 0) {
            return false;
        }
        State& s = it->second;
        if (!s.used && passed == s.hit && s.hit != 0 && CoopObjects::IsFlinch(slot_name)) {
            s.Start(std::string(slot_name), now_ms);
        }
        if (s.Playing()) {
            if (Same(s.name, slot_name)) {
                if (!s.seen || std::fabs(frame - s.frame) > 0.01f) {
                    s.frame = frame;
                    s.moved_ms = now_ms;
                }
                s.seen = true;
                if (now_ms - s.started_ms >= kLongestMs || now_ms - s.moved_ms >= kStoppedMs) {
                    s.End();
                }
            } else if (s.seen || now_ms - s.started_ms >= kStartMs) {
                s.End();
            }
        }
        See(s, w);
        return s.Playing() || (s.answered != 0 && s.answered == w.owner_hurt);
    }

    bool Known(std::uint64_t address) const { return states_.contains(address); }  // (hit by us lately)
    bool Playing(std::uint64_t address) const {
        const auto s = states_.find(address);
        return s != states_.end() && s->second.Playing();
    }
    // Its flinch runs, or its owner's answer to it is being left out: the owner's hit flash is that same hit's.
    bool Shows(std::uint64_t address) const {
        const auto s = states_.find(address);
        return s != states_.end() && (s->second.Playing() || s->second.answered != 0);
    }
    void Forget(std::uint64_t address) {  // ours now: its own AI plays on
        states_.erase(address);
        refused_.erase(address);
    }
    void EndFrame(std::uint64_t now_ms) {
        std::erase_if(states_, [now_ms](const auto& e) { return now_ms > e.second.at_ms + kForgetMs; });
        std::erase_if(refused_, [now_ms](const auto& e) { return now_ms > e.second.second + kLateAskMs; });
    }
    std::uint64_t Shown() const { return shown_; }
    std::uint64_t LeftOut() const { return left_out_; }

private:
    struct State {
        std::uint64_t hit = 0;      // our newest hit
        bool used = true;           // its one flinch was shown, or may not be any more
        std::string name{};         // the flinch
        std::uint64_t started_ms = 0;
        std::uint64_t moved_ms = 0;
        float frame = 0.0f;
        bool playing = false;
        bool seen = false;          // in the slot
        bool counted = false;       // in `owed` and the counts
        std::vector<std::uint64_t> owed{};  // our hits shown here that the owner has not answered yet
        std::uint64_t answered = 0;         // the owner's flinch being left out (PlayWish::owner_hurt)
        std::uint64_t at_ms = 0;

        bool Playing() const { return playing; }
        void Start(std::string flinch, std::uint64_t now_ms) {
            name = std::move(flinch);
            started_ms = moved_ms = now_ms;
            playing = used = true;
            seen = counted = false;
        }
        void End() { playing = false; }
    };

    static bool Same(std::string_view a, std::string_view b) {
        return CoopObjects::AnimationBase(a) == CoopObjects::AnimationBase(b);
    }

    // What its owner shows now, against ours.
    void See(State& s, const PlayWish& w) {
        if (s.playing && s.seen && !s.counted) {
            s.counted = true;
            ++shown_;
            // (hits of one DAMAGE, summed from the first, have one answer)
            if (s.owed.empty() || s.hit - std::min(s.hit, s.owed.back()) >= CoopObjects::Sync::kDamageSumUs) {
                s.owed.push_back(s.hit);
            }
        }
        if (w.owner_hurt == 0) {
            s.answered = 0;
            return;
        }
        if (w.owner_hurt == s.answered) {
            return;
        }
        s.answered = 0;
        const auto hit = std::find_if(s.owed.begin(), s.owed.end(), [&w](std::uint64_t h) {
            return w.owner_hurt >= h + CoopHitWindow::kAnswerSoonestUs && w.owner_hurt - h <= w.own_hit_answer_us;
        });
        const bool ours = hit != s.owed.end();
        if (ours) {
            s.owed.erase(s.owed.begin(), hit + 1);
        }
        // A death or a stun is more than a flinch: shown at once. So is another player's hit.
        if (ours && (CoopObjects::IsFlinch(w.name) || Same(s.name, w.name))) {
            s.answered = w.owner_hurt;
            ++left_out_;
            return;
        }
        s.End();
        s.used = true;
    }

    std::unordered_map<std::uint64_t, State> states_{};
    std::unordered_map<std::uint64_t, std::pair<std::string, std::uint64_t>> refused_{};
    std::uint64_t shown_ = 0;
    std::uint64_t left_out_ = 0;
};

}  // namespace CoopOwnHit
