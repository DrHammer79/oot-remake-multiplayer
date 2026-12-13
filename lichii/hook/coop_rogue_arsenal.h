// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage (code prefix rogue): THE one table of every weapon, upgrade, ability and combo a run can give
// (design-rogue-arsenal section 2 "The ONE mechanism", appendix A1 row shape). Each row is performed by the Effect
// Runner (coop_rogue_effects.h) with exactly one of four blocks out of the game's own things:
//   make   - the game's own actor made by name at a place (requestCreateActorAsync, main+0x372a70); set_off: its life
//            set to 0 on its first live frame, so the game runs its own explosion (docs/spawns.md "Item_Bomb")
//   key    - a named effect / sound key started on our Link's own users (P1a)
//   scale  - a percent on the Life step's sum of a hit whose attacker is ours (P1a)
//   vitals - Link's Life / magic records (P1a)
// Levels change count, cooldown and the hit percent; damage is only ever the game's own hit.
//
// Every number here is a CHOICE of the design's appendix (a balance number), never a game value.
// P0a (build-rogue-p0-effect): ONE live row, bomb_bloom. P0b (build-rogue-arsenal-p0b): the next make rows
// (megaton_tremor, dins_ember, nut_burst, chu_pack) as TRIAL rows: the dev command fires them so their logs prove or
// drop design N1 / N2; a row whose proof fails is marked not in v1 here (trial off, live off). The pick screen, levels
// from play, upgrades and combos come with their own phases. No emulator code: tests/lichii/rogue_arsenal_test.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace CoopRogueArsenal {

enum class Kind : std::uint8_t { weapon, ability, upgrade, combo };
enum class Block : std::uint8_t { make, key, scale, vitals };
enum class Ages : std::uint8_t { child, adult, both };
// make: where a fire's actors go (CoopRogueEffects::Orders).
//   at_foe     - 1.5 m in front of the nearest enemies (no enemy within 12 m: 2 m ahead of Link)
//   at_link    - on Link's feet (the k-th one stagger_ms later)
//   ring       - evenly round Link, 2 m out, the first one ahead of him
//   toward_foe - 1 m from Link toward the nearest enemies (else ahead), turned to face it
enum class Aim : std::uint8_t { at_foe, at_link, ring, toward_foe };

inline constexpr int kMaxLevel = 5;
using Levels = std::array<std::uint32_t, kMaxLevel>;

// Appendix A1: {id, kind, max_level, block, actor or key, cooldown_ms[5], count[5], radius_dm[5], pct[5], partner_a,
// partner_b, ages, proven}.
struct Row {
    std::string_view id;
    std::string_view name;  // shown to players (English; through coop_i18n once a screen shows it)
    Kind kind = Kind::weapon;
    int max_level = kMaxLevel;  // combo: 1
    Block block = Block::make;
    std::string_view thing;  // make: the actor's name; key: the key
    bool set_off = false;    // make: life 0 on its first live frame (the game's own explosion)
    Levels cooldown_ms{};
    Levels count{};
    Levels radius_dm{};  // 0: the made actor's own reach (attribution by the hit record's attacker only)
    Levels pct{};        // the hit percent of the made actor's own hit (100: the game's hit as it is)
    std::string_view partner_a;  // combo only
    std::string_view partner_b;
    Ages ages = Ages::both;
    bool live = false;        // the Runner may arm it (its proof column has no open N-line)
    std::string_view proof;   // the design's fact numbers
    Aim aim = Aim::at_foe;
    std::uint32_t lift_dm = 0;     // make: made this far above its place (decimetres)
    std::uint32_t stagger_ms = 0;  // make: the k-th actor of a fire k * this later (0: all at once)
    // P0b: an open N-line: the dev command may arm it for its proof; never offered by the pick screen. A row is
    // never both live and trial.
    bool trial = false;
};

