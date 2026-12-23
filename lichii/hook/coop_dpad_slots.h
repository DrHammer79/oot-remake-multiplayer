// SPDX-License-Identifier: GPL-3.0-or-later
//
// The D-pad's own slots: every direction is the player's choice, per age, and L held with a direction is a second
// layer of four. Plain rules (no game access): the choices, their file text and what the game gets of the pad.
//
// - A direction left as it is passes through untouched, holds included.
// - A changed direction never reaches the game. It then uses an item (put on ZR first, then ZR) or gives the button of
//   the action moved there: Up masks, Down boots, Left the ocarina, Right Navi.
// - With an L slot set for this age, L is the slots' in free play and never reaches the game (the item list is on R).
//   With none set L is the game's, as ever.
// - Only in free play. A press that began under a menu, an event or the ocarina is the game's until let go; one that
//   began in play stays hidden until let go, also when a menu opens over it.
// - Navi stays on one of the four plain directions at each age: without her a seed's Return with Navi is gone, and a
//   seed can then lock the player in.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CoopDpadSlots {

// Switch NpadButton bits (hookshot/src/coop_pause_tab.h kPad*).
inline constexpr std::uint64_t kStickInL = 1ull << 4, kStickInR = 1ull << 5, kL = 1ull << 6, kZR = 1ull << 9;
inline constexpr std::array<std::uint64_t, 4> kDirBit{1ull << 13, 1ull << 15, 1ull << 12, 1ull << 14};
inline constexpr std::uint64_t kDirs = kDirBit[0] | kDirBit[1] | kDirBit[2] | kDirBit[3];

inline constexpr std::size_t kUp = 0, kDown = 1, kLeft = 2, kRight = 3, kDirCount = 4;
inline constexpr std::size_t kChild = 0, kAdult = 1, kAges = 2;
inline constexpr std::size_t kPlain = 0, kWithL = 1, kLayers = 2;
inline constexpr std::array<std::string_view, kAges> kAgeWord{"child", "adult"};
inline constexpr std::array<std::string_view, kLayers> kLayerWord{"", "l+"};
inline constexpr std::array<std::string_view, kDirCount> kDirWord{"up", "down", "left", "right"};

// What a slot does. The first four are the game's own actions, in the order of the directions they are on.
enum class Kind : std::uint8_t { mask, boots, ocarina, navi, nothing, item };
inline constexpr std::array<std::string_view, 5> kKindWord{"@mask", "@boots", "@ocarina", "@navi", "@nothing"};

struct Slot {
    Kind kind = Kind::nothing;
    std::string item;   // Kind::item: the item button's value name ("Bow", testinput's AssignableItem names)
    bool operator==(const Slot&) const = default;
};
inline Slot Item(std::string_view name) { return {Kind::item, std::string(name)}; }

