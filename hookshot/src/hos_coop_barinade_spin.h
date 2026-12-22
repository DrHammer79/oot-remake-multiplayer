/* SPDX-License-Identifier: GPL-3.0-or-later
   Barinade's jellyfish at different players on Hookshot (oot-remake-multiplayer, boss-pieces; patch 0105, patches-v4
   0100).

   As he spins, Barinade throws his jellyfish ring out at one player: his SpinAttack works out the level direction from
   him to that player and the distance once per step, and every jellyfish reads the same four floats. In a fight played
   together with the host's Enhancement option on, the module puts each jellyfish's own player there before the game's
   function runs for it (lichii/hook/coop_barinade_spin.h). The function always runs; else nothing is written.

   Read on main e0f3ccfa:
   - 20 the SpinAttack's work on one jellyfish, main+0x2635c80 (x0 the closure, x1 the jellyfish's handle). The closure:
     +8 the SpinAttack node (Barinade is [[[node + 8] + 8] + 0x1f0]), +0x10 the step's captures, +0x18 -> the s32 index
     of the jellyfish before this one (-1 at the first). The captures: +0x10 the direction (x, y 0, z), +0x1c how far.
   The id 20 is also the first pad site's (hos_coop_player.h). A pad site calls the module only at phase 2, a wrap only
   at 0 and 1, so neither sees the other's; a pad site has no bit in the hello's mask, so bit 20 there is this wrap's.
   Plain C; Hookshot's host/hos_coop_barinade_spin.h is the same file (tests/hookshot/module_test.cpp checks it). */
#ifndef HOS_COOP_BARINADE_SPIN_H
#define HOS_COOP_BARINADE_SPIN_H

#define HOS_COOP_WRAP_BARINADE_SPIN 20u         /* main+0x2635c80: his SpinAttack's work on one jellyfish */
#define HOS_COOP_BARINADE_SPIN_NODE 0x08u       /* closure + 8: the node; -> + 8 -> + 8 -> + 0x1f0 the actor */
#define HOS_COOP_BARINADE_SPIN_ACTOR 0x1f0u
#define HOS_COOP_BARINADE_SPIN_CAPTURES 0x10u   /* closure + 0x10: the step's captures */
#define HOS_COOP_BARINADE_SPIN_INDEX 0x18u      /* closure + 0x18: -> the last jellyfish's index */
#define HOS_COOP_BARINADE_SPIN_AIM 0x10u        /* captures + 0x10: f32 x, y, z, distance */
#define HOS_COOP_BARINADE_SPIN_PLACE 0x31cu     /* actor + 0x31c: his position (f32 x, y, z) */

#endif
