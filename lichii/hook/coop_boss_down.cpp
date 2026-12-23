// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down.h"

#include <algorithm>
#include <utility>

namespace CoopBossDown {

const Limit* LimitOf(std::string_view boss) {
    for (const Limit* l : {&kPhantomGanon, &kGanondorf}) {
        if (l->boss == boss) {
            return l;
        }
    }
    for (const Limit& l : kRest) {
        if (l.boss == boss) {
            return &l;
        }
    }
    return nullptr;
}

bool FinalAt(std::string_view boss, std::int32_t life) {
    const Limit* limit = LimitOf(boss);
    return limit != nullptr && life > 0 && life <= limit->down_life;
}

std::int32_t UpFloor(const Limit& limit, std::int32_t downs) {
    return std::max(0, downs - 1) * limit.down_life + 1;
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
    s.rally = limit->rally;
    s.lies = look.down;
    if (s.down) {
        s.held_ms += std::min(now_ms - s.seen_ms, kWalkStepMs);
    }
    s.seen_ms = now_ms;
    const bool spent = s.down && !s.killable && s.held_ms > kShareMaxMs;  // (no share holds for ever)
    const auto downs_at = [limit](std::int32_t life) { return (life + limit->down_life - 1) / limit->down_life; };
    const auto lowest = [limit](std::int32_t from) { return std::max(1, from - limit->down_life); };
    const bool passed = look.passed || !limit->rally;  // (no volley to complete: his last down kills)
    bool over = false;
    if (look.down) {
        if (look.last && look.life <= limit->down_life && s.start > limit->down_life) {
            // The last opening goes on until he dies, but our share is an older one: we took a new opening for the same
            // one (the owner's count came after his down) and own him now. That share would never let him die.
            s.start = look.life;
            s.floor = lowest(s.start);
        }
        if (!s.down || spent) {
            const bool again = s.start > 0 && look.again;  // (his floor stays: nothing more is taken)
            const bool joined = !s.began && !look.ours && !again;  // (we came in the middle of the fight, perhaps of this down)
            s.down = true;
            s.held_ms = 0;
            s.others = look.others;
            s.again = again;
            if (!again) {
                s.start = look.life;
            }
            if (joined) {
                // What this down began with is not known: the next whole step from his full life that is not under it.
                const std::int32_t gone = std::max(0, look.max - look.life) / limit->down_life;
                s.start = std::max(look.life, look.max - gone * limit->down_life);
            }
            s.floor = lowest(s.start);
            // A copy cannot tell whether the owner's final volley was completed: it was, if he is down this low.
            s.killable = s.start <= limit->down_life && (passed || !look.ours);
        } else if (passed && s.start <= limit->down_life) {
            s.killable = true;  // (the last return was counted a moment after the down was seen)
        }
        s.began = true;
        s.down_ms = now_ms;
        s.others = s.others || look.others;
    } else if (s.down && !spent && look.reaction && now_ms - s.down_ms <= kDownGapMs) {
        s.down_ms = now_ms;  // (hit after hit: his down's own animation does not show between them)
        s.others = s.others || look.others;
    } else {
        // (A share used up for 40 s ends with the next down seen, where the group count begins its new opening too, or
        // here: a hit reaction does not keep it.)
        if (s.down && now_ms - s.down_ms > kDownGapMs) {
            over = limit->rally && s.killable && look.life > 0;
            s.down = false;
            s.killable = false;
            s.began = limit->rally;  // (the others: the game's own until the next down)
            if (limit->rally) {
                s.floor = UpFloor(*limit, downs_at(s.start) - 1);
            }
        }
        if (!s.began && look.ball && limit->rally) {
            s.began = true;
            s.start = look.life;
            s.floor = UpFloor(*limit, downs_at(look.life));
        }
        s.others = s.down ? s.others || look.others : look.others;
    }
    s.ours = look.ours;
    const bool limited = (s.began || (look.too_few && s.start > 0)) && s.ours && s.others && look.life > 0;
    std::uint64_t was = guarded_.load(std::memory_order_relaxed);
    if (limited) {
        guarded_.store(s.actor, std::memory_order_release);
    } else if (was == s.actor) {
        guarded_.store(0, std::memory_order_release);
    }
    return over;
}

std::int32_t Budget::Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, bool enough) const {
    if (hurt <= 0 || actor == 0) {
        return hurt;
    }
    std::lock_guard lock(mutex_);
    for (const auto& [name, s] : bosses_) {
        // (Too few have hit: his floor stays between two downs too, a stray hit does not end the fight.)
        if (s.actor != actor || (!s.began && enough) || !s.ours || !s.others) {
            continue;
        }
        return s.killable && enough ? hurt : std::min(hurt, std::max(0, life - s.floor));
    }
    return hurt;
}

