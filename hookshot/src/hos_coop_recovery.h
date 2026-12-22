/* SPDX-License-Identifier: GPL-3.0-or-later
   An enemy's waits between its attacks on Hookshot (oot-remake-multiplayer; patch 0103, patches-v4 0098).

   Against a group some mini-bosses wait less between their attacks (lichii/hook/coop_miniboss_fight.h). The game rolls
   those waits itself in two functions; the module scales what they roll, for the enemies in its table only.

   Read on main e0f3ccfa:
   - 14 the attack permission main+0xb32960 (x0 the game balance manager, x1 the request; answers in x0). The request: +0
     the asker's game balance client, +8 the kind (0 an attack), +0x28 AttackIntervalRatio, a float the rolled wait is
     multiplied by. Phase 0 scales the ratio, phase 1 puts the caller's own back.
   - 15 the counter set main+0xc28000 (x0 the actor's counter component, x1 the counter's key, x2 the number's name; void).
     It rolls the frames and stores them as a float twice in the counter: +0x20 left, +0x24 whole. Phase 1 scales both.
   Both always run (phase 0 answers 0). Plain C; Hookshot's host/hos_coop_recovery.h is the same file
   (tests/hookshot/module_test.cpp checks it). */
#ifndef HOS_COOP_RECOVERY_H
#define HOS_COOP_RECOVERY_H

#define HOS_COOP_WRAP_ATTACK_ASK 14u     /* main+0xb32960: may this enemy attack (x1 the request) */
#define HOS_COOP_ATTACK_ASK_KIND 0x08u   /* request + 8: 0 an attack */
#define HOS_COOP_ATTACK_ASK_RATIO 0x28u  /* request + 0x28: AttackIntervalRatio, a float */
#define HOS_COOP_WRAP_COUNTER_SET 15u    /* main+0xc28000: an actor's named counter set (x0 the component, x1 the key) */
#define HOS_COOP_COUNTER_LEFT 0x20u      /* counter + 0x20: frames left, a float */
#define HOS_COOP_COUNTER_WHOLE 0x24u     /* counter + 0x24: frames it was set to, a float */

#endif
