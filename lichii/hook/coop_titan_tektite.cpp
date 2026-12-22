// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_titan_tektite.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "coop_fairy.h"

namespace CoopTitanTektite {
namespace {
// The block: the node, its context, the holder of the actor, the value (each read at one offset only, none shared).
constexpr std::uint64_t kContext = 0x30, kValue = 0x40, kHolder = 0x48;
constexpr std::uint64_t kBlockSize = kHolder + addr::kHolderActor + 0x10;
}  // namespace

std::vector<Growth> Table::Walk(const std::vector<Tektite>& all, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    std::vector<Growth> out;
    tiers_.clear();
    std::erase_if(grew_, [&](const auto& g) {
        return std::none_of(all.begin(), all.end(), [&](const Tektite& t) { return t.ours && t.id == g.first; });
    });
    for (const Tektite& t : all) {
        if (Grown(t.most)) {
            tiers_[t.actor] = TierOf(t.life);
        }
        if (!t.ours || !t.on || t.nearest_m > kGrowM) {
            continue;
        }
        if (!Grown(t.most)) {
            Grew& g = grew_[t.id];
            if (t.most > 0 && t.most < kMostLife && g.tries < kMostTries &&
                (g.tries == 0 || now_ms - g.ms >= kMostCheckMs)) {
                ++g.tries;
                g.ms = now_ms;
                out.push_back({t.actor, kMostLife, std::max(kStartLife, t.life)});
                notes_.push_back("a Titan now: life " + std::to_string(t.life) + " of " + std::to_string(t.most) +
                                 " to " + std::to_string(kStartLife) + " of " + std::to_string(kMostLife));
            }
            continue;
        }
        const auto [grew, taken_over] = grew_.emplace(t.id, Grew{now_ms, 0});  // (handed to us: a whole wait first)
        if (taken_over || now_ms - grew->second.ms < kGrowMs) {
            continue;
        }
        grew->second.ms = now_ms;
        const std::int32_t life = std::min(kMostLife, t.life + kGrowLife);
        if (life > t.life) {
            out.push_back({t.actor, 0, life});
            notes_.push_back("grows: life " + std::to_string(t.life) + " to " + std::to_string(life));
        }
    }
    return out;
}

int Table::DamagePct(std::uint64_t actor) const {
    std::lock_guard lock(mutex_);
    const auto it = tiers_.find(actor);
    return it == tiers_.end() ? 100 : kDamagePct[it->second];
}

std::optional<CoopPuppet::Call> Table::Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                            std::uint64_t main) {
    std::lock_guard lock(mutex_);
    if (after_call && asked_block_) {
        asked_block_ = false;
        block_ = result;
        failed_ = result == 0;
        if (failed_) {
            notes_.push_back("the game's malloc gave nothing: no sizes");
        }
    }
    if (!after_call) {
        frame_.clear();
        for (const auto& [actor, tier] : tiers_) {
            frame_.push_back(actor);
        }
    }
    if (failed_ || main == 0 || frame_.empty()) {
        return std::nullopt;
    }
    if (block_ == 0) {
        if (after_call) {
            return std::nullopt;
        }
        asked_block_ = true;
        CoopPuppet::Call c;
        c.function = main + addr::kMalloc;
        c.x[0] = kBlockSize;
        return c;
    }
    return Next(guest, main);
}

std::optional<CoopPuppet::Call> Table::Next(CoopPuppet::Guest& guest, std::uint64_t main) {
    while (!frame_.empty()) {
        const std::uint64_t actor = frame_.back();
        frame_.pop_back();
        const auto tier = tiers_.find(actor);
        float now = 0.0f;
        if (tier == tiers_.end() || !CoopFairy::ActorPresent(guest, actor) ||
            !guest.Read(actor + addr::kActorScale, &now, sizeof now) || !(now > 0.0f) || now > 100.0f) {
            continue;
        }
        const float want = kSizes[tier->second];
        if (std::abs(want - now) < 0.001f) {
            continue;
        }
        const float step = kEaseStep * std::max(1.0f, now);
        const float size = now < want ? std::min(want, now + step) : std::max(want, now - step);
        const std::uint64_t context = block_ + kContext, holder = block_ + kHolder, value = block_ + kValue;
        if (!guest.Write(block_ + addr::kNodeContext, &context, sizeof context) ||
            !guest.Write(block_ + addr::kNodeValue, &value, sizeof value) ||
            !guest.Write(context + addr::kContextHolder, &holder, sizeof holder) ||
            !guest.Write(holder + addr::kHolderActor, &actor, sizeof actor) ||
            !guest.Write(value, &size, sizeof size)) {
            continue;
        }
        CoopPuppet::Call c;
        c.function = main + addr::kChangeScale;
        c.x[0] = block_;
        return c;
    }
    return std::nullopt;
}

std::vector<std::string> Table::TakeNotes() {
    std::lock_guard lock(mutex_);
    return std::exchange(notes_, {});
}

void Table::Reset() {  // (the block is kept: a call may be on its way)
    std::lock_guard lock(mutex_);
    grew_.clear();
    tiers_.clear();
    frame_.clear();
}

Table& TheTable() {
    static Table t;
    return t;
}

}  // namespace CoopTitanTektite
