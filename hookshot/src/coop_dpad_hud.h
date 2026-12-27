// SPDX-License-Identifier: GPL-3.0-or-later
//
// The HUD's D-pad with the player's own choices (coop_dpad_slots.h): the game's own icon objects of its D-pad
// (PlayerStatus_00 > Pa_GuideCross_00) are given the assigned items' icon names through the game's own set, as the game
// names them. Nothing of ours is drawn or made. No choice changed: nothing is read or called.
//  - Up, Down and Left each have an icon part (Pa_ReplaceIcon_00: a picture and its shadow). Right is Navi's own art
//    (N_Navi_00), with no icon part, and the game has no Navi icon: another choice on Right, or Navi on another
//    direction, shows no picture (a known limit).
//  - The game's icon object (coop_native_icon.h) is found in its screen's icon list: [[layout+0x28]+0x280] holds two
//    lists (loaded, loading) of the objects, linked at object+8; ours is the one on our pane with the icon's vtable.
//  - With nothing of its own for a direction (no mask, boots or ocarina) the game hides that direction's parts and gives
//    no name: they are shown while our picture is there, and hidden again after it if the game still has nothing (A281).
//  - Before Navi's guide the game keeps the whole cross closed (coop_dpad_game.cpp, kNaviGuideHash). It is left so, as
//    without co-op, and the log says it: the pictures are set and show once the game opens the cross.
//  - A name the game sets itself is kept as the game's own (for the way back, and for the masks, boots or ocarina put on
//    another direction) and ours is set again.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_dpad_slots.h"
#include "coop_native_ui.h"

namespace CoopDpadHud {

namespace addr {   // (build e0f3ccfa; the part set's words are checked before the first call)
inline constexpr std::uint64_t kLayoutScreen = 0x28;   // layout+: what holds the icon list
inline constexpr std::uint64_t kIconLists = 0x280;     // that+: the two lists
inline constexpr std::array<std::uint64_t, 2> kListHead{0x08, 0x20};   // lists+: a list's end node; its first at +8
inline constexpr std::uint64_t kNode = 0x08;           // icon object+: its node {before, next}
inline constexpr std::uint64_t kNameAt = 0x38;         // icon object+: its name's text
}  // namespace addr

// What a direction shows. `game`: the picture the game gives its own action there (Up masks, Down boots, Left ocarina).
struct Show {
    enum class Kind : std::uint8_t { own, game, icon, blank } kind = Kind::own;   // own: the direction is left alone
    std::size_t from = 0;   // game: the direction whose picture it is
    std::string icon;       // icon: a name of UI/Tex/Icon
    bool operator==(const Show&) const = default;
};
using Shows = std::array<Show, CoopDpadSlots::kDirCount>;

// The game's icon name of an item: its IsGet flag's (the arrows: Item_Arrow_*); a bottle is the empty one (what is in it is not followed).
std::string IconOf(const CoopDpadSlots::ItemRow& row);
// `with_l`: L is held and used as the second layer. An item not owned does nothing, so it shows nothing.
Shows ShowsFor(const CoopDpadSlots::Choices& choices, std::size_t age, bool with_l, std::uint64_t owned);

class Hud {
public:
    // The game's thread, each frame. `layout`: the player status screen's while it runs, 0 none.
    // `cross`: the game has its D-pad on the HUD (CoopDpad::Seen::cross); only told in the log, the cross is the game's.
    void Step(CoopNativeUi::Game& game, std::uint64_t layout, const Shows& shows, bool cross = true);
    std::vector<std::string> TakeLines() { return std::exchange(lines_, {}); }

private:
    struct Dir {
        std::uint64_t icon = 0, shadow = 0;   // the game's icon objects (Right: none)
        std::uint64_t pane = 0;               // hidden while the direction is blank
        std::string game_name, ours;
        bool hidden = false;
        struct Part {
            const char* path = "";
            std::uint64_t pane = 0;
            bool opened = false;   // the game had it hidden, we show it
        };
        std::vector<Part> parts;               // what the picture sits in, outside first
        std::string closed_name;               // the game's name when it had them hidden
        int said = 0;                          // the log's steps: 0 nothing opened yet
    };
    bool Find(CoopNativeUi::Game& game, std::uint64_t layout);
    std::uint64_t Path(CoopNativeUi::Game& game, std::uint64_t layout, const std::string& path, std::uint64_t& holder);
    std::uint64_t IconOn(CoopNativeUi::Game& game, std::uint64_t holder, std::uint64_t pane);
    std::string NameOf(CoopNativeUi::Game& game, std::uint64_t icon);
    void SetName(CoopNativeUi::Game& game, Dir& dir, const std::string& name);
    void ClearName(CoopNativeUi::Game& game, Dir& dir);
    void Hide(CoopNativeUi::Game& game, Dir& dir, bool hide);
    void Open(CoopNativeUi::Game& game, Dir& dir);
    void Close(CoopNativeUi::Game& game, Dir& dir);

    std::array<Dir, CoopDpadSlots::kDirCount> dirs_;
    std::uint64_t block_ = 0, layout_ = 0;
    bool cross_ = true;   // as last told
    bool stale_ = true;   // the objects are looked up again before the next call
    int usable_ = -1;   // the part set's words: -1 not read, 0 another build, 1 as checked
    std::vector<std::string> lines_;
};

}  // namespace CoopDpadHud
