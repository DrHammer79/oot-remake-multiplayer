// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the hero kits (design-trial-hero-kits-0153 phase 1): what each player starts a run with, picked on
// the Trial page (coop-options.ini trial_kit) and written into the player's own run file (coop_rogue_kit.h KitOf). Each
// game kits its own file: no other game has to know the kit for it to work (trial_me's byte 8 names it).
// The table is the only place: a kit is a row of kKits, its id the index (trial_me's u8, never reused).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace CoopRogueKits {

struct Kit {
    std::string_view key;    // trial_kit's value ("": no line, the Starter kit)
    std::string_view name;   // the Kit row's value
    std::string_view help;   // the Kit row's help: what is in the file
    // The items beside the starter kit, by the game's item name (PouchData.<item>.StockNum), by the run file's age.
    std::array<std::string_view, 2> child = {}, adult = {};
    bool offered = true;     // false: never shown and never used (its only contents are rows of a later phase)
};

inline constexpr Kit kKits[] = {
    {.key = "", .name = "Starter kit", .help = "Your first sword and shield and three hearts, nothing more."},
    // (the sword kit has no gear of its own, only its first pick and bonus: design phase 2, not offered before)
    {.key = "sword", .name = "Sword", .help = "", .offered = false},
    {.key = "slingshot", .name = "Slingshot", .help = "The starter kit, a slingshot and a full bag of seeds.",
     .child = {"Weapon_Range_SlingShot"}, .adult = {"Weapon_Range_Bow"}},
    {.key = "bombs", .name = "Bombs", .help = "The starter kit and a small bomb bag, full.",
     .child = {"Item_BombBag_Small"}, .adult = {"Item_BombBag_Small"}},
    {.key = "sticks", .name = "Deku Sticks", .help = "The starter kit and as many Deku Sticks as you can carry.",
     .child = {"Item_DekuStick"}, .adult = {"Item_Hammer"}},
    {.key = "magic", .name = "Magic", .help = "The starter kit, a full magic meter and Din's Fire.",
     .child = {"Item_FairyBless_MP", "Item_DinFire"}, .adult = {"Item_FairyBless_MP", "Item_DinFire"}},
};
inline constexpr std::uint8_t kCount = static_cast<std::uint8_t>(std::size(kKits));

// The kit used for an id: itself; an id we do not know, or a kit not offered: the Starter kit.
constexpr std::uint8_t Known(std::uint8_t id) { return id < kCount && kKits[id].offered ? id : 0; }
constexpr const Kit& Of(std::uint8_t id) { return kKits[Known(id)]; }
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
