// SPDX-License-Identifier: GPL-3.0-or-later
//
// The race clock on screen (lichii/hook/coop_race_clock.h): the clock and the split lines on the pack's
// CoopRogueHud_00 (the game's mini-game timer and its Number font), the result card on CoopRogueResult_00 (the game's
// Game Over card). Race mode and a Trial run are never on together, so the HUD is free; the
// card's screen is also the dungeon report's (coop_dungeon_card_game.h): one waits for the other.
#pragma once

#include <cstdint>
#include <string_view>

#include "coop_native_ui.h"

namespace CoopRaceClockGame {

// The game's thread, each frame. True when a screen was made or unloaded (the heap line).
bool Step(CoopNativeUi::Game& game, std::uint64_t now_ms, std::string_view build, bool solo);
// The card's screen is being made, open or closing: the dungeon report waits. Any thread.
bool CardUp() noexcept;
// The card's screen while it is open, else 0 (what stands behind it is hidden: coop_card_cover.h).
std::uint64_t OpenScreen();
// The card has the pad, as CoopDungeonCardGame::PageOpen.
bool PageOpen() noexcept;
// The pad: nothing moves Link during the countdown; the open card's A closes it. menu_up: the menus keep the pad.
std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms, bool menu_up) noexcept;

}  // namespace CoopRaceClockGame
