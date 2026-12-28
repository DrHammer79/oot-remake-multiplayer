// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_blast.h"

#include <algorithm>
#include <bit>
#include <utility>

#include "coop_boss_group.h"

namespace CoopBossBlast {

namespace {

unsigned Count(std::uint16_t players) { return static_cast<unsigned>(std::popcount(players)); }

}  // namespace

bool Round::Met() const {
    if (Count(eligible_) < 2) return true;  // fewer than two count: the game's own way
    if (last_) return (eligible_ & ~done_) == 0;
    return Count(done_) >= CoopBossGroup::Need(Count(eligible_), false);
}

// With one player who counts and nothing landed, their first blast is the whole count: held all the same, and that
// blast completes it (Blast runs before Step).
bool Round::FiredLately(std::size_t index, std::uint64_t now_ms) const {
    return fired_[index] != 0 && now_ms - fired_[index] <= kFiredMs;
}

// The game asks for her fall as the hit lands, before the hit is counted: one short, with such a player's shot in the
// air, is not held.
bool Round::HeldLocked(std::uint64_t now_ms) const {
    if (!on_ || down_ || Met()) return false;
    const unsigned need = last_ ? Count(eligible_) : CoopBossGroup::Need(Count(eligible_), false);
    const unsigned have = Count(last_ ? static_cast<std::uint16_t>(done_ & eligible_) : done_);
    if (have + 1 < need) return true;
    for (std::uint8_t p = 1; p <= 16; ++p) {
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << (p - 1));
        if ((eligible_ & ~done_ & bit) != 0 && FiredLately(p == self_ ? 0 : p, now_ms)) return false;
    }
    return true;
}

void Round::Fired(std::uint8_t player, std::uint64_t now_ms) {
    if (player > 16) return;
    std::lock_guard lock(mutex_);
    fired_[player] = now_ms;
}

void Round::See(const Look& look, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    // Another body at full life: the fight begins again (Try Again, a new visit).
    if (actor_ != 0 && actor_ != look.actor && look.life >= look.max) {
        done_ = 0;
        round_ = 1;
        last_ = down_ = on_ = tried_ = false;
        idle_ = {};
        said_ = 0;
        met_ms_ = 0;
    }
    const bool was_met = Met();
    const auto eligible = static_cast<std::uint16_t>(look.eligible | (look.paused & eligible_));
    const bool shrank = (eligible_ & ~eligible) != 0;
    const bool changed = eligible_ != eligible;
    who_ = look.who;
    actor_ = look.actor;
    ours_ = look.ours;
    self_ = look.self;
    on_ = on_ || look.on;
    eligible_ = eligible;
    const bool got_up = down_ && !look.down;
    down_ = look.down;
    if (got_up && look.ours && look.life > 0) {  // (a copy takes the owner's new round by In)
        done_ = 0;
        round_ = static_cast<std::uint8_t>(round_ == 255 ? 1 : round_ + 1);
        last_ = look.life <= kLastLife;
        tried_ = false;
        idle_.Restart();
    }
    if (on_ && !log_on_) {
        log_on_ = true;
        log_.push_back("Twinrova: her fall waits for half of the players with a Mirror Shield to land a blast, all of "
                       "them in the last round (player mask " + std::to_string(eligible_) + ": " + who_ + ")");
    } else if (on_ && changed && ++who_lines_ <= 128) {
        log_.push_back("Twinrova: who counts changed (player mask " + std::to_string(eligible_) + ": " + who_ + ")");
    }
    const bool waiting = look.ours && on_ && !down_ && look.life > 0 && !Met() && (tried_ || done_ != 0);
    const bool expired = idle_.Tick(now_ms, waiting, look.stopped);
    if (expired) {
        done_ |= eligible_;
        idle_.Restart();
        log_.push_back("Twinrova: 90 s with no new blast: the rest count as done (mask " + std::to_string(done_) + ")");
    }
    const bool full = look.ours && on_ && !down_ && look.life > 0 && done_ != 0 && eligible_ != 0 && Met();
    if (!full) {
        met_ms_ = 0;
    } else if (expired || (shrank && !was_met)) {
        met_ms_ = now_ms - kFallGraceMs;  // the last one waited for dropped out: her fall is asked now
    } else if (met_ms_ == 0) {
        met_ms_ = now_ms;
    }
    Say();
}

