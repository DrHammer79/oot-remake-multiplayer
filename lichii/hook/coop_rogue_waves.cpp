// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the wave rules (coop_rogue_waves.h).
#include "coop_rogue_waves.h"

#include <algorithm>
#include <cctype>

namespace CoopRogueWaves {

namespace {

bool SameNoCase(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

}  // namespace

const KindRow* FindKind(std::string_view name) {
    constexpr std::string_view kPrefix = "Enemy_";
    for (const KindRow& k : kKinds) {
        if (SameNoCase(name, k.actor) || SameNoCase(name, k.actor.substr(kPrefix.size()))) {
            return &k;
        }
    }
    return nullptr;
}

unsigned Budget(unsigned wave, unsigned players) {
    const unsigned w = std::max(1u, wave);
    const unsigned p = std::max(1u, players);
    // (6 + 2 w) is even, so (6 + 2 w)(p + 1) / 2 is exact: the round() of the design's formula.
    return (6 + 2 * w) * (p + 1) / 2;
}

std::uint64_t SplitMix64(std::uint64_t& state) {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

std::vector<Make> Plan(std::uint64_t seed, unsigned wave, unsigned players) {
    const unsigned w = std::max(1u, wave);
    std::uint64_t rng = seed ^ (static_cast<std::uint64_t>(w) * 0x9E3779B97F4A7C15ull);
    unsigned left = Budget(w, players);
    std::vector<Make> out;
    std::vector<std::uint8_t> fits;
    for (;;) {
        fits.clear();
        for (std::size_t i = 0; i < kKinds.size(); ++i) {
            const KindRow& k = kKinds[i];
            if (k.phase == 1 && k.first_wave <= w && k.cost <= left) {
                fits.push_back(static_cast<std::uint8_t>(i));
            }
        }
        if (fits.empty()) {
            return out;
        }
        const std::uint8_t pick = fits[SplitMix64(rng) % fits.size()];
        out.push_back({pick, false});
        left -= kKinds[pick].cost;
    }
}

unsigned LifePct(unsigned wave) {
    const unsigned w = std::max(1u, wave);
    return std::min(100 + kWaveRules.life_step_pct * (w - 1), kWaveRules.life_most_pct);
}

unsigned DamagePct(unsigned wave) {
    const unsigned w = std::max(1u, wave);
    return std::min(100 + kWaveRules.damage_step_pct * (w - 1), kWaveRules.damage_most_pct);
}

unsigned XpOf(const KindRow& kind, bool elite) {
    if (kind.tier == Tier::champion) {
        return kind.cost * kWaveRules.champion_xp;
    }
    return kind.cost * (elite ? kWaveRules.elite_xp : 1u);
}

}  // namespace CoopRogueWaves
