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
    if (eligible_ == 0) return true;  // nobody counts: the game's own way
    if (last_) return (eligible_ & ~done_) == 0;
    return Count(done_) >= CoopBossGroup::Need(Count(eligible_), false);
}

// With one player who counts and nothing landed, their first blast is the whole count: held all the same, and that
// blast completes it (Blast runs before Step).
bool Round::HeldLocked() const { return on_ && !down_ && !Met(); }

void Round::See(const Look& look, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    // Another body at full life: the fight begins again (Try Again, a new visit).
    if (actor_ != 0 && actor_ != look.actor && look.life >= look.max) {
        done_ = 0;
        round_ = 1;
        last_ = down_ = on_ = false;
        said_ = 0;
        met_ms_ = 0;
    }
    actor_ = look.actor;
    ours_ = look.ours;
    on_ = on_ || look.on;
    eligible_ = look.eligible;
    const bool got_up = down_ && !look.down;
    down_ = look.down;
    if (got_up && look.ours && look.life > 0) {  // (a copy takes the owner's new round by In)
        done_ = 0;
        round_ = static_cast<std::uint8_t>(round_ == 255 ? 1 : round_ + 1);
        last_ = look.life <= kLastLife;
    }
    if (on_ && !log_on_) {
        log_on_ = true;
        log_.push_back("Twinrova: her fall waits for half of the players with a Mirror Shield to land a blast, all of "
                       "them in the last round (player mask " + std::to_string(eligible_) + ")");
    }
    const bool full = look.ours && on_ && !down_ && look.life > 0 && done_ != 0 && eligible_ != 0 && Met();
    if (!full) {
        met_ms_ = 0;
    } else if (met_ms_ == 0) {
        met_ms_ = now_ms;
    }
    Say();
}

void Round::Blast(std::uint8_t player) {
    if (player < 1 || player > 16) return;
    std::lock_guard lock(mutex_);
    if (!on_ || down_) return;
    done_ |= static_cast<std::uint16_t>(1u << (player - 1));
    Say();
}

bool Round::Held() const {
    std::lock_guard lock(mutex_);
    return HeldLocked();
}

std::int32_t Round::Step(std::int32_t life, std::int32_t hurt) const {
    std::lock_guard lock(mutex_);
    if (!on_ || down_ || hurt <= 0) return hurt;  // (down: the limit per down rules)
    if (!Met()) return 0;
    return done_ != 0 ? std::min(hurt, std::max(0, life - 1)) : hurt;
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
    round_ = 1;
    last_ = down_ = ours_ = on_ = log_on_ = false;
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