void Round::BlastLocked(std::uint8_t player, std::uint64_t now_ms) {
    if (!on_ || down_ || player < 1 || player > 16) return;
    const std::size_t index = player == self_ ? 0 : player;
    if (!FiredLately(index, now_ms)) return;
    fired_[index] = 0;
    tried_ = true;
    const auto bit = static_cast<std::uint16_t>(1u << (player - 1));
    if ((done_ & bit) == 0) {
        done_ |= bit;
        idle_.Restart();
        log_.push_back("Twinrova: P" + std::to_string(player) + "'s blast counts (landed mask " +
                       std::to_string(done_) + ", of " + std::to_string(eligible_) + ": " + who_ + ")");
    }
    Say();
}

void Round::Blast(std::uint8_t player, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    BlastLocked(player, now_ms);
}

bool Round::Held(std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    return HeldLocked(now_ms);
}

bool Round::Up() const {
    std::lock_guard lock(mutex_);
    return on_ && !down_ && Count(eligible_) >= 2;
}

bool Round::HoldFall(std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    const bool held = HeldLocked(now_ms);
    tried_ = tried_ || held;
    return held;
}

std::int32_t Round::Step(std::int32_t life, std::int32_t hurt, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (!on_ || down_ || hurt <= 0) return hurt;  // (down: the limit per down rules)
    if (HeldLocked(now_ms)) {
        tried_ = true;  // (a blast nobody is credited for starts the clock too)
        return 0;
    }
    return done_ != 0 ? std::min(hurt, std::max(0, life - 1)) : hurt;
}

std::uint64_t Round::Guarded() const {
    std::lock_guard lock(mutex_);
    return on_ && ours_ && !down_ ? actor_ : 0;
}

bool Round::TakeFall(std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (met_ms_ == 0 || now_ms - met_ms_ < kFallGraceMs) return false;
    met_ms_ = now_ms;
    return true;
}

std::optional<coop::protocol::BossGroup> Round::Out() const {
    std::lock_guard lock(mutex_);
    if (!on_ || actor_ == 0) return std::nullopt;
    coop::protocol::BossGroup out;
    out.flags = last_ ? coop::protocol::BossGroup::kLast : 0;
    out.opening = round_;
    out.done = done_;
    out.group = eligible_;
    return out;
}

void Round::In(const coop::protocol::BossGroup& in) {
    std::lock_guard lock(mutex_);
    if (in.opening == 0 || ours_) return;
    round_ = in.opening;
    done_ = in.done;
    eligible_ = in.group;  // (our next See puts our own reading back)
    last_ = in.last();
    Say();
}

void Round::Say() {
    const std::uint32_t now = (std::uint32_t{round_} << 16) | done_;
    if (!on_ || now == said_) return;
    said_ = now;
    const unsigned need = last_ ? Count(eligible_) : CoopBossGroup::Need(Count(eligible_), false);
    const unsigned have = Count(last_ ? static_cast<std::uint16_t>(done_ & eligible_) : done_);
    if (need < 2 || have == 0 || have > need) return;
    lines_.push_back("Twinrova: " + std::to_string(have) + "/" + std::to_string(need) + (last_ ? " (everyone)" : ""));
    if (have == need) return;
    if (auto todo = CoopBossGroup::StillToDo(static_cast<std::uint16_t>(eligible_ & ~done_))) lines_.push_back(*todo);
}

std::vector<std::string> Round::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

std::vector<std::string> Round::TakeLog() {
    std::lock_guard lock(mutex_);
    return std::exchange(log_, {});
}

void Round::Forget() {
    std::lock_guard lock(mutex_);
    actor_ = 0;
    eligible_ = done_ = 0;
    fired_.fill(0);
    self_ = 0;
    round_ = 1;
    last_ = down_ = ours_ = on_ = log_on_ = tried_ = false;
    idle_ = {};
    met_ms_ = 0;
    said_ = 0;
    lines_.clear();
    log_.clear();
}

Round& TheRound() {
    static Round round;
    return round;
}

}  // namespace CoopBossBlast
