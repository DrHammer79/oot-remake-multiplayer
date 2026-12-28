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

bool Hold::Met() const {
    if (!on_ || Count(players_) < 2) return true;
    if (step_ >= 2) return (players_ & ~done_) == 0;  // the last one: every player who counts, by player
    if (cuts_ >= kLetOffBeams) return true;
    return Count(done_) >= CoopBossGroup::Need(Count(players_), false);  // (who went down since stays counted)
}

void Hold::NextStep() {
    if (step_ != 1) return;
    step_ = 2;
    done_ = said_done_ = 0;
    cuts_ = 0;
    idle_.Restart();
    if (on_ && Count(players_) >= 2) {
        log_.push_back("sisters' last step: held at 1 life until every player up with a Mirror Shield has sent a beam "
                       "back (player mask " + std::to_string(players_) + ": " + who_ + ")");
    }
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
            cuts_ = 0;
            step_ = 1;
            on_ = false;
            idle_ = {};
        }
    }
    s.seen_ms = now_ms;
    s.life = look.life;
    s.max = look.max;
    s.ours = look.ours;
    on_ = on_ || look.on;
    const std::uint16_t before = players_;
    players_ = static_cast<std::uint16_t>(look.players | (look.paused & players_));
    who_ = look.who;
    if (on_ && players_ != before && ++who_lines_ <= 128) {
        log_.push_back("sisters: who counts changed (player mask " + std::to_string(players_) + ": " + who_ + ")");
    }
    if (Fallen(0) || Fallen(1)) NextStep();
    // The owner of a standing sister: once a beam has come back, the rest have 90 s of game time.
    const bool ours = (sisters_[0].ours && !Fallen(0)) || (sisters_[1].ours && !Fallen(1));
    if (idle_.Tick(now_ms, ours && !Met() && (done_ != 0 || cuts_ > 0), look.stopped)) {
        done_ |= players_;
        idle_.Restart();
        log_.push_back("sisters: 90 s with no new beam: the rest count as done (mask " + std::to_string(done_) + ")");
    }
    const bool limited = s.ours && s.life > 0 && !Met();
    guarded_[*index].store(limited ? s.actor : 0, std::memory_order_release);
    Say();
}

void Hold::Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms) {
    const auto index = IndexOf(boss);
    if (!index || player < 1 || player > 16) return;
    std::lock_guard lock(mutex_);
    const Sister& s = sisters_[*index];
    if (Fallen(*index)) return;  // (a beam that was still on its way)
    if (!took_life && (s.cut_ms == 0 || now_ms - s.cut_ms > kSwallowMs)) return;  // (an arrow, a slash: no beam)
    const auto bit = static_cast<std::uint16_t>(1u << (player - 1));
    if ((done_ & bit) != 0) return;
    done_ |= bit;
    cuts_ = 0;
    idle_.Restart();
    Say();
}

std::int32_t Hold::Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, std::uint64_t now_ms) {
    if (actor == 0 || hurt <= 0) return hurt;
    std::lock_guard lock(mutex_);
    for (std::size_t i = 0; i < sisters_.size(); ++i) {
        Sister& s = sisters_[i];
        if (s.actor != actor || !s.ours || Met()) continue;
        const std::int32_t allowed = std::min(hurt, std::max(0, life - 1));
        if (allowed != hurt) {
            if (s.cut_ms == 0 || now_ms - s.cut_ms > kOneBeamMs) ++cuts_;
            s.cut_ms = now_ms;
        }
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
    out.opening = step_;
    out.done = done_;
    out.group = players_;
    if (!Met()) out.flags |= coop::protocol::BossGroup::kTurns;
    return out;
}

void Hold::In(std::string_view boss, const coop::protocol::BossGroup& in) {
    const auto index = IndexOf(boss);
    if (!index || in.opening == 0) return;
    std::lock_guard lock(mutex_);
    Sister& other = sisters_[1 - *index];
    if (in.opening >= 2 && other.actor == 0) other.actor = 1;  // (she fell before we came: never seen here, life 0)
    // (Both at full life: nobody has sent one back yet. A late sample of the fight before is not taken.)
    const auto hurt = [](const Sister& s) { return s.actor != 0 && (s.life < s.max || s.life <= 0); };
    if (!hurt(sisters_[0]) && !hurt(sisters_[1])) return;
    if (in.opening >= 2) NextStep();
    if (in.opening != step_) return;  // (said before the first fell)
    done_ |= in.done;  // (each sister may have an owner of her own: both counts are true)
}

void Hold::Say() {
    if (!on_ || Count(players_) < 2 || done_ == said_done_ || (Fallen(0) && Fallen(1))) return;
    said_done_ = done_;
    const bool everyone = step_ >= 2;
    const unsigned need = everyone ? Count(players_) : CoopBossGroup::Need(Count(players_), false);
    const unsigned have = Count(everyone ? static_cast<std::uint16_t>(done_ & players_) : done_);
    if (need < 2 || have == 0 || have > need) return;
    lines_.push_back("Koume and Kotake: " + std::to_string(have) + "/" + std::to_string(need) +
                     (everyone ? " (everyone)" : ""));
    if (everyone) {
        if (auto todo = CoopBossGroup::StillToDo(static_cast<std::uint16_t>(players_ & ~done_))) lines_.push_back(*todo);
    }
}

std::vector<std::string> Hold::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

std::vector<std::string> Hold::TakeLog() {
    std::lock_guard lock(mutex_);
    return std::exchange(log_, {});
}

void Hold::Forget() {
    std::lock_guard lock(mutex_);
    sisters_ = {};
    for (auto& g : guarded_) g.store(0, std::memory_order_release);
    on_ = false;
    players_ = done_ = said_done_ = 0;
    cuts_ = 0;
    step_ = 1;
    idle_ = {};
    lines_.clear();
    log_.clear();
}

Hold& TheHold() {
    static Hold hold;
    return hold;
}

}  // namespace CoopBossSistersHold
