// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_group.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

#include "coop_boss_down.h"

namespace CoopBossGroup {

namespace {

constexpr Rule kRules[] = {
    {"Enemy_DungeonBoss_Gohma", "Queen Gohma", Counts::any},
    {"Enemy_DungeonBoss_Dodongo", "King Dodongo", Counts::no_life},
    {"Enemy_DungeonBoss_Barinade", "Barinade", Counts::any},
    {"Enemy_DungeonBoss_Volvagia", "Volvagia", Counts::any},
    {"Enemy_DungeonBoss_Morpha", "Morpha", Counts::any},
    {"Enemy_DungeonBoss_BongoBongo", "Bongo Bongo", Counts::any},
    {"Enemy_DungeonBoss_Twinrova", "Twinrova", Counts::caught},
    {"Enemy_DungeonBoss_Ganondorf", "Ganondorf", Counts::any, Last::round, false},
    {"Enemy_DungeonBoss_Ganon", "Ganon", Counts::any, Last::none},
    {"Enemy_DungeonBoss_Ganon_SecondHalfBattle", "Ganon", Counts::any, Last::round},
};

std::uint16_t Bit(std::uint8_t player) {
    return player >= 1 && player <= 16 ? static_cast<std::uint16_t>(1u << (player - 1)) : std::uint16_t{0};
}

unsigned Count(std::uint16_t players) { return static_cast<unsigned>(std::popcount(players)); }

}  // namespace

const Rule* RuleOf(std::string_view boss) {
    const auto it = std::find_if(std::begin(kRules), std::end(kRules), [boss](const Rule& r) { return r.boss == boss; });
    return it != std::end(kRules) ? it : nullptr;
}

unsigned Need(unsigned group, bool last) { return last ? group : (group + 1) / 2; }

void Counter::Fit(std::string_view boss, std::uint16_t players, std::uint64_t now_ms) {
    if (RuleOf(boss) == nullptr) return;
    std::lock_guard lock(mutex_);
    State& s = bosses_[std::string(boss)];
    s.fit = players;
    s.fit_ms = now_ms;
}

void Counter::Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms) {
    const Rule* rule = RuleOf(boss);
    const std::uint16_t bit = Bit(player);
    if (rule == nullptr || bit == 0 || rule->counts == Counts::caught || (rule->counts == Counts::no_life && took_life)) return;
    std::lock_guard lock(mutex_);
    State& s = bosses_[std::string(boss)];
    if (s.ours && s.opening != 0 && (s.down || now_ms - s.down_ms <= kLateMs)) {
        if (!rule->opener && now_ms - s.began_ms < kSettleMs) return;
        s.done |= bit;
        Say(*rule, s);
    } else if (rule->opener) {
        s.early[player] = now_ms;
    }
}

void Counter::Caught(std::string_view boss, std::uint8_t player, std::uint64_t now_ms) {
    const Rule* rule = RuleOf(boss);
    const std::uint16_t bit = Bit(player);
    if (rule == nullptr || bit == 0 || rule->counts != Counts::caught) return;
    std::lock_guard lock(mutex_);
    State& s = bosses_[std::string(boss)];
    if (s.ours && s.opening != 0) {
        s.done |= bit;
        Say(*rule, s);
    } else {
        s.early[player] = now_ms;
    }
}

bool Counter::Met(const State& s, std::uint64_t now_ms) {
    if (!s.on || s.opening == 0) return true;
    if (s.ours && now_ms - s.fit_ms > kFitKeepMs) return true;
    // Who went down, left or was kicked is not waited for. Who came up during this down is, from the next one on.
    const std::uint16_t here = s.ours ? static_cast<std::uint16_t>(s.group & s.fit) : s.group;
    if (Count(s.group) < 2 || here == 0) return true;
    if (s.last) return (here & ~s.done) == 0;
    return Count(s.done) >= Need(Count(here), false);  // (a hit of a player who went down since stays counted)
}

