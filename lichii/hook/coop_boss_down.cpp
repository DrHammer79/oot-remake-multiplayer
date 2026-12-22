// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down.h"

#include <algorithm>

namespace CoopBossDown {

const Limit* LimitOf(std::string_view boss) {
    for (const Limit* l : {&kPhantomGanon, &kGanondorf}) {
        if (l->boss == boss) {
            return l;
        }
    }
    return nullptr;
}

bool FinalAt(std::string_view boss, std::int32_t life) {
    const Limit* limit = LimitOf(boss);
    return limit != nullptr && life > 0 && life <= limit->down_life;
}

bool Budget::See(std::string_view boss, const Look& look, std::uint64_t now_ms) {
    const Limit* limit = LimitOf(boss);
    if (limit == nullptr) {
        return false;
    }
    std::lock_guard lock(mutex_);
    auto it = bosses_.find(boss);
    if (it == bosses_.end()) {
        it = bosses_.emplace(std::string(boss), State{}).first;
    }
    State& s = it->second;
    if (s.actor != look.actor || (s.began && look.life > s.start) || (!look.down && look.life >= look.max)) {
        s = State{};  // another body, or the fight begins again
        s.actor = look.actor;
    }
    const auto lowest = [limit](std::int32_t from) { return std::max(1, from - limit->down_life); };
    bool over = false;
    if (look.down) {
        if (!s.down) {
            const bool joined = !s.began && !look.ours;  // (we came in the middle of the fight, perhaps of this down)
            s.down = true;
            s.others = look.others;
            s.start = look.life;
            if (joined) {
                // What this down began with is not known: the next whole step above his life.
                const std::int32_t steps = (look.life + limit->down_life - 1) / limit->down_life;
                s.start = std::max(look.life, steps * limit->down_life);
            }
            s.floor = lowest(s.start);
            // A copy cannot tell whether the owner's final volley was completed: it was, if he is down this low.
            s.killable = s.start <= limit->down_life && (look.passed || !look.ours);
        } else if (look.passed && s.start <= limit->down_life) {
            s.killable = true;  // (the last return was counted a moment after the down was seen)
        }
        s.began = true;
        s.down_ms = now_ms;
        s.others = s.others || look.others;
    } else {
        if (s.down && now_ms - s.down_ms > kDownGapMs) {
            over = s.killable && look.life > 0;
            s.down = false;
            s.killable = false;
        }
        if (!s.began && look.ball) {
            s.began = true;
            s.start = look.life;
            s.floor = std::max(1, look.life);  // before his first down nothing takes life
        }
        s.others = s.down ? s.others || look.others : look.others;
    }
    s.ours = look.ours;
    const bool limited = s.began && s.ours && s.others && look.life > 0;
    std::uint64_t was = guarded_.load(std::memory_order_relaxed);
    if (limited) {
        guarded_.store(s.actor, std::memory_order_release);
    } else if (was == s.actor) {
        guarded_.store(0, std::memory_order_release);
    }
    return over;
}

std::int32_t Budget::Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt) const {
    if (hurt <= 0 || actor == 0) {
        return hurt;
    }
    std::lock_guard lock(mutex_);
    for (const auto& [name, s] : bosses_) {
        if (s.actor != actor || !s.began || !s.ours || !s.others) {
            continue;
        }
        return s.killable ? hurt : std::min(hurt, std::max(0, life - s.floor));
    }
    return hurt;
}

void Budget::Forget() {
    std::lock_guard lock(mutex_);
    bosses_.clear();
    guarded_.store(0, std::memory_order_release);
}

Budget& TheBudget() {
    static Budget budget;
    return budget;
}

}  // namespace CoopBossDown
