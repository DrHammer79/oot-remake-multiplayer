// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-rally-0151 P-C (header).
#include "coop_boss_rally.h"

#include "coop_boss_down.h"
#include <algorithm>
#include <utility>

namespace CoopBossRally {

std::uint8_t NextPick(std::span<const std::uint8_t> fit, std::uint8_t returner, std::uint32_t random) {
    return fit.empty() ? returner : fit[random % fit.size()];
}

bool HasRally(std::string_view boss) {
    return boss == "Enemy_DungeonBoss_PhantomGanon" || boss == "Enemy_DungeonBoss_Ganondorf";
}

bool LaughsAtAMiss(std::string_view boss) { return boss == "Enemy_DungeonBoss_Ganondorf"; }

void FirstPick::Ball(std::uint64_t boss) { state_[boss] = {}; }

std::optional<std::uint8_t> FirstPick::Of(std::uint64_t boss, std::span<const std::uint8_t> fit,
                                          std::optional<bool> attacking, std::uint32_t random) {
    State& s = state_[boss];
    const bool ended = s.attacked && attacking == false;
    if (attacking) {
        s.attacked = *attacking;
    }
    if (ended || !s.player || std::find(fit.begin(), fit.end(), *s.player) == fit.end()) {
        s.player = fit.empty() ? std::nullopt : std::optional(fit[random % fit.size()]);
    }
    return s.player;
}

void FirstPick::Keep(std::span<const std::uint64_t> bosses) {
    std::erase_if(state_, [bosses](const auto& e) {
        return std::find(bosses.begin(), bosses.end(), e.first) == bosses.end();
    });
}

bool Rally::Locked(const State& s, std::uint64_t now_ms) {
    return s.ball_ms != 0 && now_ms - s.ball_ms < kLockKeepMs;
}

bool Rally::Done(const State& s, std::uint8_t player) {
    return std::find(s.done.begin(), s.done.end(), player) != s.done.end();
}

void Rally::Balls(std::span<const std::string_view> makers, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    for (auto& entry : bosses_) {  // (only bosses Steer has seen: ours)
        const std::string_view name = entry.first;
        if (std::any_of(makers.begin(), makers.end(), [name](std::string_view m) { return name.starts_with(m); })) {
            entry.second.ball_ms = now_ms;
        }
    }
}

bool Rally::Returned(std::string_view boss, std::uint8_t player, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    bool any = false;
    for (auto& [name, s] : bosses_) {
        if (!std::string_view(name).starts_with(boss) || now_ms - s.steered_ms > kSteeredKeepMs) {
            continue;
        }
        s.ball_ms = now_ms;  // (the ball flies on: the lock holds through the parry)
        const bool split = SplitNow(s);
        if (s.final_volley) {
            s.passed = s.passed || !Missing(s, player);
            s.done.push_back(player);
        }
        if (split && s.passed) {
            events_.push_back({name, true, player, player == 0});
        }
        if (!split || s.passed) {
            s.returner = player;  // (split and not complete: no ball goes back to him, so there is no next pick)
        }
        any = true;
    }
    return any;
}

void Rally::NotHeld(std::string_view boss, std::uint8_t player) {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        return;
    }
    std::vector<std::uint8_t>& done = it->second.done;
    if (const auto one = std::find(done.begin(), done.end(), player); one != done.end()) {
        done.erase(one);  // (one ball's: another of theirs that was ended still counts)
    }
}

Rally::Frame Rally::See(std::string_view boss, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        it = bosses_.emplace(std::string(boss), State{}).first;
    }
    State& s = it->second;
    s.steered_ms = now_ms;
    Frame f;
    f.locked = Locked(s, now_ms);
    if (!f.locked) {
        s.flying = false;
        s.returner.reset();
        return f;
    }
    if (!s.flying) {
        s.flying = true;
        s.launched = true;  // (Fit: this round's players)
        s.leg_ms = now_ms;
        f.fresh = true;
    }
    f.target = s.target;
    f.returner = s.returner;
    f.leg_ms = s.leg_ms;
    return f;
}