// The items a slot can hold: the item button's value name (PlayerStatus.AssignableItem), the words shown, the ages that
// can use it and the flag that says the player has it (coop/host game_items.cpp).
struct ItemRow {
    std::string_view name, words;
    bool child, adult;
    std::string_view flag;
};
inline constexpr auto kItems = std::to_array<ItemRow>({
    {"DekuStick", "Deku Sticks", true, false, "IsGet.Item_DekuStick"},
    {"DekuNut", "Deku Nuts", true, true, "IsGet.Item_DekuNut"},
    {"Bomb", "Bombs", true, true, "IsGet.Item_Bomb"},
    {"Bombchu", "Bombchus", true, true, "IsGet.Item_Bombchu"},
    {"SlingShot", "Fairy Slingshot", true, false, "IsGet.Weapon_Range_SlingShot"},
    {"Boomerang", "Boomerang", true, false, "IsGet.Item_Boomerang"},
    {"Bow", "Fairy Bow", false, true, "IsGet.Weapon_Range_Bow"},
    {"FireArrow", "Fire Arrows", false, true, "IsGet.Pouch_Range_BowAndArrow_Fire"},
    {"IceArrow", "Ice Arrows", false, true, "IsGet.Pouch_Range_BowAndArrow_Ice"},
    {"LightArrow", "Light Arrows", false, true, "IsGet.Pouch_Range_BowAndArrow_Light"},
    {"Hookshot", "Hookshot", false, true, "IsGet.Item_Hookshot"},
    {"Longshot", "Longshot", false, true, "IsGet.Item_Longshot"},
    {"Hammer", "Megaton Hammer", false, true, "IsGet.Item_Hammer"},
    {"GlassTruth", "Lens of Truth", true, true, "IsGet.Armor_GlassTruth"},
    {"DinFire", "Din's Fire", true, true, "IsGet.Item_DinFire"},
    {"FaroreWind", "Farore's Wind", true, true, "IsGet.Item_FaroreWind"},
    {"NayruLove", "Nayru's Love", true, true, "IsGet.Item_NayruLove"},
    {"MagicBean", "Magic Beans", true, false, "IsGet.Item_MagicBean"},
    {"BottleA", "Bottle 1", true, true, "PlayerStatus.AssignableItem.BottleInfo.BottleA.IsValid"},
    {"BottleB", "Bottle 2", true, true, "PlayerStatus.AssignableItem.BottleInfo.BottleB.IsValid"},
    {"BottleC", "Bottle 3", true, true, "PlayerStatus.AssignableItem.BottleInfo.BottleC.IsValid"},
    {"BottleD", "Bottle 4", true, true, "PlayerStatus.AssignableItem.BottleInfo.BottleD.IsValid"},
    {"KeatonMask", "Keaton Mask", true, false, "IsGet.Armor_Child_Mask_Keaton"},
    {"SkullMask", "Skull Mask", true, false, "IsGet.Armor_Child_Mask_Skull"},
    {"SpookyMask", "Spooky Mask", true, false, "IsGet.Armor_Child_Mask_Spooky"},
    {"BunnyMask", "Bunny Hood", true, false, "IsGet.Armor_Child_Mask_Bunny"},
    {"GoronMask", "Goron Mask", true, false, "IsGet.Armor_Child_Mask_Goron"},
    {"ZoraMask", "Zora Mask", true, false, "IsGet.Armor_Child_Mask_Zora"},
    {"GerudoMask", "Gerudo Mask", true, false, "IsGet.Armor_Child_Mask_Gerudo"},
    {"TruthMask", "Mask of Truth", true, false, "IsGet.Armor_Child_Mask_Truth"},
    {"HeavyBoot", "Iron Boots", false, true, "IsGet.Armor_Adult_HeavyBoot"},
    {"HoverBoot", "Hover Boots", false, true, "IsGet.Armor_Adult_HoverBoot"},
});
static_assert(kItems.size() <= 64);   // (Owned: one bit each)
inline constexpr std::uint64_t kAllItems = (1ull << kItems.size()) - 1;
inline constexpr std::optional<std::size_t> ItemIndex(std::string_view name) {
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if (kItems[i].name == name) return i;
    }
    return std::nullopt;
}
// The words for a slot on the settings page.
inline std::string_view Words(const Slot& s) {
    constexpr std::array<std::string_view, 5> kWords{"Mask or Lens", "Boots", "Ocarina", "Navi", "Nothing"};
    if (s.kind != Kind::item) return kWords[static_cast<std::size_t>(s.kind)];
    const auto i = ItemIndex(s.item);
    return i ? kItems[*i].words : std::string_view(s.item);
}

using Layer = std::array<Slot, kDirCount>;
inline Layer Today() { return {Slot{Kind::mask, {}}, Slot{Kind::boots, {}}, Slot{Kind::ocarina, {}}, Slot{Kind::navi, {}}}; }

struct Choices {
    std::array<std::array<Layer, kLayers>, kAges> at{{{Today(), Layer{}}, {Today(), Layer{}}}};
    bool operator==(const Choices&) const = default;

