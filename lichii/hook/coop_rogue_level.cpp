// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage: the level rules (coop_rogue_level.h).
#include "coop_rogue_level.h"

#include <algorithm>

namespace CoopRogueLevel {

std::uint32_t BaseFor(int level) {
    const std::uint32_t l = static_cast<std::uint32_t>(std::max(level, 1) - 1);
    return 6 + 5 * l + (l * l) / 2;
}

std::uint32_t NeedFor(int level, int party) {
    const std::uint32_t p = static_cast<std::uint32_t>(std::clamp(party, 1, kMaxParty));
    return BaseFor(level) * (10 + 6 * (p - 1)) / 10;
}

int AddXp(Progress& p, std::uint32_t xp, int party_now) {
    int gained = 0;
    if (p.level < 1) p.level = 1;
    p.party = std::clamp(p.party, 1, kMaxParty);
    std::uint64_t have = static_cast<std::uint64_t>(p.xp_into) + xp;
    for (;;) {
        const std::uint32_t need = NeedFor(p.level, p.party);
        if (have < need) break;
        have -= need;
        ++p.level;
        ++gained;
        p.party = std::clamp(party_now, 1, kMaxParty);
    }
    p.xp_into = static_cast<std::uint32_t>(have);
    return gained;
}

std::uint64_t SplitMix64(std::uint64_t& state) {
    std::uint64_t z = (state += kGolden);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

std::uint64_t Seed(std::uint64_t run_seed, std::uint32_t player, int level, std::uint32_t reroll) {
    return run_seed ^ (static_cast<std::uint64_t>(player) * kGolden) ^
           (static_cast<std::uint64_t>(static_cast<std::uint32_t>(level)) << 8) ^ reroll;
}

int Me::Owned(std::uint8_t id) const {
    for (const auto& [i, l] : owned) {
        if (i == id) return l;
    }
    return 0;
}

namespace {

const Row* RowOf(std::span<const Row> table, std::uint8_t id) {
    for (const Row& r : table) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

int Used(const Me& me, std::span<const Row> table, Kind kind) {
    int n = 0;
    for (const auto& [id, level] : me.owned) {
        const Row* r = RowOf(table, id);
        if (r != nullptr && r->kind == kind && level > 0) ++n;
    }
    return n;
}

// Whether a combo row pairs `row` with another row I own.
bool PairsWithMine(const Row& row, const Me& me, std::span<const Row> table) {
    for (const Row& c : table) {
        if (c.kind != Kind::combo) continue;
        const std::uint8_t other = c.partner_a == row.id ? c.partner_b : c.partner_b == row.id ? c.partner_a : 0;
        if (other != 0 && other != row.id && me.Owned(other) > 0) return true;
    }
    return false;
}

}  // namespace

std::uint32_t Weight(const Row& row, const Me& me, std::span<const Row> table) {
    if (row.filler || (row.ages & me.age) == 0) return 0;
    const int have = me.Owned(row.id);
    if (row.kind == Kind::grant) {
        if (row.cap > 0 && have >= row.cap) return 0;
    } else if (have >= row.max_level) {
        return 0;
    }
    if (have == 0 && row.kind == Kind::weapon && Used(me, table, Kind::weapon) >= me.weapon_slots) return 0;
    if (have == 0 && row.kind == Kind::ability && Used(me, table, Kind::ability) >= me.ability_slots) return 0;
    if (row.kind == Kind::combo && (me.Owned(row.partner_a) == 0 || me.Owned(row.partner_b) == 0)) return 0;
    std::uint32_t w = 10;
    if (have > 0) w *= 2;
    if (PairsWithMine(row, me, table)) w *= 3;
    if (row.kind == Kind::grant && me.hearts_low) w *= 2;
    return w;
}

std::vector<Offer> Roll(std::uint64_t run_seed, std::uint32_t player, int level, std::uint32_t reroll, const Me& me,
                        std::span<const Row> table) {
    std::vector<Offer> pool;
    for (const Row& r : table) {
        if (const std::uint32_t w = Weight(r, me, table); w > 0) pool.push_back({r.id, w});
    }
    std::uint64_t state = Seed(run_seed, player, level, reroll);
    std::vector<Offer> out;
    while (static_cast<int>(out.size()) < kOffers && !pool.empty()) {
        std::uint64_t total = 0;
        for (const Offer& o : pool) total += o.weight;
        std::uint64_t at = SplitMix64(state) % total;
        std::size_t i = 0;
        for (; i + 1 < pool.size() && at >= pool[i].weight; ++i) at -= pool[i].weight;
        out.push_back(pool[i]);
        pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(i));
    }
    for (const Row& r : table) {
        if (static_cast<int>(out.size()) >= kOffers) break;
        if (r.filler && (r.ages & me.age) != 0) out.push_back({r.id, 0});
    }
    return out;
}

int AutoPick(std::span<const Offer> offers) {
    int best = -1;
    for (int i = 0; i < static_cast<int>(offers.size()); ++i) {
        if (best < 0 || offers[i].weight > offers[best].weight) best = i;
    }
    return best;
}

}  // namespace CoopRogueLevel
