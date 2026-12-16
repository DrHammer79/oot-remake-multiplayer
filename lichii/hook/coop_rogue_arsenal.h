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
// P0a (build-rogue-p0-effect): ONE live row, bomb_bloom. P0b (build-rogue-arsenal-p0b): the next make rows
// (megaton_tremor, dins_ember, nut_burst, chu_pack) as TRIAL rows: the dev command fires them so their logs prove or
// drop design N1 / N2; a row whose proof fails is marked not in v1 here (trial off, live off). The pick screen, levels
// from play, upgrades and combos come with their own phases. P1a (build-rogue-arsenal-p1a): the Link-side
// abilities and the six proven upgrades. No emulator code: tests/lichii/rogue_arsenal_test.cpp.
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
// partner_b, ages, proven} plus each phase's own fields below. Tables fill a Row BY FIELD NAME only (.id = ...,
// .pct = ...): two phases once added fields at the same place and positional rows shifted into each other's columns.
struct Row {
    std::string_view id{};
    std::string_view name{};  // shown to players (English; through coop_i18n once a screen shows it)
    Kind kind = Kind::weapon;
    int max_level = kMaxLevel;  // combo: 1
    Block block = Block::make;
    std::string_view thing{};  // make: the actor's name; key: the key
    bool set_off = false;    // make: life 0 on its first live frame (the game's own explosion)
    Levels cooldown_ms{};
    Levels count{};
    Levels radius_dm{};  // 0: the made actor's own reach (attribution by the hit record's attacker only)
    Levels pct{};        // the hit percent of the made actor's own hit (100: the game's hit as it is)
    std::string_view partner_a{};  // combo only ({}: rows leave it out by name; -Wmissing-field-initializers)
    std::string_view partner_b{};
    Ages ages = Ages::both;
    bool live = false;        // the Runner may arm it (its proof column has no open N-line)
    std::string_view proof{};   // the design's fact numbers
    Aim aim = Aim::at_foe;
    std::uint32_t lift_dm = 0;     // make: made this far above its place (decimetres)
    std::uint32_t stagger_ms = 0;  // make: the k-th actor of a fire k * this later (0: all at once)
    // P0b: an open N-line: the dev command may arm it for its proof; never offered by the pick screen. A row is
    // never both live and trial.
    bool trial = false;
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
    // P1b (make rows): a key started on our own Link's effect user at each fire (the KEY block, coop_link_sound's emit
    // wrap sends it to every other screen as LINK_EFFECT). megaton_tremor: ShockWave_Ground (the hammer's ground wave,
    // Player_Adult's user; a child Link's user has no such key: the tremor hits all the same, the look is logged
    // missing once); dins_ember: DinTrigger (appendix A2 "MAKE ExpandFireField + KEY DinTrigger").
    std::string_view look{};
    // P2 (combos, appendix A4, coop_rogue_combos.h; upgrades magnet and swiftness, appendix A3, N5):
    //   on_ward      make: fires (on its own timer) only while our ward is up (goddess_wrath)
    //   on_ward_hit  make: fires when our ward takes a hit or goes down, cooldown_ms the least gap (ward_breaker)
    //   ward_every_ms / ward_ms: the combo's own ward, up ward_ms every ward_every_ms (x Haste), its looks ward_looks
    //   every_nth    iron_hide: every nth enemy hit on our Link is dropped
    bool on_ward = false;
    bool on_ward_hit = false;
    Levels ward_every_ms{};
    std::array<std::string_view, 2> ward_looks{};
    std::uint32_t every_nth = 0;
    // P2c shatter (appendix A4, build-rogue-arsenal-a4-0144): a hit of this make row's actor on an enemy that is frozen
    // now (CoopRogueCombos::Frozen, its action verb InterruptFrozen) takes this percent instead of pct (0: no such rule).
    std::uint32_t frozen_pct = 0;
    // Every table fills a Row by field name (designated initializers): a new field can never shift another's numbers.
};

