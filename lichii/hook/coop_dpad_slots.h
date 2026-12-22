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

// The file: one "age.direction=word" line per slot that is not the default ("adult.l+up=Bow", "child.down=@nothing").
inline std::string Write(const Choices& c) {
    const Choices def;
    std::string out;
    for (std::size_t a = 0; a < kAges; ++a) {
        for (std::size_t l = 0; l < kLayers; ++l) {
            for (std::size_t d = 0; d < kDirCount; ++d) {
                const Slot& s = c.at[a][l][d];
                if (s == def.at[a][l][d]) continue;
                out.append(kAgeWord[a]).append(".").append(kLayerWord[l]).append(kDirWord[d]).append("=");
                out.append(s.kind == Kind::item ? std::string_view(s.item) : kKindWord[static_cast<std::size_t>(s.kind)]);
                out.append("\n");
            }
        }
    }
    return out;
}

// Unknown lines and items (`known(name)`) are passed over: that slot keeps its default.
template <class Known>
Choices Read(std::string_view text, Known&& known) {
    Choices c;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = line.substr(0, eq), word = line.substr(eq + 1);
        std::optional<Slot> slot;
        for (std::size_t k = 0; k < kKindWord.size(); ++k) {
            if (word == kKindWord[k]) slot = Slot{static_cast<Kind>(k), {}};
        }
        if (!slot && known(word)) slot = Item(word);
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
                if (!run_) Begin(c.at[*in.age][layer][d], d, in.now_ms);
            }
        }
        Out out;
        out.buttons = in.buttons & ~hidden_;
        if (run_ && !ours) run_ = false;   // (a menu or an event came up: nothing more is given)
        if (run_) Run(in, out);
        return out;
    }

private:
    void Begin(const Slot& slot, std::size_t dir, std::uint64_t now_ms) {
        if (slot.kind == Kind::nothing) return;
        run_ = true;
        slot_ = slot;
        from_ = kDirBit[dir];
        since_ = now_ms;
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
