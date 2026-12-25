// SPDX-License-Identifier: GPL-3.0-or-later
//
// The race clock on screen (lichii/hook/coop_race_clock.h): the clock and the split lines on the pack's
// CoopRogueHud_00 (the game's mini-game timer and its Number font), the result card on CoopRogueResult_00 (the game's
// Game Over card). Race mode and a Trial run are never on together, so the screens are free. No pack change.
#pragma once

#include <cstdint>
#include <string_view>

#include "coop_native_ui.h"

namespace CoopRaceClockGame {

// The game's thread, each frame. True when a screen was made or unloaded (the heap line).
bool Step(CoopNativeUi::Game& game, std::uint64_t now_ms, std::string_view build, bool solo);
// The pad: nothing moves Link during the countdown; the open card's A closes it. menu_up: the menus keep the pad.
std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms, bool menu_up) noexcept;

}  // namespace CoopRaceClockGame
