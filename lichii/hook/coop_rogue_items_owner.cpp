// SPDX-License-Identifier: GPL-3.0-or-later
//
// COND in the enemy owner's game (coop_rogue_items_owner.h, design-rogue-item-upgrades-0144 P2).
#include "coop_rogue_items_owner.h"

#include <chrono>
#include <deque>
#include <mutex>

namespace CoopRogueItemsOwner {
namespace {

namespace ri = CoopRogueItems;
namespace ra = CoopRogueArsenal;

constexpr std::uint8_t kCauseSword = 1, kCauseHammer = 11, kCauseMagic = 12;

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

struct Queue {
    std::mutex mutex;
    std::deque<Due> due;
};
Queue& TheQueue() {
    static Queue q;
    return q;
}

}  // namespace

void Note(std::uint8_t player, std::uint8_t cause, std::uint64_t actor, bool ours, std::string_view of) {
    const ra::Row* made = of.empty() ? nullptr : ra::Find(of);
    const bool item = cause != 0 && cause <= kCauseMagic && ri::ItemOfCause(cause) != ri::Item::none;
    if (actor == 0 || (made != nullptr ? !ours || cause != 0 : !item)) return;
    Queue& q = TheQueue();
    std::lock_guard lock(q.mutex);
    if (q.due.size() >= kMaxDue) q.due.pop_front();
    q.due.push_back(Due{player, cause, actor, SteadyMs(), ours, made != nullptr ? made->id : std::string_view{}});
}

bool Pending() {
    Queue& q = TheQueue();
    std::lock_guard lock(q.mutex);
    return !q.due.empty();
}

std::vector<Due> Take(std::uint64_t now_ms) {
    Queue& q = TheQueue();
    std::lock_guard lock(q.mutex);
    std::vector<Due> out;
    for (const Due& d : q.due) {
        if (now_ms < d.at_ms || now_ms - d.at_ms <= kDueKeepMs) out.push_back(d);
    }
    q.due.clear();
    return out;
}

void Clear() {
    Queue& q = TheQueue();
    std::lock_guard lock(q.mutex);
    q.due.clear();
}

std::uint8_t WireCause(const ri::Hit& h, ri::Item item) {
    if (item == ri::Item::none) return 0;
    if (h.shot_cause) return *h.shot_cause;
    if (!h.by_our_link) return 0;
    if (item == ri::Item::sword) return kCauseSword;
    if (item == ri::Item::hammer) return kCauseHammer;
    return 0;   // (the stick: no DamageCause of its own)
}

bool HasCond(std::span<const ri::Owned> owned, ri::Item item, std::uint32_t weapon, std::string_view of) {
    for (const ri::Owned& o : ri::Effects(owned, item, weapon, of)) {
        if (o.row->on_hit.block == ra::HitBlock::cond && !o.row->on_hit.on_attacker) return true;
    }
    return false;
}

std::vector<ri::Owned> OwnedOf(const CoopRogueLevel::Picks& picks) {
    std::vector<ri::Owned> out;
    for (const auto& [id, level] : picks.rows) {
        const std::string_view name = CoopRogueLevel::ArsenalId(id);
        const ra::Row* row = name.empty() ? nullptr : ra::Find(name);
        if (row == nullptr || row->kind != ra::Kind::item || !row->live) continue;
        out.push_back(ri::Owned{row, ra::ClampLevel(*row, level)});
    }
    return out;
}

std::vector<ri::Strike::Cond> Conds(std::span<const ri::Owned> owned, std::uint8_t cause, std::uint64_t seed,
                                    std::string_view of) {
    const ri::Item item = !of.empty() ? ri::Item::effect : ri::ItemOfCause(cause);
    std::vector<ri::Strike::Cond> out;
    if (item == ri::Item::none) return out;
    const std::uint32_t weapon = item == ri::Item::hammer ? ri::kWeaponHammer : ri::kWeaponNone;
    for (const ri::Strike::Cond& c : ri::Plan(owned, item, ri::Blow{weapon, 0, of}, seed).conds) {
        if (!c.row->on_hit.on_attacker) out.push_back(c);
    }
    return out;
}

}  // namespace CoopRogueItemsOwner
