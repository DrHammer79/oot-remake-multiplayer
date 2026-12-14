// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage: the run HUD (reports/design-rogue-levelup.md 4.2; phase P2) and the text screen it shares with the
// result card (coop_rogue_result.h).
//
// The pack's CoopRogueHud_00 (tools/puppet_pack/rogue_ui.py) is the game's mini-game timer layout MiniGameTimer_00 (its
// frame W_Base_01 and the time T_NumLoop_00 in the game's Number font) with three copies of its own text pane T_Good_00
// under the frame (T_RogueHud_00..02: wave, level, my picks), on a screen of the banner's class UISimpleInfoScreen
// (reads no pad, fills nothing). It is made with the pick screen when I arrive in the arena and unloaded at my run's
// end (coop_rogue_levels.cpp, coop_rogue_screens.h Lifetime), opened 'direct' (slot 5 mode 3: up at once) and written
// each frame on the game's thread: "12:34", "Wave 7", "Level 5   34 / 60", "Bomb Bloom 2, Heart Container 1 +3".
// Found by the class's vtable AND our own pane T_RogueHud_00 (no game screen has it); never a screen not ours.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_native_ui.h"
#include "coop_rogue_run.h"
#include "coop_text_slots.h"

namespace CoopRogueHud {

inline constexpr const char* kScreen = "CoopRogueHud_00";
inline constexpr const char* kOwnPane = "T_RogueHud_00";    // only our layout has it (how the screen is found)
inline constexpr const char* kTimePane = "T_NumLoop_00";
inline constexpr int kLines = 3;                            // rogue_ui.HUD_LINES
// A line's width in CoopNativeUi::Width units (hundredths of an em): the line box is 1600 wide at the font's size 44
// (36 em), less a margin.
inline constexpr std::size_t kLineWidth = 3400;
std::string LinePane(int line);                             // "T_RogueHud_01"
std::vector<std::string> Panes();                           // the time, then the lines (TextsFor's order)

// The run's clock as the HUD shows it: "0:00", "12:34", "1:02:03".
std::string Clock(std::uint32_t ms);
// Items joined by ", " while the line stays within width (CoopNativeUi::Width), the rest as " +N".
std::string Fit(const std::vector<std::string>& items, std::size_t width);

struct Words {   // (the glue gives them through CoopI18n::Tr)
    std::string wave = "Wave", level = "Level", ready = "Get ready!";
};
// What the HUD shows: [time, wave line, level line, my picks line] (pure, tested).
std::vector<std::string> TextsFor(const CoopRogue::RunInfo& run, const std::vector<std::string>& picks,
                                  const Words& words);

// A screen of ours whose panes are found by name and given texts (the game's thread only). Each pane has its own
// text slots (CoopTextSlots: a text box keeps our pointer, so a slot is never written while it is shown or just was).
class TextScreen {
public:
    static constexpr std::size_t kSlotsPerPane = 3;
    static constexpr std::size_t kTextBytes = 192;
    static constexpr std::size_t kNameBytes = 64;
    static constexpr std::size_t kSlotBytes = sizeof(CoopNativeUi::Ref) + kTextBytes;

    // tag: the log's name ("hud"); panes: the text panes' names; open_mode: slot 5's mode.
    TextScreen(std::string tag, std::vector<std::string> panes, std::uint64_t open_mode)
        : tag_(std::move(tag)), panes_(std::move(panes)), mode_(open_mode), pane_(panes_.size()), rot_(panes_.size()),
          set_(panes_.size()) {}

    // Each frame: screen the live screen (0: none yet), texts one per pane (none: closed). Opens, writes, closes.
    void Step(CoopNativeUi::Game& game, std::uint64_t screen, const std::optional<std::vector<std::string>>& texts,
              std::uint64_t now_ms);
    bool IsOpen() const { return open_; }
    std::vector<std::string> TakeLines() { return std::exchange(lines_, {}); }
    std::size_t BlockBytes() const { return kNameBytes + panes_.size() * kSlotsPerPane * kSlotBytes; }

private:
    bool Find(CoopNativeUi::Game& game, std::uint64_t screen);
    bool Set(CoopNativeUi::Game& game, std::size_t i, const std::string& text, std::uint64_t now_ms);
    void LeaveAll(std::uint64_t now_ms);
    void Say(const std::string& line);

    std::string tag_;
    std::vector<std::string> panes_;
    std::uint64_t mode_;
    std::uint64_t block_ = 0, layout_ = 0, open_screen_ = 0, step_ = 0;
    std::vector<std::uint64_t> pane_;
    std::vector<CoopTextSlots::Rotation<kSlotsPerPane>> rot_;
    std::vector<std::optional<std::string>> set_;   // what each pane shows of ours
    bool open_ = false;
    std::vector<std::string> lines_, said_;
};

}  // namespace CoopRogueHud