    // The slot leaves the direction to the game.
    bool Untouched(std::size_t age, std::size_t dir) const {
        return at[age][kPlain][dir].kind == static_cast<Kind>(dir);
    }
    bool AnyWithL(std::size_t age) const {
        for (const Slot& s : at[age][kWithL]) {
            if (s.kind != Kind::nothing) return true;
        }
        return false;
    }
    bool HasNavi(std::size_t age) const {
        for (const Slot& s : at[age][kPlain]) {
            if (s.kind == Kind::navi) return true;
        }
        return false;
    }
    // False, and nothing changed, when it would take the age's last Navi off the plain directions.
    bool Set(std::size_t age, std::size_t layer, std::size_t dir, const Slot& slot) {
        Slot& s = at[age][layer][dir];
        const Slot was = s;
        s = slot;
        if (HasNavi(age)) return true;
        s = was;
        return false;
    }
    void Repair() {   // (a file edited by hand: Navi goes back on Right)
        for (std::size_t age = 0; age < kAges; ++age) {
            if (!HasNavi(age)) at[age][kPlain][kRight] = {Kind::navi, {}};
        }
    }
};

// The options line's value (LICHII_COOP_DPAD): one "age.direction:word" per slot that is not the default, commas between
// ("adult.l+up:Bow,child.down:@nothing"); empty while nothing is changed.
inline std::string Write(const Choices& c) {
    const Choices def;
    std::string out;
    for (std::size_t a = 0; a < kAges; ++a) {
        for (std::size_t l = 0; l < kLayers; ++l) {
            for (std::size_t d = 0; d < kDirCount; ++d) {
                const Slot& s = c.at[a][l][d];
                if (s == def.at[a][l][d]) continue;
                if (!out.empty()) out.append(",");
                out.append(kAgeWord[a]).append(".").append(kLayerWord[l]).append(kDirWord[d]).append(":");
                out.append(s.kind == Kind::item ? std::string_view(s.item) : kKindWord[static_cast<std::size_t>(s.kind)]);
            }
        }
    }
    return out;
}

// Unknown words and items are passed over: that slot keeps its default.
inline Choices Read(std::string_view text) {
    Choices c;
    while (!text.empty()) {
        const std::size_t end = text.find(',');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        const std::size_t eq = line.find(':');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = line.substr(0, eq), word = line.substr(eq + 1);
        std::optional<Slot> slot;
        for (std::size_t k = 0; k < kKindWord.size(); ++k) {
            if (word == kKindWord[k]) slot = Slot{static_cast<Kind>(k), {}};
        }
        if (!slot && ItemIndex(word)) slot = Item(word);
        if (!slot) continue;
        for (std::size_t a = 0; a < kAges; ++a) {
            for (std::size_t l = 0; l < kLayers; ++l) {
                for (std::size_t d = 0; d < kDirCount; ++d) {
                    if (key == std::string(kAgeWord[a]) + "." + std::string(kLayerWord[l]) + std::string(kDirWord[d])) {
                        c.at[a][l][d] = *slot;
                    }
                }
            }
        }
    }
    c.Repair();
    return c;
}

// The settings page's next choice for a slot, round at both ends: the four actions, Nothing, then the age's items the
// player has (`owned`, a bit per kItems row). An assigned item no longer owned is passed on from as if after Nothing.
inline Slot Next(const Slot& now, std::size_t age, std::uint64_t owned, int step) {
    std::vector<Slot> list;
    for (std::size_t k = 0; k < kKindWord.size(); ++k) list.push_back({static_cast<Kind>(k), {}});
    std::size_t at = static_cast<std::size_t>(Kind::nothing);
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if ((owned >> i & 1) != 0 && (age == kChild ? kItems[i].child : kItems[i].adult)) list.push_back(Item(kItems[i].name));
    }
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == now) at = i;
    }
    return list[(at + (step < 0 ? list.size() - 1 : 1)) % list.size()];
}

