// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "coop_boss_aim.h"

namespace CoopBossDown {

Near WhoIsNear(const coop::protocol::Vec3& boss_at, const std::vector<Person>& people, const CoopBoss::Room* room) {
    Near out;
    for (const Person& p : people) {
        if (p.number < 1 || p.number > coop::protocol::kMaxPlayers) continue;
        const float metres = p.place ? CoopBossAim::Distance(*p.place, boss_at) : 0.0f;
        std::string why = p.villain ? "a villain"
                          : !p.place  ? "no place in our scene"
                          : !(metres <= CoopBossAim::kAreaM)
                              ? (std::isfinite(metres) ? std::to_string(std::lround(metres)) + " m away" : "place not read")
                          : room && !CoopBoss::StillInside(*room, {(*p.place)[0], (*p.place)[1], (*p.place)[2]})
                              ? "not in the boss room"
                              : "";
        const auto bit = static_cast<std::uint16_t>(1u << (p.number - 1));
        if (why.empty()) out.here |= bit;
        if (!p.up) {
            why = "down or away";
        } else if (why.empty()) {
            out.players |= bit;
            why = "near";
        }
        out.why += (out.why.empty() ? "P" : ", P") + std::to_string(p.number) + " " + why;
    }
    return out;
}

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

void Budget::See(std::string_view boss, const Look& look, std::uint64_t now_ms) {
    const Limit* limit = LimitOf(boss);
    if (limit == nullptr) {
        return;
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
    if (look.down) {
        if (!s.down) {
            const bool again = s.start > 0 && look.again;  // (his floor stays: nothing more is taken)
            const bool joined = !s.began && !look.ours && !again;  // (we came in the middle of the fight, perhaps of this down)
            s.down = true;
            s.others = look.others;
            if (!again) {
                s.start = look.life;
            }
            if (joined) {
                // What this down began with is not known: the next whole step from his full life that is not under it.
                const std::int32_t gone = std::max(0, look.max - look.life) / limit->down_life;
                s.start = std::max(look.life, look.max - gone * limit->down_life);
            }
            s.floor = lowest(s.start);
            s.killable = s.start <= limit->down_life;
        }
        s.began = true;
        s.down_ms = now_ms;
        s.others = s.others || look.others;
    } else if (s.down && look.reaction && now_ms - s.down_ms <= kDownGapMs) {
        s.down_ms = now_ms;  // (hit after hit: his down's own animation does not show between them)
        s.others = s.others || look.others;
    } else {
        if (s.down && now_ms - s.down_ms > kDownGapMs) {
            s.down = false;
            s.killable = false;
            s.began = false;  // (the game's own until the next down)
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

std::string Budget::BossOf(std::uint64_t actor) const {
    std::lock_guard lock(mutex_);
    for (const auto& [name, s] : bosses_) {
        if (actor != 0 && s.actor == actor) {
            return name;
        }
    }
    return {};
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
