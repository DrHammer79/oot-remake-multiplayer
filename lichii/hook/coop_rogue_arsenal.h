// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage (code prefix rogue): THE one table of every weapon, upgrade, ability and combo a run can give
// (design-rogue-arsenal section 2 "The ONE mechanism", appendix A1 row shape). Each row is performed by the Effect
// Runner (coop_rogue_effects.h) with exactly one of four blocks out of the game's own things:
//   make   - the game's own actor made by name at a place (requestCreateActorAsync, main+0x372a70); set_off: its life
//            set to 0 on its first live frame, so the game runs its own explosion (docs/spawns.md "Item_Bomb")
//   key    - a named effect / sound key started on our Link's own users (P1a: coop_rogue_effects_link.h)
//   scale  - a percent on the Life step's sum of a hit (P1a), or on the Runner's timers / counts (haste, bloom)
//   vitals - Link's Life / magic records (P1a)
// Levels change count, cooldown and the hit percent; damage is only ever the game's own hit.
//
// Every number here is a CHOICE of the design's appendix (a balance number), never a game value.
// P0a (build-rogue-p0-effect): ONE live row, bomb_bloom; P0b proves or drops the next make rows; P1a: the Link-side
// abilities and the six proven upgrades; the pick screen, levels from play and combos come with their own phases. No emulator code: tests/lichii/rogue_arsenal_test.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace CoopRogueArsenal {

enum class Kind : std::uint8_t { weapon, ability, upgrade, combo };
enum class Block : std::uint8_t { make, key, scale, vitals };
enum class Ages : std::uint8_t { child, adult, both };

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
    // P1a (key / scale / vitals rows; appendix A2 / A3), what each row's level gives besides the columns above:
    //   nayrus_ward: cooldown_ms the period, amount the ms the ward is up, pct what Link takes while it is up
    //   fairys_favor: cooldown_ms the period, amount quarter hearts mended
    //   great_fairys_gift: amount magic given back at a wave (percent of the most), ward_ms a ward that long
    //   might: pct of our hits on an enemy; fortitude: amount = percent of an enemy's hit Link takes
    //   haste: amount = every effect timer's cooldown in thousandths; bloom: count = more made actors, amount =
    //   the make rows' cooldown in thousandths; heart_vessel: amount = hearts; magic_font: amount = percent of the
    //   most magic back every cooldown_ms
    Levels amount{};
    Levels ward_ms{};
};

// Appendix A2. P0a: bomb_bloom only ("a bomb flower's blast opens at the nearest enemy": MAKE Item_Bomb + set_off,
// L1 -> L5 5.0/1/100, 4.5/1/125, 4.0/2/125, 3.5/2/150, 3.0/3/175, both ages, facts 1-3).
inline constexpr std::array kRows{
    Row{"bomb_bloom", "Bomb Bloom", Kind::weapon, kMaxLevel, Block::make, "Item_Bomb", true,
        Levels{5000, 4500, 4000, 3500, 3000}, Levels{1, 1, 2, 2, 3}, Levels{0, 0, 0, 0, 0},
        Levels{100, 125, 125, 150, 175}, {}, {}, Ages::both, true, "facts 1-3"},
    // P1a (build-rogue-arsenal-p1a): appendix A2 abilities that are Link-side (key + scale + vitals) ...
    Row{"nayrus_ward", "Nayru's Ward", Kind::ability, kMaxLevel, Block::key, "NayruLove", false,
        Levels{14000, 13000, 12000, 11000, 10000}, {}, {}, Levels{0, 0, 0, 0, 0}, {}, {}, Ages::both, true,
        "facts 6-8", Levels{2000, 2500, 3000, 3500, 4000}},
    Row{"fairys_favor", "Fairy's Favor", Kind::ability, kMaxLevel, Block::vitals, "Healing_HP", false,
        Levels{12000, 10000, 10000, 8000, 8000}, {}, {}, {}, {}, {}, Ages::both, true, "facts 6, 7, 10",
        Levels{1, 1, 2, 2, 3}},
    Row{"great_fairys_gift", "Great Fairy's Gift", Kind::ability, kMaxLevel, Block::vitals, "Healing_MP_Full", false,
        {}, {}, {}, {}, {}, {}, Ages::both, true, "facts 6, 7, 10", Levels{20, 40, 60, 80, 100},
        Levels{0, 0, 1000, 1500, 2000}},
    // ... and appendix A3's six proven upgrades (magnet and swiftness wait on N5: P2).
    Row{"might", "Goron's Might", Kind::upgrade, kMaxLevel, Block::scale, {}, false, {}, {}, {},
        Levels{115, 130, 150, 170, 200}, {}, {}, Ages::both, true, "fact 8, N3"},
    Row{"bloom", "Kokiri Bloom", Kind::upgrade, kMaxLevel, Block::scale, {}, false, {}, Levels{0, 1, 1, 2, 2}, {}, {},
        {}, {}, Ages::both, true, "facts 1, 5", Levels{1000, 1000, 950, 950, 900}},
    Row{"haste", "Zora's Haste", Kind::upgrade, kMaxLevel, Block::scale, {}, false, {}, {}, {}, {}, {}, {}, Ages::both,
        true, "pure rule", Levels{920, 850, 780, 720, 650}},
    Row{"heart_vessel", "Heart Vessel", Kind::upgrade, kMaxLevel, Block::vitals, {}, false, {}, {}, {}, {}, {}, {},
        Ages::both, true, "fact 10", Levels{1, 2, 3, 4, 6}},
    Row{"magic_font", "Magic Font", Kind::upgrade, kMaxLevel, Block::vitals, {}, false,
        Levels{2000, 2000, 2000, 2000, 2000}, {}, {}, {}, {}, {}, Ages::both, true, "fact 10", Levels{1, 2, 3, 4, 6}},
    Row{"fortitude", "Hylian Fortitude", Kind::upgrade, kMaxLevel, Block::scale, {}, false, {}, {}, {}, {}, {}, {},
        Ages::both, true, "fact 8", Levels{90, 80, 70, 62, 55}},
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
    if ((r.block == Block::make || r.block == Block::key) && r.thing.empty()) {
        return false;
    }
    if (r.block != Block::make && r.set_off) {
        return false;  // (only a made actor is set off)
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
