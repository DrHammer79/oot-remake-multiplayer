// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage (code prefix rogue): the level rules (reports/design-rogue-levelup.md section 4.0; phase P0).
// Pure: no game memory, no emulator code; tests/lichii/rogue_level_test.cpp.
//  - The curve: to leave level L (from 1) a party needs base(L) = 6 + 5(L-1) + (L-1)(L-1)/2 XP (integer division),
//    times the party: need = base x (10 + 6(p-1)) / 10, p = the players in the run when the level began (1..16).
//    Overflow XP carries; several levels can fall due at once (the pick queue takes one pick per level).
//  - The roll: MY game rolls MY offers: rng = SplitMix64(run_seed ^ player x 0x9E3779B97F4A7C15 ^ level << 8 ^ reroll).
//    Eligible rows: level below max; a NEW weapon/ability needs a free slot of its kind; my age in the row's ages; a
//    grant not at its cap. Weight 10; x2 owned (an upgrade); x3 when a combo row pairs it with a row I own; grant rows
//    x2 while my hearts are at or below half. Three distinct rows without replacement; fewer than three eligible: the
//    fillers (heart refill, magic refill, ammo refill: the table's filler rows in table order) fill the rest.
//  - Auto-pick at timer 0: the offer with the highest weight, ties the first.
// The table rows here are a VIEW (ids and rules only): the one table (coop_rogue_arsenal.h kRows, plus the grant rows
// of phase 3) is turned into it by the phase that wires real level-ups (P1). P0 decisions inside the design's mechanism:
//  - filler rows are never drawn by weight, only used to fill (they are "always eligible", so drawing them would crowd
//    out real offers);
//  - a combo row is eligible only while I own both partners (a combo of rows I do not have gives nothing).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace CoopRogueLevel {

inline constexpr int kMaxParty = 16;
inline constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ull;
inline constexpr int kOffers = 3;
inline constexpr int kDefaultWeaponSlots = 4, kDefaultAbilitySlots = 4;

// XP needed to leave level `level` (1..; below 1 counts as 1) with `party` players (clamped 1..kMaxParty).
std::uint32_t BaseFor(int level);
std::uint32_t NeedFor(int level, int party);

// The party's level progress (host side in P1; pure here).
struct Progress {
    int level = 1;
    std::uint32_t xp_into = 0;   // XP into this level
    int party = 1;               // players when this level began
};
// Adds `xp`; returns the levels gained (each one a pick due). `party_now` is taken for every level that begins here.
int AddXp(Progress& p, std::uint32_t xp, int party_now);

std::uint64_t SplitMix64(std::uint64_t& state);
std::uint64_t Seed(std::uint64_t run_seed, std::uint32_t player, int level, std::uint32_t reroll);

enum class Kind : std::uint8_t { weapon, ability, upgrade, combo, grant };
inline constexpr std::uint8_t kAgeChild = 1, kAgeAdult = 2, kAgesBoth = 3;

struct Row {
    std::uint8_t id = 0;
    Kind kind = Kind::weapon;
    int max_level = 1;
    std::uint8_t ages = kAgesBoth;
    int cap = 0;                     // grant: how many times it can be taken (0: no cap)
    std::uint8_t partner_a = 0, partner_b = 0;   // combo only (row ids)
    bool filler = false;             // heart / magic / ammo refill: only fills a short roll
    std::string_view name;
};

// What my game knows of me (P1 fills it from the run's state).
struct Me {
    std::uint8_t age = kAgeChild;    // kAgeChild or kAgeAdult
    std::vector<std::pair<std::uint8_t, int>> owned;   // (row id, level or times taken)
    int weapon_slots = kDefaultWeaponSlots, ability_slots = kDefaultAbilitySlots;
    bool hearts_low = false;         // at or below half
    int Owned(std::uint8_t id) const;
};

struct Offer {
    std::uint8_t id = 0;
    std::uint32_t weight = 0;        // 0 for a filler
    bool operator==(const Offer&) const = default;
};

// The weight of a row for me (0: not eligible). Fillers: 0 (never drawn).
std::uint32_t Weight(const Row& row, const Me& me, std::span<const Row> table);
// Three offers (fewer only when the table has too few rows and fillers).
std::vector<Offer> Roll(std::uint64_t run_seed, std::uint32_t player, int level, std::uint32_t reroll, const Me& me,
                        std::span<const Row> table);
// The auto-pick at timer 0: index of the highest weight, ties the first; -1 for none.
int AutoPick(std::span<const Offer> offers);

}  // namespace CoopRogueLevel
