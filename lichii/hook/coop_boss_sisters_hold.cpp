// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_sisters_hold.h"

#include <algorithm>
#include <bit>
#include <utility>

#include "coop_boss_group.h"

namespace CoopBossSistersHold {

namespace {

unsigned Count(std::uint16_t players) { return static_cast<unsigned>(std::popcount(players)); }

}  // namespace

std::optional<std::size_t> IndexOf(std::string_view boss) {
    if (boss == "Enemy_DungeonBoss_Koume") return 0;
    if (boss == "Enemy_DungeonBoss_Kotake") return 1;
    return std::nullopt;
}

bool Hold::Last(std::size_t sister) const {
    const Sister& other = sisters_[1 - sister];
    return other.actor != 0 && other.life <= 0;
}

bool Hold::Met(std::size_t sister) const {
    if (!on_ || Count(players_) < 2 || sisters_[sister].over) return true;
    if (Last(sister)) return (players_ & ~done_) == 0;
    return Count(done_) >= CoopBossGroup::Need(Count(players_), false);  // (who went down since stays counted)
}

void Hold::See(std::string_view boss, const Look& look, std::uint64_t now_ms) {
    const auto index = IndexOf(boss);
    if (!index) return;
    std::lock_guard lock(mutex_);
    Sister& s = sisters_[*index];
    if (s.actor != look.actor) {
        s = Sister{};
        s.actor = look.actor;
        Sister& other = sisters_[1 - *index];
        const bool same_fight = other.seen_ms != 0 && now_ms - other.seen_ms <= kSameFightMs && other.life < other.max;
        if (look.life >= look.max && !same_fight) {
            // The fight begins again (a wipe, a new visit): the other sister's reading is the old fight's too.
            if (other.life < other.max) other = Sister{};
            done_ = 0;
            said_done_ = 0;
            said_last_ = false;
            on_ = false;
        }
    }
    s.seen_ms = now_ms;
    s.life = look.life;
    s.max = look.max;
    s.ours = look.ours;
    on_ = on_ || look.on;
    players_ = look.players;
    if (s.life != 1 || !s.ours || Met(*index)) {
        s.low_ms = 0;
    } else if (s.low_ms == 0) {
        s.low_ms = now_ms;
    } else if (now_ms - std::max(s.low_ms, new_ms_) >= kIdleMs) {
        s.over = true;
    }
    const bool limited = s.ours && s.life > 0 && !Met(*index);
    guarded_[*index].store(limited ? s.actor : 0, std::memory_order_release);
    Say();
}

void Hold::Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms) {
    const auto index = IndexOf(boss);
    if (!index || player < 1 || player > 16) return;
    std::lock_guard lock(mutex_);
    const Sister& s = sisters_[*index];
    if (!took_life && (s.cut_ms == 0 || now_ms - s.cut_ms > kSwallowMs)) return;  // (an arrow, a slash: no beam)
    const auto bit = static_cast<std::uint16_t>(1u << (player - 1));
    if ((done_ & bit) != 0) return;
    done_ |= bit;
    new_ms_ = now_ms;
    Say();
}

std::int32_t Hold::Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, std::uint64_t now_ms) {
    if (actor == 0 || hurt <= 0) return hurt;
    std::lock_guard lock(mutex_);
    for (std::size_t i = 0; i < sisters_.size(); ++i) {
        Sister& s = sisters_[i];
        if (s.actor != actor || !s.ours || Met(i)) continue;
        const std::int32_t allowed = std::min(hurt, std::max(0, life - 1));
        if (allowed != hurt) s.cut_ms = now_ms;
        return allowed;
    }
    return hurt;
}

std::optional<coop::protocol::BossGroup> Hold::Out(std::string_view boss) const {
    const auto index = IndexOf(boss);
    if (!index) return std::nullopt;
    std::lock_guard lock(mutex_);
    if (!on_ || Count(players_) < 2 || sisters_[*index].actor == 0) return std::nullopt;
    coop::protocol::BossGroup out;
    out.opening = 1;
    out.done = done_;
    out.group = players_;
    if (Last(*index)) out.flags |= coop::protocol::BossGroup::kLast;
    if (!Met(*index)) out.flags |= coop::protocol::BossGroup::kTurns;
    return out;
}

void Hold::In(std::string_view boss, const coop::protocol::BossGroup& in) {
    const auto index = IndexOf(boss);
    if (!index) return;
    std::lock_guard lock(mutex_);
    Sister& other = sisters_[1 - *index];
    if (in.last() && other.actor == 0) other.actor = 1;  // (she fell before we came: never seen here, life 0)
    // (Both at full life: nobody has sent one back yet. A late sample of the fight before is not taken.)
    const auto hurt = [](const Sister& s) { return s.actor != 0 && (s.life < s.max || s.life <= 0); };
    if (!hurt(sisters_[0]) && !hurt(sisters_[1])) return;
    done_ |= in.done;  // (each sister may have an owner of her own: both counts are true)
}

void Hold::Say() {
    const bool one_fell = Last(0) || Last(1);
    if (!on_ || Count(players_) < 2 || done_ == 0 || (said_done_ == done_ && said_last_ == one_fell)) return;
    if (Last(0) && Last(1)) return;
    said_done_ = done_;
    said_last_ = one_fell;
    const unsigned need = CoopBossGroup::Need(Count(players_), one_fell);
    const unsigned have = one_fell ? Count(static_cast<std::uint16_t>(done_ & players_)) : Count(done_);
    if (need < 2 || have > need) return;
    lines_.push_back("Koume and Kotake: " + std::to_string(have) + "/" + std::to_string(need) +
                     (one_fell ? " (everyone must send a beam back)" : ""));
}

std::vector<std::string> Hold::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

void Hold::Forget() {
    std::lock_guard lock(mutex_);
    sisters_ = {};
    for (auto& g : guarded_) g.store(0, std::memory_order_release);
    on_ = false;
    players_ = done_ = said_done_ = 0;
    said_last_ = false;
    new_ms_ = 0;
    lines_.clear();
}

Hold& TheHold() {
    static Hold hold;
    return hold;
}

}  // namespace CoopBossSistersHold
