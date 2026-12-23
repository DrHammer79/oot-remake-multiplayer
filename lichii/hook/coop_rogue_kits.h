// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the hero kits (design-trial-hero-kits-0153): what each player starts a run with, picked on the Trial
// page (coop-options.ini trial_kit) and written into the player's own run file (coop_rogue_kit.h KitOf); then its first
// pick, already taken, and a bonus row that grows with the party's level (coop_rogue_level.h KitRows). Each
// game kits its own file: no other game has to know the kit for it to work (trial_me's byte 8 names it).
// The table is the only place: a kit is a row of kKits, its id the index (trial_me's u8, never reused).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

#include "coop_rogue_arsenal.h"

namespace CoopRogueKits {

// The arsenal rows of one age: the first pick (owned at level 1 from the start) and the bonus (BonusLevel).
struct Rows {
    std::string_view start = {}, bonus = {};
};

struct Kit {
    std::string_view key;    // trial_kit's value ("": no line, the Starter kit)
    std::string_view name;   // the Kit row's value
    std::string_view help;   // the Kit row's help: what is in the file
    // The items beside the starter kit, by the game's item name (PouchData.<item>.StockNum), by the run file's age.
    std::array<std::string_view, 2> child = {}, adult = {};
    Rows child_rows = {}, adult_rows = {};
    // The items whose upgrade rows the level-up roll draws twice as often (and the first pick's own next levels).
    std::array<CoopRogueArsenal::Item, 2> favours = {CoopRogueArsenal::Item::none, CoopRogueArsenal::Item::none};
    bool offered = true;     // false: never shown and never used
    constexpr const Rows& rows(bool grown) const { return grown ? adult_rows : child_rows; }
};

inline constexpr Kit kKits[] = {
    {.key = "", .name = "Starter kit", .help = "Your first sword and shield and three hearts, nothing more."},
    {.key = "sword", .name = "Sword",
     .help = "Spin Burst from the start; your sword hits take more as the party levels up.",
     .child_rows = {"spin_burst", "kit_sword"}, .adult_rows = {"spin_burst", "kit_sword"},
     .favours = {CoopRogueArsenal::Item::sword, CoopRogueArsenal::Item::none}},
    {.key = "slingshot", .name = "Slingshot / Bow",
     .help = "A slingshot, a full bag and Stone Seeds; your seeds take more as the party levels up. "
             "Adult Link: a bow and Hawkeye Arrows.",
     .child = {"Weapon_Range_SlingShot"}, .adult = {"Weapon_Range_Bow"},
     .child_rows = {"hard_seeds", "kit_seeds"}, .adult_rows = {"keen_arrows", "kit_arrows"},
     .favours = {CoopRogueArsenal::Item::slingshot, CoopRogueArsenal::Item::bow}},
    {.key = "bombs", .name = "Bombs",
     .help = "A small bomb bag, full, and Bomb Bloom; your bombs take more as the party levels up.",
     .child = {"Item_BombBag_Small"}, .adult = {"Item_BombBag_Small"},
     .child_rows = {"bomb_bloom", "kit_bombs"}, .adult_rows = {"bomb_bloom", "kit_bombs"},
     .favours = {CoopRogueArsenal::Item::bombs, CoopRogueArsenal::Item::none}},
    {.key = "sticks", .name = "Sticks / Hammer",
     .help = "Deku Sticks and Heartwood Stick; your stick hits take more as the party levels up. "
             "Adult Link: the hammer and Titan's Hammer.",
     .child = {"Item_DekuStick"}, .adult = {"Item_Hammer"},
     .child_rows = {"stick_edge", "kit_stick"}, .adult_rows = {"heavy_hammer", "kit_hammer"},
     .favours = {CoopRogueArsenal::Item::stick, CoopRogueArsenal::Item::hammer}},
    {.key = "magic", .name = "Magic",
     .help = "A full magic meter, Din's Fire and Din's Ember; your magic comes back by itself, more as the party "
             "levels up.",
     .child = {"Item_FairyBless_MP", "Item_DinFire"}, .adult = {"Item_FairyBless_MP", "Item_DinFire"},
     .child_rows = {"dins_ember", "kit_magic"}, .adult_rows = {"dins_ember", "kit_magic"},
     .favours = {CoopRogueArsenal::Item::dins_fire, CoopRogueArsenal::Item::none}},
};
inline constexpr std::uint8_t kCount = static_cast<std::uint8_t>(std::size(kKits));

// The kit used for an id: itself; an id we do not know, or a kit not offered: the Starter kit.
constexpr std::uint8_t Known(std::uint8_t id) { return id < kCount && kKits[id].offered ? id : 0; }
constexpr const Kit& Of(std::uint8_t id) { return kKits[Known(id)]; }
// The kit's name where others read it (the result card, the join banner); "" for the Starter kit: said by no word.
constexpr std::string_view Said(std::uint8_t id) { return Known(id) == 0 ? std::string_view{} : Of(id).name; }
// The bonus row's level at the party's level: 1, one more every 4 levels, at most 5.
constexpr int BonusLevel(int party_level) {
    const int level = 1 + (party_level < 1 ? 0 : party_level - 1) / 4;
    return level > CoopRogueArsenal::kMaxLevel ? CoopRogueArsenal::kMaxLevel : level;
}
// trial_kit's value to the kit (a word we do not know: the Starter kit).
constexpr std::uint8_t ByKey(std::string_view key) {
    for (std::uint8_t i = 0; i < kCount; ++i) {
        if (kKits[i].key == key) return Known(i);
    }
    return 0;
}
// The Kit row's next (step >= 0) or previous offered kit, round at both ends.
constexpr std::uint8_t Next(std::uint8_t id, int step) {
    std::uint8_t at = Known(id);
    do {
        at = static_cast<std::uint8_t>((at + (step < 0 ? kCount - 1 : 1)) % kCount);
    } while (!kKits[at].offered);
    return at;
}

// The kit of our next run: the settings as the files have them (set where they are read and saved). Any thread.
inline std::atomic<std::uint8_t>& ChoiceCell() {
    static std::atomic<std::uint8_t> choice{0};
    return choice;
}
inline void SetChoice(std::string_view key) { ChoiceCell().store(ByKey(key), std::memory_order_relaxed); }
inline std::uint8_t Choice() { return ChoiceCell().load(std::memory_order_relaxed); }

}  // namespace CoopRogueKits