bool Counter::See(std::string_view boss, const Look& look, std::uint64_t now_ms) {
    const Rule* rule = RuleOf(boss);
    if (rule == nullptr) return false;
    std::lock_guard lock(mutex_);
    State& s = bosses_[std::string(boss)];
    if (s.actor == 0 && s.opening != 0) {  // (the owner's count came before our first look at him)
        s.actor = look.actor;
        s.start = look.life;
    }
    if (s.actor != look.actor || (s.opening != 0 && s.start != 0 && look.life > s.start) ||
        (rule->counts != Counts::caught && !look.down && look.life >= look.max)) {
        // Another body, or the fight begins again.
        State fresh;
        fresh.actor = look.actor;
        fresh.fit = s.fit;
        fresh.fit_ms = s.fit_ms;
        fresh.early = std::move(s.early);
        s = std::move(fresh);
    }
    if (look.ours && !s.ours && (s.down || rule->counts == Counts::caught)) {
        for (const auto& [player, at] : s.early) {  // (we took him over in his down: our own hit in it)
            if (now_ms - at <= kOpenerMs) s.done |= Bit(player);
        }
    }
    if (!look.ours && !look.down) s.start = look.life;  // (a copy: the opening's number comes by In, his life from here)
    s.ours = look.ours;
    s.on = s.on || look.on;  // (the same for the whole fight)
    if (rule->counts == Counts::caught) return SeeCaught(*rule, s, look, now_ms);
    if (!look.down) {
        if (s.down && !look.spent && look.reaction && now_ms - s.down_ms <= CoopBossDown::kDownGapMs) {
            s.down_ms = now_ms;
        }
        if (s.down && now_ms - s.down_ms > CoopBossDown::kDownGapMs) {
            s.down = false;
            if (look.ours && look.life > 0 && !Met(s, now_ms)) SayMissed(*rule, s);
        }
        return s.again;
    }
    if (!s.down || look.spent) {
        const bool held = s.down;
        s.down = true;
        if (look.ours) {
            // (The last one, once everyone has hit, stays so until he dies.)
            const bool met = Met(s, now_ms);
            if (held && !met) SayMissed(*rule, s);
            s.again = s.opening != 0 && (s.last || !met);
            if (!s.again) {
                s.opening = static_cast<std::uint8_t>(s.opening == 255 ? 1 : s.opening + 1);
                s.done = 0;
                s.start = look.life;
                s.last = look.last && rule->last != Last::none;
            }
            if (s.again && s.last && !met && rule->last == Last::round) s.done = 0;  // one missed: all go again
            s.group = s.fit;
            for (const auto& [player, at] : s.early) {
                if (now_ms - at <= kOpenerMs) s.done |= Bit(player);
            }
        } else {
            // The owner's count says which opening it is (In). None came: a new one.
            s.again = s.opening != 0 && s.opening == s.down_opening;
            if (!s.again) s.start = look.life;
        }
        if (look.ours) s.early.clear();
        s.began_ms = now_ms;
        s.down_opening = s.opening;
        Say(*rule, s);
    }
    s.down_ms = now_ms;
    return s.again;
}

bool Counter::SeeCaught(const Rule& rule, State& s, const Look& look, std::uint64_t now_ms) {
    const auto begin = [&s, &look] {
        s.opening = static_cast<std::uint8_t>(s.opening == 255 ? 1 : s.opening + 1);
        s.done = 0;
        s.start = look.life;
        s.last = look.last;
    };
    if (look.ours && s.on && s.opening == 0) begin();
    if (look.down) {
        if (!s.down) {
            s.down = true;
            s.again = s.opening != 0 && s.opening == s.down_opening;
            s.down_opening = s.opening;
            s.began_ms = now_ms;
        }
        s.down_ms = now_ms;
        return s.again;
    }
    if (s.down && look.reaction && now_ms - s.down_ms <= CoopBossDown::kDownGapMs) s.down_ms = now_ms;
    if (s.down && now_ms - s.down_ms > CoopBossDown::kDownGapMs) {
        s.down = false;
        if (look.ours && look.life > 0) {
            if (!Met(s, now_ms)) {
                SayMissed(rule, s);
            } else if (!s.last) {  // (the last one, once everyone has, stays so until she dies)
                begin();
            }
        }
    }
    if (look.ours && !s.down) s.group = s.fit;  // (who comes up between two downs is waited for at once)
    return s.again;
}

void Counter::SayMissed(const Rule& rule, const State& s) {
    lines_.push_back(std::string(rule.title) + ": " + std::to_string(Count(s.done)) + "/" +
                     std::to_string(Need(Count(s.group), s.last)) +
                     (s.last && rule.last == Last::round ? ", everyone goes again" : ", whoever missed goes again"));
}