void Rally::Aimed(std::string_view boss, std::uint8_t player, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        return;
    }
    State& s = it->second;
    s.target = player;
    if (s.flying && s.returner) {
        s.returner.reset();
        s.leg_ms = now_ms;
        if (picked_.size() < 16) {
            picked_.emplace_back(boss);
        }
    }
}

std::vector<std::string> Rally::TakePicked() {
    std::lock_guard lock(mutex_);
    return std::exchange(picked_, {});
}

void Rally::Life(std::string_view boss, std::int32_t life) {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        return;
    }
    State& s = it->second;
    s.final_volley = CoopBossDown::FinalAt(boss, life);
    if (!s.final_volley) {
        s.done.clear();
        s.round.clear();
        s.passed = false;
    }
}

void Rally::Down(std::string_view boss) {
    std::lock_guard lock(mutex_);
    if (const auto it = bosses_.find(boss); it != bosses_.end()) {
        State& s = it->second;
        // (a new owner has only the count, not `passed`)
        s.passed = s.passed || (s.final_volley && !s.done.empty() && !Missing(s, s.done.back()));
        s.done.clear();
        s.round.clear();
    }
}

bool Rally::Missed(std::string_view boss, std::uint8_t player) {
    std::lock_guard lock(mutex_);
    bool again = false;
    for (auto& [name, s] : bosses_) {
        if (!std::string_view(name).starts_with(boss) || !s.final_volley || s.passed || !InRound(s, player) ||
            Done(s, player)) {
            continue;
        }
        if (SplitNow(s)) {
            if (s.round.empty()) {
                continue;  // (this round has started again already)
            }
            StartAgain(name, s);
        } else {
            s.done.clear();
            s.round.clear();
        }
        again = true;
    }
    return again;
}

void Rally::StartAgain(const std::string& name, State& s) {
    s.done.clear();
    s.round.clear();  // (his next own ball makes the new one: Launched)
    s.left_ms = 0;
    ++s.again;
    events_.push_back({name, false, 0, false});
}

bool Rally::SplitNow(const State& s) {
    const std::vector<std::uint8_t>& who = s.round.empty() ? s.fit : s.round;
    return s.final_volley && !s.passed &&
           std::any_of(who.begin(), who.end(), [](std::uint8_t player) { return player != 0; });
}

bool Rally::Split(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it != bosses_.end() && SplitNow(it->second);
}

void Rally::Launched(std::string_view boss) {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end() || !it->second.final_volley) {
        return;
    }
    State& s = it->second;
    s.done.clear();
    s.round = s.fit;
    s.passed = false;
    s.launched = false;
    s.handed = false;
    s.left_ms = 0;
}

std::vector<Rally::Event> Rally::TakeEvents() {
    std::lock_guard lock(mutex_);
    return std::exchange(events_, {});
}

bool Rally::Passed(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it != bosses_.end() && it->second.passed;
}

void Rally::UsedUp(std::string_view boss) {
    std::lock_guard lock(mutex_);
    if (const auto it = bosses_.find(boss); it != bosses_.end()) {
        it->second.passed = false;
    }
}

bool Rally::OthersUp(std::string_view boss, std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it != bosses_.end() && now_ms - it->second.steered_ms <= kSteeredKeepMs &&
           std::any_of(it->second.fit.begin(), it->second.fit.end(), [](std::uint8_t player) { return player != 0; });
}

bool Rally::InRound(const State& s, std::uint8_t player) {
    return s.round.empty() || std::find(s.round.begin(), s.round.end(), player) != s.round.end();
}

bool Rally::Missing(const State& s, std::uint8_t from) {
    return std::any_of(s.fit.begin(), s.fit.end(),
                       [&s, from](std::uint8_t player) {
                           return player != from && InRound(s, player) && !Done(s, player);
                       });
}

std::vector<std::uint8_t> Rally::StillToReturn(std::string_view boss, std::span<const std::uint8_t> fit) const {
    std::vector<std::uint8_t> all(fit.begin(), fit.end());
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it != bosses_.end() && SplitNow(it->second) && std::find(all.begin(), all.end(), 0) != all.end()) {
        return {0};
    }
    return all;
}

