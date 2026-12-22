// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_blast_keese.h"

#include <algorithm>
#include <utility>

namespace CoopBlastKeese {
namespace {
constexpr CoopColors::Rgba kRed{1.0f, 0.0f, 0.0f, 1.0f};  // the game's own red hit flash
constexpr CoopColors::Rgba kNone{0.0f, 0.0f, 0.0f, 0.0f};
}  // namespace

bool Takes(std::string_view name, std::uint64_t placement) {
    return name == "Enemy_Keese" && std::find(kPlaced.begin(), kPlaced.end(), placement) != kPlaced.end();
}

std::vector<Blast> Table::Walk(const std::vector<Keese>& all, const std::map<std::uint64_t, std::uint64_t>& live,
                               std::uint64_t key_bit, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    std::erase_if(fuses_, [&](const auto& f) {
        return std::none_of(all.begin(), all.end(), [&](const Keese& k) { return k.id == f.first; });
    });
    looks_.clear();
    for (const Keese& k : all) {
        auto fuse = fuses_.find(k.id);
        if (fuse == fuses_.end() && k.on && k.nearest_m <= kArmM) {
            fuse = fuses_.emplace(k.id, Fuse{now_ms, false, false}).first;
            notes_.push_back("lit: a player within " + std::to_string(static_cast<int>(kArmM)) + " m");
        }
        if (fuse != fuses_.end() && fuse->second.blown && k.ours && !fuse->second.ours) {
            fuse->second = {now_ms, false, false};  // (its old owner made no bomb: a whole fuse, with its warning)
        }
        bool red = false;
        if (fuse != fuses_.end() && !fuse->second.blown) {  // (lit, it goes off wherever the players run)
            const std::uint64_t burnt = now_ms - fuse->second.lit_ms;
            if (burnt >= kFuseMs) {
                fuse->second.blown = true;
                fuse->second.ours = k.ours;
                if (k.ours) {
                    asked_.emplace(key_bit | ++next_key_, Asked{k.at, now_ms, false});
                    notes_.push_back("goes off");
                }
            } else {
                red = burnt % kFlashMs < kFlashMs / 2;
            }
        }
        looks_[k.actor] = red;
    }
    std::vector<Blast> out;
    for (auto it = asked_.begin(); it != asked_.end();) {
        Asked& a = it->second;
        const auto actor = live.find(it->first);
        const bool there = actor != live.end() && actor->second != 0;
        if ((a.made && !there) || now_ms - a.asked_ms >= kBlastWaitMs) {
            notes_.push_back(a.made && !there ? "its bomb went off" : "its bomb was not made or blown in time: let go");
            it = asked_.erase(it);
            continue;
        }
        a.made = a.made || there;
        out.push_back({it->first, a.at, a.made});
        ++it;
    }
    return out;
}

void Table::Step(CoopPuppet::Guest& guest) {
    std::lock_guard lock(mutex_);
    std::erase_if(shown_, [&](std::uint64_t actor) { return !looks_.contains(actor); });  // (gone: never touched again)
    for (const auto& [actor, red] : looks_) {
        if (red) {
            CoopColors::Apply(guest, actor, kRed);
            shown_.insert(actor);
        } else if (shown_.erase(actor) != 0) {
            const auto hurt = CoopColors::ReadHurt(guest, actor);
            if (hurt && hurt->colour == kRed) {
                CoopColors::Apply(guest, actor, kNone);
            }
        }
    }
}

bool Table::Red(std::uint64_t actor) const {
    std::lock_guard lock(mutex_);
    const auto it = looks_.find(actor);
    return it != looks_.end() && it->second;
}

std::vector<std::string> Table::TakeNotes() {
    std::lock_guard lock(mutex_);
    return std::exchange(notes_, {});
}

void Table::Reset() {
    std::lock_guard lock(mutex_);
    fuses_.clear();
    asked_.clear();
    looks_.clear();
    shown_.clear();
}

Table& TheTable() {
    static Table t;
    return t;
}

}  // namespace CoopBlastKeese
