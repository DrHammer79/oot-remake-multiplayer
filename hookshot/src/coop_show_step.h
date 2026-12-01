// SPDX-License-Identifier: GPL-3.0-or-later
// Row 379 (one-frame flash): how our panes are shown and hidden, shared by the party HUD (coop_party_hud.cpp), the
// map icons (coop_map_icons.cpp) and the name tags (coop_native_tags.cpp FadeShow).
//
// The game's layout calc (main+0x1526240) skips a hidden pane and everything under it, and our frame hook runs after
// that calc and before the draw (docs/native-puppets.md). So a pane shown in the hook is drawn that frame with what its
// LAST visible calc left (place, size, animation, alpha). A pane therefore never goes from shown straight to hidden:
// its own alpha goes to 0 first while it is still visible (the calc keeps alpha 0), and it is hidden at the next step.
// Shown again, its one stale frame is that alpha 0 (nothing drawn); the next calc has its new place and alpha.
// `shown`: -1 unknown, 0 hidden, 1 shown, 2 fading (visible, own alpha 0, hidden at the next step).
#pragma once

namespace CoopShowStep {

enum class ShowStep { kNone, kShow, kFadeOut, kHide };

inline ShowStep NextShow(int shown, bool want) {
    if (want) return shown == 1 ? ShowStep::kNone : ShowStep::kShow;   // (2: still visible, shown again at once)
    if (shown == 0) return ShowStep::kNone;
    return shown == 2 ? ShowStep::kHide : ShowStep::kFadeOut;          // (-1 too: it may be visible)
}

}  // namespace CoopShowStep
