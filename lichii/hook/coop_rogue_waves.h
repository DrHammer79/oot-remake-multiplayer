// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage (code prefix rogue), the wave rules (coord reports/design-rogue-hordes.md section 3 and appendix
// A + B; P0 build-rogue-p0-spawn). Pure: no game, no emulator, no clock. One table of kinds (kKinds) and one of the
// wave numbers (kWaveRules); everything else is worked out from those two, the same in every game:
// - Budget(w, p) = round((6 + 2 w) x (1 + 0.5 (p - 1))).
// - Plan(seed, w, p): the make list of wave w, a splitmix64 stream of (seed ^ w x golden): pick uniformly among the
//   kinds whose first wave is <= w and whose cost fits what is left, until nothing fits. The list's order is the make
//   order (made_index counts into it).
// - LifePct / DamagePct of an enemy made in wave w, XpOf a kill.
// P0 only uses the kinds (the dev command "/rogue make <N> <kind>"); P1's director uses the rest.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace CoopRogueWaves {

enum class Tier : std::uint8_t { small, medium, heavy, champion };

// One row of appendix A. phase 1: a v1 kind; phase 2: added by P2 (build-rogue-elites-0144: the three medium kinds
// and the three champions). Plan uses both from first_wave on (InPlan); champions only as a champion wave's first.
struct KindRow {
    std::string_view actor;  // the game's actor name (Pack/Actor/<actor>.pack)
    std::uint16_t cost = 1;
    std::uint16_t first_wave = 1;
    Tier tier = Tier::small;
    float apart_m = 2.0f;  // ApartFor: the least distance to any other enemy or spot taken this pulse
    std::uint8_t phase = 1;
};

// Appendix A (design-rogue-hordes-appendix.md "A. Kinds"), in its order.
inline constexpr std::array<KindRow, 18> kKinds{{
    {"Enemy_Stalchild", 1, 1, Tier::small, 2.0f, 1},
    {"Enemy_BabyDodongo", 1, 1, Tier::small, 2.0f, 1},
    {"Enemy_Tektite_Red", 1, 2, Tier::small, 2.5f, 1},
    {"Enemy_Tektite_Blue", 2, 4, Tier::small, 2.5f, 1},
    {"Enemy_TorchSlug", 2, 3, Tier::medium, 2.5f, 1},
    {"Enemy_Moblin", 3, 3, Tier::medium, 3.5f, 1},
    {"Enemy_Wolfos", 3, 4, Tier::medium, 3.5f, 1},
    {"Enemy_Dodongo", 3, 5, Tier::medium, 3.5f, 1},
    {"Enemy_Gibdo", 3, 6, Tier::medium, 3.5f, 1},
    {"Enemy_Stalfos", 5, 6, Tier::heavy, 3.5f, 1},
    {"Enemy_Dinolfos", 5, 8, Tier::heavy, 3.5f, 1},
    {"Enemy_Wolfos_White", 4, 9, Tier::heavy, 3.5f, 1},
    {"Enemy_ReDead", 3, 7, Tier::medium, 2.5f, 2},
    {"Enemy_Freezard", 3, 8, Tier::medium, 2.5f, 2},
    {"Enemy_LikeLike", 3, 9, Tier::medium, 2.5f, 2},
    {"Enemy_IronKnuckle_Black", 10, 5, Tier::champion, 3.5f, 2},
    {"Enemy_IronKnuckle_Silver", 10, 10, Tier::champion, 3.5f, 2},
    {"Enemy_IronKnuckle_White", 10, 15, Tier::champion, 3.5f, 2},
}};

// Appendix B, the design numbers (tuned only here).
struct WaveRules {
    std::uint64_t wave_ms = 30'000;      // a wave's length; the clock never waits for kills (but a champion wave)
    std::uint64_t pulse_ms = 3'000;      // a run's pulse (P1; P0's dev command pulses every 500 ms)
    unsigned per_pulse = 4;              // asks a pulse (CoopSpawn::Director::kMaxCallsPerFrame)
    std::size_t live_cap = 18;           // kLiveCap until P0's table says more (Horde::kMostAlive)
    unsigned life_step_pct = 10;         // LifePct: +10 a wave
    unsigned life_most_pct = 500;        // protocol kMaxHpPct
    unsigned damage_step_pct = 5;        // DamagePct: +5 a wave
    unsigned damage_most_pct = 400;      // protocol kMaxDamagePct
    unsigned elite_xp = 5;               // XpOf an elite: cost x 5
    unsigned champion_xp = 3;            // a champion: cost x 3
};
inline constexpr WaveRules kWaveRules{};

// Whether Plan makes a row (phase 1 and P2's phase 2 rows).
inline constexpr bool InPlan(const KindRow& k) { return k.phase == 1 || k.phase == 2; }

// The row of an actor name ("Enemy_Moblin"), or of a P0 command's kind without the prefix ("Moblin"); any case.
const KindRow* FindKind(std::string_view name);

// Appendix B: round((6 + 2 w) x (1 + 0.5 (p - 1))); w and p below 1 count as 1.
unsigned Budget(unsigned wave, unsigned players);

struct Make {
    std::uint8_t kind = 0;  // index into kKinds
    bool elite = false;     // P2 (coop_rogue_elite.h): life x 3, damage x 1.5, cost x 3 of the budget, xp cost x 5
};
// The wave's make list (appendix B "Plan"); never over Budget (an elite counts cost x 3), never a kind before its
// first wave; a champion wave (CoopRogueElite::ChampionWave) opens with one champion, which no other entry is.
std::vector<Make> Plan(std::uint64_t seed, unsigned wave, unsigned players);

// splitmix64 (the stream Plan draws from).
std::uint64_t SplitMix64(std::uint64_t& state);

unsigned LifePct(unsigned wave);
unsigned DamagePct(unsigned wave);
unsigned XpOf(const KindRow& kind, bool elite);

}  // namespace CoopRogueWaves