// Appendix A2. P0a: bomb_bloom only ("a bomb flower's blast opens at the nearest enemy": MAKE Item_Bomb + set_off,
// L1 -> L5 5.0/1/100, 4.5/1/125, 4.0/2/125, 3.5/2/150, 3.0/3/175, both ages, facts 1-3).
// P0b trial rows (appendix A2, cooldown s / count / pct by level):
//   megaton_tremor: MAKE PlayerShockWave at Link's feet; 4.0/1/100, 3.6/1/130, 3.2/1/160, 2.8/2/160, 2.4/2/200
//                   (2 = a second ring 0.4 s later); fact 11, N1.
//   dins_ember:     MAKE ExpandFireField on Link; 9.0/1/100, 8.0/1/125, 7.0/1/150, 6.0/1/175, 5.0/1/200; fact 12,
//                   N1 (its KEY DinTrigger cast flash is P1a's key block).
//   nut_burst:      MAKE Item_DekuNut x count in a ring 2 m out; 7.0/1, 6.5/2, 6.0/3, 5.5/4, 5.0/5 (stun only: pct
//                   100 throughout); fact 14, N2. CHOICE (P0b builder): made 1 m up, so it falls and lands.
//   chu_pack:       MAKE Item_Bombchu facing the nearest enemy; 8.0/1/100, 7.0/1/125, 6.0/2/125, 5.5/2/150,
//                   5.0/3/150; fact 14, N2.
inline constexpr std::array kRows{
    Row{"bomb_bloom", "Bomb Bloom", Kind::weapon, kMaxLevel, Block::make, "Item_Bomb", true,
        Levels{5000, 4500, 4000, 3500, 3000}, Levels{1, 1, 2, 2, 3}, Levels{0, 0, 0, 0, 0},
        Levels{100, 125, 125, 150, 175}, {}, {}, Ages::both, true, "facts 1-3"},
    Row{"megaton_tremor", "Megaton Tremor", Kind::weapon, kMaxLevel, Block::make, "PlayerShockWave", false,
        Levels{4000, 3600, 3200, 2800, 2400}, Levels{1, 1, 1, 2, 2}, Levels{0, 0, 0, 0, 0},
        Levels{100, 130, 160, 160, 200}, {}, {}, Ages::both, false, "fact 11, N1 (P0b)", Aim::at_link, 0, 400,
        true},
    Row{"dins_ember", "Din's Ember", Kind::weapon, kMaxLevel, Block::make, "ExpandFireField", false,
        Levels{9000, 8000, 7000, 6000, 5000}, Levels{1, 1, 1, 1, 1}, Levels{0, 0, 0, 0, 0},
        Levels{100, 125, 150, 175, 200}, {}, {}, Ages::both, false, "facts 12-13, N1 (P0b)", Aim::at_link, 0, 0,
        true},
    Row{"nut_burst", "Nut Burst", Kind::weapon, kMaxLevel, Block::make, "Item_DekuNut", false,
        Levels{7000, 6500, 6000, 5500, 5000}, Levels{1, 2, 3, 4, 5}, Levels{0, 0, 0, 0, 0},
        Levels{100, 100, 100, 100, 100}, {}, {}, Ages::both, false, "fact 14, N2 (P0b)", Aim::ring, 10, 0, true},
    Row{"chu_pack", "Chu Pack", Kind::weapon, kMaxLevel, Block::make, "Item_Bombchu", false,
        Levels{8000, 7000, 6000, 5500, 5000}, Levels{1, 1, 2, 2, 3}, Levels{0, 0, 0, 0, 0},
        Levels{100, 125, 125, 150, 150}, {}, {}, Ages::both, false, "fact 14, N2 (P0b)", Aim::toward_foe, 0, 0,
        true},
};

constexpr const Row* Find(std::string_view id) {
    for (const Row& r : kRows) {
        if (r.id == id) {
            return &r;
        }
    }
    return nullptr;
}

// A level within the row's own 1..max_level.
constexpr int ClampLevel(const Row& row, int level) {
    return level < 1 ? 1 : level > row.max_level ? row.max_level : level;
}

// The value of `levels` at `level` (1-based) of `row`.
constexpr std::uint32_t At(const Row& row, const Levels& levels, int level) {
    return levels[static_cast<std::size_t>(ClampLevel(row, level) - 1)];
}

// The table's own rules: unique ids, levels 1..5 (combo 1), a make row names its actor, a timed row has a cooldown
// that never grows with the level and a count that never shrinks, a combo names two partners in the table.
constexpr bool RowOk(const Row& r) {
    if (r.id.empty() || r.name.empty() || r.max_level < 1 || r.max_level > kMaxLevel) {
        return false;
    }
    if (r.kind == Kind::combo && (r.max_level != 1 || r.partner_a.empty() || r.partner_b.empty() ||
                                  Find(r.partner_a) == nullptr || Find(r.partner_b) == nullptr)) {
        return false;
    }
    if ((r.block == Block::make && r.thing.empty()) || (r.live && r.trial)) {
        return false;
    }
    for (int l = 1; l <= r.max_level; ++l) {
        const auto i = static_cast<std::size_t>(l - 1);
        if (r.block == Block::make && (r.cooldown_ms[i] == 0 || r.count[i] == 0)) {
            return false;
        }
        if (l > 1 && (r.cooldown_ms[i] > r.cooldown_ms[i - 1] || r.count[i] < r.count[i - 1] ||
                      r.pct[i] < r.pct[i - 1])) {
            return false;
        }
    }
    return true;
}

constexpr bool TableOk() {
    for (std::size_t i = 0; i < kRows.size(); ++i) {
        if (!RowOk(kRows[i])) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (kRows[i].id == kRows[j].id) {
                return false;
            }
        }
    }
    return true;
}
static_assert(TableOk(), "coop_rogue_arsenal.h: a row breaks the table's rules (RowOk)");

}  // namespace CoopRogueArsenal
