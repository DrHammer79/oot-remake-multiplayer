// SPDX-License-Identifier: GPL-3.0-or-later
//
// Momentum's rules (coop_rogue_momentum.h).
#include "coop_rogue_momentum.h"

namespace CoopRogueMomentum {

Move MoveOf(std::string_view command) {
    if (command == "Rolling") {
        return Move::roll;
    }
    if (command == "SideStep") {
        return Move::side_hop;
    }
    if (command == "BackFlip") {
        return Move::back_flip;
    }
    if (command == "CutJumpSt" || command == "CutJumpEd") {
        return Move::jump_strike;
    }
    return Move::none;
}

int Momentum::Step(const Feed& feed, const Nearest& nearest) {
    began_ = Move::none;
    counted_ = false;
    if (!feed.frozen && last_ms_ && feed.now_ms > *last_ms_) {
        clock_ += std::min(feed.now_ms - *last_ms_, kStepMostMs);
    }
    last_ms_ = feed.now_ms;
    if (feed.off) {
        level_ = 0;
        burst_until_ = 0;
        move_ = Move::none;
        frame_.reset();
        return level_;
    }
    if (feed.hits != 0) {
        const auto most = static_cast<std::uint32_t>(kTop);  // (more hits in a frame than levels: all)
        level_ = feed.hit_levels <= 0
                     ? 0
                     : std::max(0, level_ - feed.hit_levels * static_cast<int>(std::min(feed.hits, most)));
        burst_until_ = 0;
    }
    if (feed.frozen) {
        return level_;  // (what played stays known: the same roll after a menu is no new one)
    }
    if (feed.command) {
        const Move now = MoveOf(*feed.command);
        // Another move than the one that played, or the same one from its start again (a chained roll). A jump strike's
        // second command starts its frames anew: still the same strike.
        const bool again = now == move_ && now != Move::jump_strike && feed.frame && frame_ && *feed.frame < *frame_;
        if (now != Move::none && (now != move_ || again)) {
            began_ = now;
            if (!counted_at_ || clock_ - *counted_at_ >= kMoveGapMs) {
                if (const auto m = nearest ? nearest() : std::nullopt; m && *m <= kNearM) {
                    counted_ = true;
                    counted_at_ = clock_;
                    kept_at_ = clock_;
                    if (level_ < kTop && ++level_ == kTop) {
                        top_reached_ = true;
                        burst_until_ = clock_ + feed.burst_ms;
                    }
                }
            }
        }
        move_ = now;
        frame_ = feed.frame;
    }
    if (level_ == 0) {
        kept_at_ = clock_;
    } else if (clock_ - kept_at_ >= kDecayMs) {
        kept_at_ += kDecayMs;
        --level_;
    }
    return level_;
}

}  // namespace CoopRogueMomentum
