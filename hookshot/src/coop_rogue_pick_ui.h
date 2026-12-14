// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage: the pick-of-3 screen (reports/design-rogue-levelup.md section 2; phase P0), hidden: only with
// LICHII_COOP_ROGUE_DEV=1, no menu row. Without it nothing here runs (the pad and chat lines go on as before) and the
// screen is never made (coop_rogue_screens.h: its row has no LifetimeGroup).
//
// The pack's CoopRoguePick_00 (tools/puppet_pack/rogue_ui.py) is the game's item choice layout ShortCut_01 (its list
// part Pa_SlideListB_00 with the fixed cursor, arrows and the name T_Text_00; the Select / Back guides) with 3 slots
// Pa_RogueSlot_00..02 of the game's PaItemBtn_00 in a row (the middle one under the cursor) and two lines of the game's
// text Pa_RogueLine_0 (heading) / Pa_RogueLine_1 (timer), on a screen of the banner's class UISimpleInfoScreen (reads
// no pad, fills nothing). Screen opens it (vtable slot 5), writes it each frame on the game's thread from the pick's
// View (coop_rogue_pick.h: the 3 offers rotated so the cursor's sits in the middle) and closes it (slot 6); found by
// the class's vtable AND our own pane Pa_RogueSlot_00 (no game screen has it); never a screen not ours.
//
// Dev (P0): "/rogue pick" in the chat box (never sent), or L + R + D-pad Up held 1 s, queues a pick of 3 offers rolled
// from a 6-row dev table (CoopRogueLevel::Roll); the screen is made, then opened; Left / Right turn it, A takes the
// offer: 'rogue: pick <i> <id> <name>' in the log, it closes, the pad is Link's again once A is let go, and the screen
// is unloaded. Link stands still while it is open (every button and both sticks held). At timer 0 the auto-pick.
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_native_ui.h"
#include "coop_rogue_pick.h"
#include "coop_rogue_screens.h"

namespace CoopRoguePickUi {

inline constexpr const char* kScreen = "CoopRoguePick_00";
inline constexpr const char* kOwnPane = "Pa_RogueSlot_00";   // only our layout has it (how the screen is found)
inline constexpr const char* kNamePath = "Pa_SlideListB_00/T_Text_00";
inline constexpr const char* kArrowLeftPath = "Pa_SlideListB_00/N_Arrow_00";
inline constexpr const char* kArrowRightPath = "Pa_SlideListB_00/N_Arrow_01";
inline constexpr const char* kSlotPicture = "N_ReplaceIcon_00";
inline constexpr const char* kSlotCount = "N_Num_00";
inline constexpr int kLines = 2;
std::string SlotPath(int slot);                     // "Pa_RogueSlot_01"
std::string LineText(int line, int box);            // "Pa_RogueLine_1/T_Text_00" (box 0) or ".../T_Text_01"

// What one frame writes (pure, tested).
struct Shown {
    std::array<bool, CoopRoguePick::kSlots> slots{};
    bool arrows = false;
    std::string name;                               // under the cursor
    std::array<std::string, kLines> lines;          // heading, timer
    bool operator==(const Shown&) const = default;
};
Shown ShownFor(const CoopRoguePick::View& v);

// The screen's fill (the game's thread only).
class Screen {
public:
    // Each frame: `screen` the live screen (0: none), `shown` what it shows (none: closed). Opens, fills, closes.
    void Step(CoopNativeUi::Game& game, std::uint64_t screen, const std::optional<Shown>& shown);
    bool IsOpen() const { return open_; }
    std::vector<std::string> TakeLines() { return std::exchange(lines_, {}); }

    static constexpr std::size_t kPathBytes = 128;
    static constexpr std::size_t kOutAt = kPathBytes;
    static constexpr std::size_t kTextsAt = kPathBytes + 16;
    static constexpr std::size_t kTextBytes = 128;
    static constexpr std::size_t kTexts = 16;
    static constexpr std::size_t kBlockBytes = kTextsAt + kTexts * (sizeof(CoopNativeUi::Ref) + kTextBytes);

private:
    std::uint64_t Path(CoopNativeUi::Game& game, std::uint64_t layout, const std::string& path);
    bool SetText(CoopNativeUi::Game& game, std::uint64_t pane, const std::string& text);
    bool Fill(CoopNativeUi::Game& game, std::uint64_t screen, const Shown& s, bool all);
    void Say(const std::string& line);

    std::uint64_t block_ = 0, layout_ = 0;
    std::array<std::uint64_t, CoopRoguePick::kSlots> slot_{}, picture_{}, count_{};
    std::array<std::array<std::uint64_t, 2>, kLines> line_{};
    std::uint64_t name_ = 0, left_ = 0, right_ = 0;
    bool open_ = false;
    std::uint64_t open_screen_ = 0;
    std::optional<Shown> shown_;
    std::size_t next_text_ = 0;
    std::vector<std::string> lines_, said_;
};

// The dev trigger, the pick and the screen together. OnPad from the pad's thread; Request from the chat box's; Step on
// the game's thread (all under one lock).
class Dev {
public:
    void Request();                                 // a pick asked (chat line or chord)
    void Notice(std::string line);                  // a line for the player
    std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms);
    void Step(CoopNativeUi::Game& game, std::uint64_t now_ms, std::string_view build, bool solo);
    std::vector<std::string> TakeLines();
    std::vector<std::string> TakeNotices();         // lines for the player (the module's LocalNotice)
    bool TakeHeapAsk();
    CoopRogueScreens::State ScreenState();
    bool Busy();                                    // a pick open or waiting, or the screen still made

private:
    void Chosen(const CoopRoguePick::Chosen& c);

    std::mutex mutex_;
    CoopRoguePick::Picker picker_;
    CoopRogueScreens::Lifetime life_{kScreen, kOwnPane};
    Screen screen_;
    int requests_ = 0, level_ = 1;
    std::uint64_t chord_since_ = 0;
    bool chord_fired_ = false;
    std::uint64_t seed_ = 0x5eed;
    std::vector<std::string> lines_;
    std::vector<std::string> notices_;
};

inline constexpr std::uint64_t kChordMs = 1000;
inline constexpr std::uint64_t kPadL = 1ull << 6, kPadR = 1ull << 7, kPadUp = 1ull << 13;

// LICHII_COOP_ROGUE_DEV=1 (read once).
bool DevOn();
// The chat box's line: true when it was a /rogue command (done here, not sent). Always false without the dev switch.
bool OnChat(const std::string& text);
// The pad chain's step (coop_hookshot.cpp hos_coop_pad, before the forms' OnPad): as it came without the dev switch.
std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms) noexcept;
// NativeStep's step: nothing without the dev switch. Returns true when the screens' heap should be read now.
bool Step(CoopNativeUi::Game& game, std::uint64_t now_ms, std::string_view build, bool solo);
Dev& TheDev();

}  // namespace CoopRoguePickUi
