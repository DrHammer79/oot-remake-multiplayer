# The other player's Link as a real second Player

Status: OFF by default (a test switch, `LICHII_COOP_NATIVE_PLAYER=1`): not yet on par with the puppet (no slot
colour, no sword/roll/item animations: movement only) and never run in a game. When on: Hookshot
(patch 0017's input wraps), for players with Link's own look only; the puppet from the puppet pack
(docs/puppet.md) stays for everyone else, on the emulator, and for the whole session after any failure.
The wider plan (bodies, lifting, bombs changing hands, PvP on real bodies) and how this real-Player
track fits in it: [native-puppets.md](native-puppets.md).

## Why

Today another player is a stripped copy of Link from a pack made on each player's PC, posed from
outside (about 300 bones, 30 times a second, about 160 KB/s for each player). The target is the
game's own `Player_Child` / `Player_Adult`, created by the game's own create path and run by the
game's own player code from the other player's buttons and sticks, with the position corrected.
Animation, equipment, items in hand, the Ocarina and riding then come from the game itself, and a
player sends tens of bytes a frame, which is what 16 players need.

## What is known (read from the game's code, build e0f3ccfa; not yet run)

- **Who "the player" is.** The game's own lookup (main+0x37cca0, 15 callers) reads the player
  preload lists, not a name: a Player made later by a direct create request is in none of the
  records, so the camera, the HUD and the save code keep finding the local Link.
- **No "active player" global.** The three globals the Player code writes (GOT 0x4c7e838,
  0x4c7eb20, 0x4c838a0) are type-information statics filled once behind a guard. Nothing to hook.
- **Where the Player reads the pad.** Two functions, each with one caller:
  - buttons: main+0x279ce80(out), called from the node update main+0x279cda0;
  - sticks: main+0x279e2c0(out), called from main+0x279e1e0 (`ExecutePlayerCalcStick`).

  Both ask the controller manager (`[[GOT 0x4c7ef30]]`) for controller 0 through
  main+0x3b25e00(manager, index 0, hash of "Player") and copy from it: held, pressed and released
  button words at +0x8, +0xc and +0x114, the sticks at +0x128 and +0x120. In both callers x19 is
  the AI node, and the node's actor is `[[[node+8]+8]+0x1f0]`. Both skip the read when
  main+0x3025850 says input is off.
- So a second Player made with nothing else changed reads controller 0: it would move with the
  local Link. The input has to be given per actor at those two functions.

## Steps

1. **A second Player, left alone** (`LICHII_COOP_NATIVE_PLAYER=1`, with `LICHII_COOP_TEST_PUPPET=1`
   for one beside you without a second game). The Director creates `Player_<Age>` as it creates the
   pack puppet and then makes no call and no write on it. The log line `native player: second ...`
   says once a second (on a change) or every 5 s: its state and place, its Player, Life and Physics
   components, who the game's own lookup says the player is, whether the second one moved and
   whether it moved with the local Link, and the size of the preload lists. This run answers what
   breaks: camera, HUD, saving, input.
2. **Its own input.** Two rows in the function-wrap list of the world hooks (Hookshot patch 0017 in this repo, the draft 0010 renumbered,
   wrap ids 16 and 17) at the two functions above. On the sending game the wrap copies what the game
   read for the local Link; on the receiving game it fills the same bytes in for the second Player
   and skips the controller read. One game build, with the next batch of hooks.
3. **Correction.** Position, rotation and the few states that must not drift, set through the
   game's own setters.
4. **The switch.** The puppet code uses the real Player when it is proven, the pack puppet stays as
   the fallback.
5. **Numbers** for 16 players.

## What a copy is given (row 11, P6)

- **Only the move stick.** The buttons' read (main+0x279ce80) fills three words from the controller
  (sead-style ControllerBase update, main+0x3483680 and main+0x36a228: hold at +0x114 is set, then
  +8 = hold & ~previous, +0xc = previous & ~hold): out+0x18 the buttons **pressed** this frame (from
  +8), out+0x1a those **held** (from +0x114), out+0x1c those **released** (from +0xc). The bit
  order is in `coop_player_input.h`; which pad button each bit is was not proven in a game, so no
  button is passed on: pressed, held and released are 0 for a copy, sent and received
  (`CoopPlayerInput::MovementOnly`, `tests/lichii/native_input_test.cpp`). A copy can therefore not
  open a door, start a talk, play the Ocarina or use an item of the viewer's save. It walks, runs,
  and jumps off ledges by itself (the game's own jumps come from the stick); sword swings, rolls,
  items and targeting are not shown on it yet.
- **Never the camera stick**, and the local game's menus or events do not stop it (wrap 18).
- **Only where the real Player shows them as they are** (`Planner::NativeShows`): no character,
  colour, tunic or look copy of their own, shown and not riding, not in PvP on real bodies, not
  held by our Link, and not in a scene with stealth guards (the quiet copy). Everyone else: the
  usual puppet.
- **Per-session fallback** (logged once, `coop: native player:`): a create that never came, a
  missing component, the game taking it for its own player, an actor class without the known
  setter, or 90 frames in a row put back on its player's place -> every copy is the usual puppet
  until the next session.
- **Not covered by the mask** (owner's rc check): what a real Player does by touching things with
  its body in the viewer's game (pushing a block, stepping on a floor switch, walking over a rupee
  or a heart) is not known.

## The switch

| Variable | Effect |
|---|---|
| (not set) or `0` | every copy is the usual puppet (as 0.12.0) |
| `LICHII_COOP_NATIVE_PLAYER=1` | as above, on Hookshot only (the emulator has no input wraps) |

`LICHII_COOP_PUPPET_ACTOR` still overrides the actor name.