bool Budget::Spent(std::string_view boss, std::uint64_t actor, std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end() || it->second.actor != actor) {
        return false;
    }
    const State& s = it->second;
    return s.down && !s.killable && s.held_ms + std::min(now_ms - s.seen_ms, kWalkStepMs) > kShareMaxMs;
}

std::string Budget::BossOf(std::uint64_t actor) const {
    std::lock_guard lock(mutex_);
    for (const auto& [name, s] : bosses_) {
        if (actor != 0 && s.actor == actor) {
            return name;
        }
    }
    return {};
}

std::string_view Budget::Why(std::uint64_t actor, bool enough) const {
    std::lock_guard lock(mutex_);
    for (const auto& [name, s] : bosses_) {
        if (actor == 0 || s.actor != actor) {
            continue;
        }
        if (s.rally && s.floor <= 1 && !s.killable && FinalAt(name, s.start)) {
            return "no final volley is completed yet: he keeps 1";
        }
        if (!enough && (s.killable || s.again || !s.began)) {
            return "not enough players have hit at this opening yet";
        }
        return !s.down  ? "he is up: the rest is kept for the downs to come"
               : s.lies ? "this down's share is used up"
                        : "he just got up: the last down's share is used up";
    }
    return {};
}

void Budget::Forget() {
    std::lock_guard lock(mutex_);
    bosses_.clear();
    guarded_.store(0, std::memory_order_release);
}

std::vector<std::string> Fights::Walk(std::span<const Body> here) {
    std::lock_guard lock(mutex_);
    std::vector<std::pair<std::string, std::uint64_t>> gone_begun;
    std::erase_if(fights_, [here, &gone_begun](const auto& fight) {
        const bool gone = std::none_of(here.begin(), here.end(), [&fight](const Body& b) {
            return b.boss == fight.first && b.actor == fight.second.actor;
        });
        if (gone && fight.second.begun) {
            gone_begun.emplace_back(fight.first, fight.second.group);
        }
        return gone;
    });
    for (const Body& b : here) {
        Fight& fight = fights_.try_emplace(std::string(b.boss), Fight{b.actor}).first->second;
        fight.begun = fight.begun || b.begun;
        fight.group = b.group;
    }
    std::vector<std::string> over;
    for (auto& [boss, group] : gone_begun) {
        const bool goes_on = group != 0 && std::any_of(fights_.begin(), fights_.end(), [group = group](const auto& f) {
            return f.second.begun && f.second.group == group;
        });
        if (!goes_on) {
            over.push_back(std::move(boss));
        }
    }
    return over;
}

bool Fights::Begun(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = fights_.find(boss);
    return it != fights_.end() && it->second.begun;
}

void Fights::Told(std::string_view boss, bool on) {
    std::lock_guard lock(mutex_);
    if (const auto it = fights_.find(boss); it != fights_.end() && it->second.begun) {
        it->second.on = on;
    }
}

bool Fights::On(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = fights_.find(boss);
    return it != fights_.end() && it->second.on;
}

std::vector<std::string> Fights::Forget() {
    std::lock_guard lock(mutex_);
    std::vector<std::string> over;
    for (const auto& [boss, fight] : fights_) {
        if (fight.begun) {
            over.push_back(boss);
        }
    }
    fights_.clear();
    return over;
}

Fights& TheFights() {
    static Fights fights;
    return fights;
}

Budget& TheBudget() {
    static Budget budget;
    return budget;
}

}  // namespace CoopBossDown
