/* SPDX-License-Identifier: GPL-3.0-or-later
   An enemy copy's animation speed on Hookshot (oot-remake-multiplayer; patch 0104, patches-v4 0099).

   A copy (another player's enemy in our game) runs its animation at its owner's speed, so a faked swing of a randomizer
   seed is the same on every screen (lichii/hook/coop_copy_rate.h).

   Read on main e0f3ccfa:
   - 0 the AS controller's advance of its slots main+0x37b7250 (x0 the controller, s0 the frames to go; void). Slot 0 is
     the pointer at [controller + 0x20]; the advance multiplies by the slot's rate, the float at slot + 0xd4, which AI
     nodes write every frame. Phase 0 puts the owner's rate there, phase 1 the slot's own back.
   The function always runs (phase 0 answers 0). Wrap id 0 was the last one free. Plain C; Hookshot's
   host/hos_coop_slot_advance.h is the same file (tests/hookshot/module_test.cpp checks it). */
#ifndef HOS_COOP_SLOT_ADVANCE_H
#define HOS_COOP_SLOT_ADVANCE_H

#define HOS_COOP_WRAP_SLOT_ADVANCE 0u        /* main+0x37b7250: the AS controller's advance (x0 the controller) */
#define HOS_COOP_SLOT_ADVANCE_SLOTS 0x20u    /* controller + 0x20: its slots; the first word points to slot 0 */
#define HOS_COOP_SLOT_ADVANCE_RATE 0xd4u     /* slot + 0xd4: its rate, a float */

#endif
