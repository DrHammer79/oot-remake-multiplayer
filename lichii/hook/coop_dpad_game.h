// SPDX-License-Identifier: GPL-3.0-or-later
//
// The D-pad's own slots in the game (coop_dpad_slots.h has the rules): the present frame reads what the pad step needs
// (free play, Link's age, the item on ZR, the items owned) and puts an asked item on ZR through the game's own Enum
// queue; the pad hook runs the step, last in its order. This player's own setting: never sent, solo too.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "coop_dpad_slots.h"

namespace coop::host {
class WritableGameMemory;
}

namespace CoopDpad {

// The choices (LICHII_COOP_DPAD), at once. Any thread.
void SetChoices(const CoopDpadSlots::Choices& choices);

// Any choice is not the game's own. Any thread.
bool Changed();

// Present thread, each frame, in a session and alone (coop_hook.cpp DpadFrame). `memory` null or `play` false: the whole pad is the game's.
void Frame(coop::host::WritableGameMemory* memory, bool play, std::optional<bool> adult, std::uint64_t now_ms);

// Pad thread: what the game gets.
std::uint64_t OnPad(std::uint64_t buttons, std::uint64_t now_ms);

// For the settings page: Link's age and the items owned (a bit per kItems row), nothing while no save is loaded.
struct Seen {
    std::size_t age = CoopDpadSlots::kChild;
    std::uint64_t owned = 0;
    bool cross = true;   // the game has its D-pad on the HUD in this save (kNaviGuideHash)
};
std::optional<Seen> See();

// For the HUD's D-pad: the choices and whether L is held for the second layer.
struct Now {
    CoopDpadSlots::Choices choices;
    bool with_l = false;
    Seen seen;
};
std::optional<Now> SeeNow();

}  // namespace CoopDpad