// Appendix A2. P0a: bomb_bloom only ("a bomb flower's blast opens at the nearest enemy": MAKE Item_Bomb + set_off,
// both ages, facts 1-3). L1 -> L5 5.0/1/150, 4.75/1/200, 4.25/1/250, 3.75/2/150, 3.5/2/200: the balance sheet's levels
// (appendix A5, tests/lichii/rogue_balance_test.cpp kSheet). The bomb's 2-life hit is rounded to whole life per hit
// (CoopRogueEffects::Scaled), so the percents are whole hits: 3, 4, 5, then 2 bombs of 3 and of 4; every level adds
// 10-45 % to the row's damage; where the count rises each bomb takes a smaller percent.
// P0b trial rows (appendix A2, cooldown s / count / pct by level):
//   megaton_tremor: MAKE PlayerShockWave at Link's feet; 4.0/1/100, 3.6/1/130, 3.2/1/160, 2.8/2/160, 2.4/2/200
//                   (2 = a second ring 0.4 s later); fact 11, N1.
//   dins_ember:     MAKE ExpandFireField on Link; 9.0/1/67, 8.0/1/83, 7.0/1/100, 6.0/1/117, 5.5/1/133 (sheet); fact 12,
//                   N1 (its KEY DinTrigger cast flash is P1a's key block).
//   nut_burst:      MAKE Item_DekuNut x count in a ring 2 m out; 7.0/1, 6.5/2, 6.0/3, 5.5/4, 5.0/5 (stun only: pct
//                   100 throughout); fact 14, N2. CHOICE (P0b builder): made 1 m up, so it falls and lands.
//   chu_pack:       MAKE Item_Bombchu facing the nearest enemy; 8.0/1/300, 7.0/1/350, 6.0/2/200, 5.5/2/250,
//                   5.0/3/200 (sheet); fact 14, N2.
// Numbers marked (sheet) are appendix A5's balance sheet (tests/lichii/rogue_balance_test.cpp kSheet): where the
// appendix A2 / A3 number failed an A5 assert, the sheet's number is the one; Might and Haste pass as the appendix
// has them. Nayru's Ward and Kokiri Bloom below are the sheet's too (appendix ward failed assert 4, bloom assert 1).
inline constexpr std::array kRows{
    Row{.id = "bomb_bloom", .name = "Bomb Bloom", .kind = Kind::weapon, .max_level = kMaxLevel, .block = Block::make,
        .thing = "Item_Bomb", .set_off = true, .cooldown_ms = Levels{5000, 4750, 4250, 3750, 3500},
        .count = Levels{1, 1, 1, 2, 2}, .radius_dm = Levels{0, 0, 0, 0, 0}, .pct = Levels{150, 200, 250, 150, 200},
        .ages = Ages::both, .live = true, .proof = "facts 1-3"},
    Row{.id = "megaton_tremor", .name = "Megaton Tremor", .kind = Kind::weapon, .max_level = kMaxLevel,
        .block = Block::make, .thing = "PlayerShockWave", .cooldown_ms = Levels{4000, 3600, 3200, 2800, 2400},
        .count = Levels{1, 1, 1, 2, 2}, .radius_dm = Levels{0, 0, 0, 0, 0}, .pct = Levels{100, 130, 160, 160, 200},
        .ages = Ages::both, .live = false, .proof = "fact 11, N1 (P0b)", .aim = Aim::at_link, .stagger_ms = 400,
        .trial = true, .look = "ShockWave_Ground"},
    Row{.id = "dins_ember", .name = "Din's Ember", .kind = Kind::weapon, .max_level = kMaxLevel, .block = Block::make,
        .thing = "ExpandFireField", .cooldown_ms = Levels{9000, 8000, 7000, 6000, 5500},
        .count = Levels{1, 1, 1, 1, 1}, .radius_dm = Levels{0, 0, 0, 0, 0}, .pct = Levels{67, 83, 100, 117, 133},
        .ages = Ages::both, .live = false, .proof = "facts 12-13, N1 (P0b)", .aim = Aim::at_link, .trial = true,
        .look = "DinTrigger"},
    Row{.id = "nut_burst", .name = "Nut Burst", .kind = Kind::weapon, .max_level = kMaxLevel, .block = Block::make,
        .thing = "Item_DekuNut", .cooldown_ms = Levels{7000, 6500, 6000, 5500, 5000}, .count = Levels{1, 2, 3, 4, 5},
        .radius_dm = Levels{0, 0, 0, 0, 0}, .pct = Levels{100, 100, 100, 100, 100}, .ages = Ages::both, .live = false,
        .proof = "fact 14, N2 (P0b)", .aim = Aim::ring, .lift_dm = 10, .trial = true},
    Row{.id = "chu_pack", .name = "Chu Pack", .kind = Kind::weapon, .max_level = kMaxLevel, .block = Block::make,
        .thing = "Item_Bombchu", .cooldown_ms = Levels{8000, 7000, 6000, 5500, 5000}, .count = Levels{1, 1, 2, 2, 3},
        .radius_dm = Levels{0, 0, 0, 0, 0}, .pct = Levels{300, 350, 200, 250, 200}, .ages = Ages::both, .live = false,
        .proof = "fact 14, N2 (P0b)", .aim = Aim::toward_foe, .trial = true},
    // P1a (build-rogue-arsenal-p1a): appendix A2 abilities that are Link-side (key + scale + vitals) ...
    Row{.id = "nayrus_ward", .name = "Nayru's Ward", .kind = Kind::ability, .max_level = kMaxLevel,
        .block = Block::key, .thing = "NayruLove", .cooldown_ms = Levels{14000, 13500, 13000, 12500, 12000},
        .pct = Levels{0, 0, 0, 0, 0}, .ages = Ages::both, .live = true, .proof = "facts 6-8",
        .amount = Levels{2000, 2250, 2500, 2750, 3000}},
    Row{.id = "fairys_favor", .name = "Fairy's Favor", .kind = Kind::ability, .max_level = kMaxLevel,
        .block = Block::vitals, .thing = "Healing_HP", .cooldown_ms = Levels{12000, 10000, 10000, 8000, 8000},
        .ages = Ages::both, .live = true, .proof = "facts 6, 7, 10", .amount = Levels{1, 1, 2, 2, 3}},
    Row{.id = "great_fairys_gift", .name = "Great Fairy's Gift", .kind = Kind::ability, .max_level = kMaxLevel,
        .block = Block::vitals, .thing = "Healing_MP_Full", .ages = Ages::both, .live = true,
        .proof = "facts 6, 7, 10", .amount = Levels{20, 40, 60, 80, 100}, .ward_ms = Levels{0, 0, 1000, 1500, 2000}},
    // ... and appendix A3's six proven upgrades (magnet and swiftness wait on N5: P2).
    Row{.id = "might", .name = "Goron's Might", .kind = Kind::upgrade, .max_level = kMaxLevel, .block = Block::scale,
        .pct = Levels{115, 130, 150, 170, 200}, .ages = Ages::both, .live = true, .proof = "fact 8, N3"},
    Row{.id = "bloom", .name = "Kokiri Bloom", .kind = Kind::upgrade, .max_level = kMaxLevel, .block = Block::scale,
        .count = Levels{1, 1, 2, 2, 3}, .ages = Ages::both, .live = true, .proof = "facts 1, 5",
        .amount = Levels{1000, 950, 950, 900, 850}},
    Row{.id = "haste", .name = "Zora's Haste", .kind = Kind::upgrade, .max_level = kMaxLevel, .block = Block::scale,
        .ages = Ages::both, .live = true, .proof = "pure rule", .amount = Levels{920, 850, 780, 720, 650}},
    Row{.id = "heart_vessel", .name = "Heart Vessel", .kind = Kind::upgrade, .max_level = kMaxLevel,
        .block = Block::vitals, .ages = Ages::both, .live = true, .proof = "fact 10", .amount = Levels{1, 2, 3, 4, 6}},
    Row{.id = "magic_font", .name = "Magic Font", .kind = Kind::upgrade, .max_level = kMaxLevel,
        .block = Block::vitals, .cooldown_ms = Levels{2000, 2000, 2000, 2000, 2000}, .ages = Ages::both, .live = true,
        .proof = "fact 10", .amount = Levels{1, 2, 3, 4, 6}},
    Row{.id = "fortitude", .name = "Hylian Fortitude", .kind = Kind::upgrade, .max_level = kMaxLevel,
        .block = Block::scale, .ages = Ages::both, .live = true, .proof = "fact 8",
        .amount = Levels{90, 80, 70, 62, 55}},
    // P2c (appendix A3): the two upgrades that wait on N5, built as the GUESS the brief asks for (trial: the dev command
    // arms them, the pick never offers them; each logs whether its write stuck, coop_rogue_effects_game.cpp).
    //   magnet:    amount = the reach in decimetres (3, 4.5, 6, 8, 10 m): a drop within it is put nearer Link each frame
    //   swiftness: amount = Link's ground move in percent (105 .. 125): the extra put on his place each frame
    Row{.id = "magnet", .name = "Fairy's Lure", .kind = Kind::upgrade, .max_level = kMaxLevel, .block = Block::scale,
        .ages = Ages::both, .live = false, .proof = "N5 (P2c guess)", .trial = true,
        .amount = Levels{30, 45, 60, 80, 100}},
    Row{.id = "swiftness", .name = "Bunny's Stride", .kind = Kind::upgrade, .max_level = kMaxLevel,
        .block = Block::scale, .ages = Ages::both, .live = false, .proof = "N5 (P2c guess)", .trial = true,
        .amount = Levels{105, 110, 115, 120, 125}},
    // P2 combos (appendix A4: both partners at their max level -> the next level-up offers it; it replaces both). One
    // level; the make combos' parts are in coop_rogue_combos_a/b/c.cpp (a row without parts is its own one part). A
    // combo whose block rests on an open N-line is a trial row like its partners (never offered until they prove).
    // P2a: mountain_roar, sunburst, ward_breaker, forest_ambush.
    Row{.id = "mountain_roar", .name = "Death Mountain's Roar", .kind = Kind::combo, .max_level = 1,
        .block = Block::make, .thing = "PlayerShockWave", .cooldown_ms = Levels{5000}, .count = Levels{7},
        .pct = Levels{200}, .partner_a = "bomb_bloom", .partner_b = "megaton_tremor", .proof = "A4, N1",
        .aim = Aim::at_link, .trial = true, .look = "ShockWave_Ground"},
    Row{.id = "sunburst", .name = "Sunburst", .kind = Kind::combo, .max_level = 1, .block = Block::make,
        .thing = "Item_DekuNut", .cooldown_ms = Levels{6000}, .count = Levels{2}, .pct = Levels{250},
        .partner_a = "dins_ember", .partner_b = "nut_burst", .proof = "A4, N1, N2", .aim = Aim::at_link, .trial = true,
        .look = "DinTrigger"},
    Row{.id = "ward_breaker", .name = "Ward Breaker", .kind = Kind::combo, .max_level = 1, .block = Block::make,
        .thing = "PlayerShockWave", .cooldown_ms = Levels{400}, .count = Levels{1}, .pct = Levels{200},
        .partner_a = "nayrus_ward", .partner_b = "megaton_tremor", .proof = "A4, N1", .aim = Aim::at_link,
        .trial = true, .ward_ms = Levels{3000}, .look = "ShockWave_Ground", .on_ward_hit = true,
        .ward_every_ms = Levels{12000}},
    Row{.id = "forest_ambush", .name = "Forest Ambush", .kind = Kind::combo, .max_level = 1, .block = Block::make,
        .thing = "Item_DekuNut", .cooldown_ms = Levels{5000}, .count = Levels{10}, .pct = Levels{200},
        .partner_a = "nut_burst", .partner_b = "bomb_bloom", .proof = "A4, N2", .aim = Aim::ring, .trial = true},
    // P2b: chu_stampede, fairy_fountain, embrace.
    Row{.id = "chu_stampede", .name = "Chu Stampede", .kind = Kind::combo, .max_level = 1, .block = Block::make,
        .thing = "Item_Bombchu", .cooldown_ms = Levels{4000}, .count = Levels{5}, .pct = Levels{200},
        .partner_a = "chu_pack", .partner_b = "haste", .proof = "A4, N2", .aim = Aim::toward_foe, .trial = true},
    Row{.id = "fairy_fountain", .name = "Fountain's Blessing", .kind = Kind::combo, .max_level = 1,
        .block = Block::vitals, .thing = "Healing_HP", .cooldown_ms = Levels{4000}, .partner_a = "fairys_favor",
        .partner_b = "great_fairys_gift", .live = true, .proof = "A4 (facts 6, 7, 10)", .amount = Levels{1},
        .ward_ms = Levels{500}},
    Row{.id = "embrace", .name = "Great Fairy's Embrace", .kind = Kind::combo, .max_level = 1,
        .block = Block::vitals, .thing = "Healing_HP_Full", .partner_a = "fairys_favor", .partner_b = "heart_vessel",
        .live = true, .proof = "A4 (facts 6-8, 10)", .amount = Levels{6}, .ward_ms = Levels{3000}},
    // P2c: goddess_wrath, iron_hide (shatter and its partner ice_arrow: at the end of the table, so no id above moves).
    Row{.id = "goddess_wrath", .name = "Wrath of the Three", .kind = Kind::combo, .max_level = 1,
        .block = Block::make, .thing = "ExpandFireField", .cooldown_ms = Levels{1500}, .count = Levels{1},
        .pct = Levels{133}, .partner_a = "dins_ember", .partner_b = "nayrus_ward", .proof = "A4, N1",
        .aim = Aim::at_link, .trial = true, .ward_ms = Levels{3000}, .look = "DinTrigger", .on_ward = true,
        .ward_every_ms = Levels{12000}, .ward_looks = {"NayruTrigger", "FaroreTrigger"}},
    Row{.id = "iron_hide", .name = "Iron Knuckle's Hide", .kind = Kind::combo, .max_level = 1, .block = Block::scale,
        .pct = Levels{230}, .partner_a = "fortitude", .partner_b = "might", .live = true, .proof = "A4 (fact 8)",
        .amount = Levels{40}, .every_nth = 10},
    // P2c shatter (DESIGN QUESTION rogue-arsenal answered 08:17 UTC 12-16, build-rogue-arsenal-a4-0144). Appended last:
    // the levelup ids are the index + 1, so every row above keeps its id.
    //   ice_arrow: the granted Ice Arrow item as a row of this table (design fact 15: elemental arrows stay REAL ITEMS
    //              on the bow's own button; the pick gives the item, coop_rogue_grants kGrantIceArrow). Its levels are
    //              a SCALE like Might: pct = our Link's own hits on a FROZEN enemy (CHOICE 110 .. 175). Adult only (the
    //              bow's age, as the Bow grant). Live: the gift is the game's own item flags; the frozen read logs
    //              itself ("rogue: frozen read: ...") so the owner's logs prove it.
    //   shatter:   megaton_tremor + ice_arrow at max -> the tremor (megaton_tremor L5's own numbers) whose hit on a
    //              frozen enemy takes pct 400 (appendix A4). A trial row while megaton_tremor is one (N1).
    Row{.id = "ice_arrow", .name = "Ice Arrows", .kind = Kind::upgrade, .max_level = kMaxLevel, .block = Block::scale,
        .pct = Levels{110, 120, 135, 150, 175}, .ages = Ages::adult, .live = true,
        .proof = "fact 15 (the item); the frozen read (A4 shatter)"},
    Row{.id = "shatter", .name = "Frostbreak", .kind = Kind::combo, .max_level = 1, .block = Block::make,
        .thing = "PlayerShockWave", .cooldown_ms = Levels{2400}, .count = Levels{2}, .pct = Levels{200},
        .partner_a = "megaton_tremor", .partner_b = "ice_arrow", .proof = "A4, N1 + the frozen read",
        .aim = Aim::at_link, .stagger_ms = 400, .trial = true, .look = "ShockWave_Ground", .frozen_pct = 400},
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
// that never grows with the level, a count that never shrinks and a whole fire (count x pct) that never shrinks
// (a level that adds actors may give each a smaller percent, balance sheet appendix A5), a combo names two partners
// in the table.
constexpr bool RowOk(const Row& r) {
    if (r.id.empty() || r.name.empty() || r.max_level < 1 || r.max_level > kMaxLevel) {
        return false;
    }
    if (r.kind == Kind::combo && (r.max_level != 1 || r.partner_a.empty() || r.partner_b.empty() ||
                                  Find(r.partner_a) == nullptr || Find(r.partner_b) == nullptr)) {
        return false;
    }
    if (((r.block == Block::make || r.block == Block::key) && r.thing.empty()) || (r.live && r.trial)) {
        return false;
    }
    if ((r.on_ward || r.on_ward_hit) && (r.block != Block::make || r.ward_every_ms[0] == 0 || r.ward_ms[0] == 0)) {
        return false;  // (a make combo tied to its own ward)
    }
    if (r.frozen_pct != 0 && r.block != Block::make) {
        return false;  // (shatter's rule is its made actor's hit)
    }
    if (r.block != Block::make && (r.set_off || !r.look.empty())) {
        return false;  // (only a made actor is set off; a make row's look goes with its fire)
    }
    for (int l = 1; l <= r.max_level; ++l) {
        const auto i = static_cast<std::size_t>(l - 1);
        if (r.block == Block::make && (r.cooldown_ms[i] == 0 || r.count[i] == 0)) {
            return false;
        }
        if (l > 1 && (r.cooldown_ms[i] > r.cooldown_ms[i - 1] || r.count[i] < r.count[i - 1] ||
                      r.count[i] * r.pct[i] < r.count[i - 1] * r.pct[i - 1])) {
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