// A given press lasts at least this long, so the game's own frame sees it; short of a seed's hold (15 steps, 250 ms).
inline constexpr std::uint64_t kTapMs = 80;
// The item button takes the item on the game's next frames; after this long without it the press is dropped.
inline constexpr std::uint64_t kItemWaitMs = 500;

struct In {
    std::uint64_t buttons = 0;
    std::uint64_t now_ms = 0;
    bool play = false;                  // free play: no menu, event, ocarina or load
    std::optional<std::size_t> age;     // not known: everything passes
    std::string_view on_zr;             // the item on ZR now
    std::uint64_t owned = kAllItems;    // a bit per kItems row: an item not owned does nothing, ZR keeps its own
};
struct Out {
    std::uint64_t buttons = 0;
    std::string want;   // put this item on ZR (asked until it is there); empty: nothing asked
};

// One player's pad, step by step. One slot runs at a time: a second direction pressed meanwhile is hidden, no more.
class Pad {
public:
    Out Step(const Choices& c, const In& in) {
        const std::uint64_t pressed = in.buttons & ~last_;
        last_ = in.buttons;
        hidden_ &= in.buttons;   // (let go: the next press is judged anew)
        const bool ours = in.play && in.age.has_value();
        // (the randomizer's own chord: both sticks in and Up or Down)
        const bool chord = (in.buttons & kStickInL) != 0 && (in.buttons & kStickInR) != 0;
        if (ours) {
            if ((pressed & kL) != 0 && c.AnyWithL(*in.age)) hidden_ |= kL;
            for (std::size_t d = 0; d < kDirCount && !chord; ++d) {
                if ((pressed & kDirBit[d]) == 0) continue;
                const std::size_t layer = (hidden_ & kL) != 0 ? kWithL : kPlain;
                if (layer == kPlain && c.Untouched(*in.age, d)) continue;
                hidden_ |= kDirBit[d];
                if (!run_) Begin(c.at[*in.age][layer][d], d, in);
            }
        }
        Out out;
        out.buttons = in.buttons & ~hidden_;
        if (run_ && !ours) run_ = false;   // (a menu or an event came up: nothing more is given)
        if (run_) Run(in, out);
        return out;
    }

    // L is held and is the second layer's.
    bool with_l() const { return (hidden_ & kL) != 0; }

private:
    void Begin(const Slot& slot, std::size_t dir, const In& in) {
        if (slot.kind == Kind::nothing) return;
        if (slot.kind == Kind::item) {
            const auto i = ItemIndex(slot.item);
            if (!i || (in.owned >> *i & 1) == 0) return;
        }
        run_ = true;
        slot_ = slot;
        from_ = kDirBit[dir];
        since_ = in.now_ms;
        given_ = slot.kind != Kind::item;
    }
    void Run(const In& in, Out& out) {
        const bool held = (in.buttons & from_) != 0;
        if (!given_) {
            if (in.on_zr != slot_.item) {
                if (in.now_ms - since_ >= kItemWaitMs) run_ = false;
                else out.want = slot_.item;
                return;
            }
            // (ZR held by the player already: let it go for this step, so the game sees a new press)
            given_ = true;
            since_ = in.now_ms;
            if ((in.buttons & kZR) != 0) {
                out.buttons &= ~kZR;
                return;
            }
        }
        // An item and Navi are held as long as the direction is (aiming; Return with Navi). Masks, boots and the
        // ocarina are a short press.
        const bool holds = slot_.kind == Kind::item || slot_.kind == Kind::navi;
        if (in.now_ms - since_ >= kTapMs && !(holds && held)) {
            run_ = false;
            return;
        }
        out.buttons |= slot_.kind == Kind::item ? kZR : kDirBit[static_cast<std::size_t>(slot_.kind)];
    }

    std::uint64_t last_ = 0, hidden_ = 0, from_ = 0, since_ = 0;
    bool run_ = false, given_ = false;
    Slot slot_;
};

}  // namespace CoopDpadSlots
