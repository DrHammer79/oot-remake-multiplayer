// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_friend_frees.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace CoopFriendFrees {
namespace {

float Far(const Point& a, const Point& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

}  // namespace

bool Screams(std::string_view name) {
    return name == "Enemy_ReDead" || name == "Enemy_ReDead_AlwaysRespawn" || name == "Enemy_ReDead_ClimaxOnly" ||
           name == "Enemy_Gibdo";
}

bool Holds(std::string_view name) { return Screams(name) || name == "Enemy_DeadHand_Hand"; }

Rescue::Did Rescue::Walk(bool on, const std::vector<Holder>& holders, const std::optional<Point>& link, bool frozen,
                         std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    on_ = on;
    holders_ = holders;
    link_ = link;
    Did did;
    if (!on || !link) {
        screamer_ = freed_ms_ = freed_by_ = woke_ms_ = 0;
        return did;
    }
    if (!frozen) {
        screamer_ = 0;
    } else if (!Mercy(now_ms)) {
        if (screamer_ == 0) {
            const Holder* pick = nullptr;
            for (const Holder& h : holders_) {
                if (!h.screams || Far(h.at, *link) > kScreamM) continue;
                if (pick == nullptr || (h.shouting && !pick->shouting) ||
                    (h.shouting == pick->shouting && Far(h.at, *link) < Far(pick->at, *link))) {
                    pick = &h;
                }
            }
            if (pick != nullptr) {
                screamer_ = pick->address;
                screamer_life_ = pick->life;
            }
        } else {
            const auto h = std::find_if(holders_.begin(), holders_.end(),
                                        [this](const Holder& x) { return x.address == screamer_; });
            if (h != holders_.end() && h->life < screamer_life_) {
                freed_ms_ = now_ms;
                freed_by_ = h->address;
                screamer_ = woke_ms_ = 0;
            }
        }
    }
    if (frozen && Mercy(now_ms) && (woke_ms_ == 0 || now_ms - woke_ms_ >= kAgainMs)) {
        woke_ms_ = now_ms;
        did.wake = true;
    }
    did.freed_by = std::exchange(freed_by_, 0);
    return did;
}

bool Rescue::Grabs(std::uint64_t address) const {
    std::lock_guard lock(mutex_);
    return on_ && link_ && std::any_of(holders_.begin(), holders_.end(), [&](const Holder& h) {
               return h.address == address && h.ours && h.verb == kGrab && Far(h.at, *link_) <= kHoldM;
           });
}

void Rescue::Hit(std::uint64_t address, std::uint64_t now_ms) {
    if (!Grabs(address)) return;
    std::lock_guard lock(mutex_);
    if (Mercy(now_ms)) return;  // (more hits do not make it longer)
    freed_ms_ = now_ms;
    freed_by_ = address;
}

Ask Rescue::On(std::uint64_t bsa, std::int32_t verb, std::int32_t running, std::uint64_t now_ms) const {
    if (verb != kGrab || bsa == 0) return Ask::leave;
    std::lock_guard lock(mutex_);
    if (!Mercy(now_ms) || std::none_of(holders_.begin(), holders_.end(),
                                       [bsa](const Holder& h) { return h.bsa == bsa && h.ours; })) {
        return Ask::leave;
    }
    if (running != kGrab) return Ask::busy;
    return now_ms >= freed_ms_ + kLetGoMs ? Ask::wait : Ask::leave;
}

bool Rescue::Skips(std::int32_t link_verb, std::uint64_t now_ms) const {
    if (link_verb != kFrozen) return false;
    std::lock_guard lock(mutex_);
    return Mercy(now_ms);
}

void Rescue::Reset() { Walk(false, {}, std::nullopt, false, 0); }

Rescue& TheRescue() {
    static Rescue rescue;
    return rescue;
}

}  // namespace CoopFriendFrees