void Rally::Fit(std::string_view boss, std::vector<std::uint8_t> fit, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (const auto it = bosses_.find(boss); it != bosses_.end()) {
        State& s = it->second;
        s.fit = std::move(fit);
        if (std::exchange(s.handed, false)) {
            if (s.final_volley && !s.done.empty() && !s.round.empty() && !Missing(s, s.done.back())) {
                s.passed = true;
            } else {
                s.done.clear();
            }
            s.round.clear();
            ++s.again;  // (the old owner's balls end in every game)
        }
        if (std::exchange(s.launched, false) && s.round.empty()) {
            s.round = s.fit;
        }
        const bool left = SplitNow(s) && !s.round.empty() && !s.fit.empty() &&
                          std::none_of(s.fit.begin(), s.fit.end(), [&s](std::uint8_t player) {
                              return InRound(s, player) && !Done(s, player);
                          });
        if (!left) {
            s.left_ms = 0;
        } else if (s.left_ms == 0) {
            s.left_ms = now_ms;
        } else if (now_ms - s.left_ms >= kLeftMs) {
            if (s.done.empty()) {
                StartAgain(it->first, s);
            } else {
                s.left_ms = 0;
                s.passed = true;
                s.returner = s.done.back();
                events_.push_back({it->first, true, s.done.back(), false});
            }
        }
    }
}

bool Rally::Hold(std::string_view boss, std::uint8_t from, std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    return std::any_of(bosses_.begin(), bosses_.end(), [&](const auto& entry) {
        const State& s = entry.second;
        return std::string_view(entry.first).starts_with(boss) && now_ms - s.steered_ms <= kSteeredKeepMs &&
               s.final_volley && Missing(s, from);
    });
}

std::optional<std::uint16_t> Rally::DoneMask(std::string_view boss, std::uint8_t self) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    std::uint16_t mask = 0;
    if (it != bosses_.end() && it->second.final_volley) {
        for (const std::uint8_t local : it->second.done) {
            const std::uint8_t player = local == 0 ? self : local;
            if (player >= 1 && player <= 16) {
                mask = static_cast<std::uint16_t>(mask | (1u << (player - 1)));
            }
        }
    }
    return mask == 0 ? std::nullopt : std::optional(mask);
}

std::uint16_t Rally::RoundMask(std::string_view boss, std::uint8_t self) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    std::uint16_t mask = 0;
    if (it != bosses_.end() && it->second.final_volley) {
        for (const std::uint8_t local : it->second.round) {
            const std::uint8_t player = local == 0 ? self : local;
            if (player >= 1 && player <= 16) {
                mask = static_cast<std::uint16_t>(mask | (1u << (player - 1)));
            }
        }
    }
    return mask;
}

std::uint8_t Rally::Again(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it == bosses_.end() ? std::uint8_t{0} : it->second.again;
}

void Rally::Handed(std::string_view boss, std::uint16_t mask, std::uint8_t self, std::uint16_t round,
                   std::uint8_t again) {
    std::lock_guard lock(mutex_);
    auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        if (mask == 0 && round == 0 && again == 0) {
            return;
        }
        it = bosses_.emplace(std::string(boss), State{}).first;
    }
    const auto players = [self](std::uint16_t bits) {
        std::vector<std::uint8_t> out;
        for (std::uint8_t player = 1; player <= 16; ++player) {
            if ((bits >> (player - 1)) & 1) {
                out.push_back(player == self ? std::uint8_t{0} : player);
            }
        }
        return out;
    };
    it->second.done = players(mask);
    it->second.round = players(round);
    it->second.again = again;
    it->second.handed = true;
}

std::optional<std::uint8_t> Rally::Target(std::string_view boss, std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end() || !Locked(it->second, now_ms)) {
        return std::nullopt;
    }
    return it->second.target;
}

void Rally::Forget() {
    std::lock_guard lock(mutex_);
    bosses_.clear();
    picked_.clear();
    events_.clear();
}

Rally& TheRally() {
    static Rally rally;
    return rally;
}

}  // namespace CoopBossRally