bool Counter::Enough(std::string_view boss, std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it == bosses_.end() || Met(it->second, now_ms);
}

bool Counter::Last(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    return it != bosses_.end() && it->second.on && it->second.opening != 0 && it->second.last;
}

std::optional<coop::protocol::BossGroup> Counter::Out(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = bosses_.find(boss);
    if (it == bosses_.end() || !it->second.on || it->second.opening == 0 || Count(it->second.group) < 2) {
        return std::nullopt;
    }
    const State& s = it->second;
    coop::protocol::BossGroup out;
    out.flags = s.last ? coop::protocol::BossGroup::kLast : 0;
    out.opening = s.opening;
    out.done = s.done;
    out.group = s.group;
    return out;
}

void Counter::In(std::string_view boss, const coop::protocol::BossGroup& in) {
    const Rule* rule = RuleOf(boss);
    if (rule == nullptr) return;
    std::lock_guard lock(mutex_);
    State& s = bosses_[std::string(boss)];
    if (in.opening == 0) return;
    s.opening = in.opening;
    s.done = in.done;
    s.group = in.group;
    s.last = in.last();
    Say(*rule, s);
}

void Counter::Say(const Rule& rule, State& s) {
    const unsigned need = Need(Count(s.group), s.last);
    const bool changed = s.said_opening != s.opening || s.said_done != s.done;
    s.said_opening = s.opening;
    s.said_done = s.done;
    if (!changed || !s.on || s.done == 0 || need < 2) return;
    // (hits past the half are not shown: "2/2" is the end of it)
    if (Count(s.done) > need) return;
    lines_.push_back(std::string(rule.title) + ": " + std::to_string(Count(s.done)) + "/" + std::to_string(need) +
                     (!s.last                           ? ""
                      : rule.counts == Counts::caught ? " (everyone must catch a shot)"
                                                      : " (everyone must hit)"));
}

std::vector<std::string> Counter::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

void Counter::Forget() {
    std::lock_guard lock(mutex_);
    bosses_.clear();
    lines_.clear();
}

bool SeeDown(Counter& counter, CoopBossDown::Budget& budget, std::string_view boss, CoopBossDown::Budget::Look look, bool on,
             std::uint64_t now_ms) {
    look.too_few = !counter.Enough(boss, now_ms);
    look.again = counter.See(boss,
                             {look.actor, look.life, look.max, look.down, look.reaction, CoopBossDown::FinalAt(boss, look.life),
                              look.ours, on, budget.Spent(boss, look.actor, now_ms)},
                             now_ms);
    look.last = counter.Last(boss);
    return budget.See(boss, look, now_ms);
}

bool ShieldWatch::Step(const std::optional<coop::host::mirror_shield::Charge>& now) {
    if (!now) return false;
    const auto before = std::exchange(last_, now);
    return before && now->step != 0 && (now->step > before->step || now->element != before->element);
}

Counter& TheCounter() {
    static Counter counter;
    return counter;
}

void Bombs::Note(std::uint8_t player, const coop::protocol::Vec3& at, std::uint64_t now_ms) {
    if (player == 0 || !std::isfinite(at[0]) || !std::isfinite(at[1]) || !std::isfinite(at[2])) return;
    std::lock_guard lock(mutex_);
    std::erase_if(ends_, [now_ms](const End& e) { return now_ms - e.ms > kKeepMs; });
    ends_.push_back({player, at, now_ms});
}

std::vector<Bombs::End> Bombs::Take(const coop::protocol::Vec3& boss, std::uint64_t now_ms) {
    std::vector<End> out;
    std::lock_guard lock(mutex_);
    std::erase_if(ends_, [&](const End& e) {
        if (now_ms - e.ms > kKeepMs) return true;
        const float dx = e.at[0] - boss[0];
        const float dy = e.at[1] - boss[1];
        const float dz = e.at[2] - boss[2];
        if (dx * dx + dy * dy + dz * dz > kReach * kReach) return false;
        out.push_back(e);
        return true;
    });
    return out;
}

void Bombs::Forget() {
    std::lock_guard lock(mutex_);
    ends_.clear();
}

Bombs& TheBombs() {
    static Bombs bombs;
    return bombs;
}

}  // namespace CoopBossGroup
