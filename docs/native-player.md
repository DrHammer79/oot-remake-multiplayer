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

## Looks on the real Player (native-look-0121)

Owner (11-29): the real Player must show every look the puppet shows: slot colour, every colour and tunic pick,
Snail's options (two-colour tunics, hair colour), gear. Read from the game's code (dump/main.plain, build e0f3ccfa);
not yet run.

**Where a puppet's look is.** Every colour co-op gives a puppet is in the textures its pack model names: the tunic
copy's tile, dark tile and other tunic textures (`CoopPuppet_<Age>_<Colour>`, `tools/puppet_pack/tunic.py`
`model_for`: the game's model with other texture names, same length, so the same layout), the vest and leather
(look-link-cs, Snail's two-colour tunic on Link), the hair copy (`Coop_<L>_Child_Hairs_Alb`), the gear copies
(`C<k>_*`, `_Look<k>` items). The puppets' wardrobes paint those copies in each player's exact colours (texture
overrides, found by the copies' marked texels). Eyes, Character Select hair on a character and the Master Sword grip
(row 277) are shader parameters (`CoopCharColours`, `CoopGearParams`). A real Player's model is `Player_<Age>`, which
names YOUR textures (the `S` letter copies, `merge_tables.py` row 202), so drawn as it is it wears your look.

**The binding is per model instance.** A model unit's material object (unit +0x108 / +0x110) keeps its own lists of
bound textures. The engine's routine main+0x34A5910 (`kSetTexture`, also the one Character Select's palette uses)
stores `{texture, descriptor slot}` at `[object + 0x50][place]` and `[object + 0x58][place]` and tail-calls the
object's update hook `[object + 0x78]` when the texture changed. The routine right after it, main+0x34A5970, sets
every place back from the material's resource (`[object]`: texture count +0xa3, list +0x18, slot
`[[texture + 0x40] + 0x90]`). So the resource is shared and the object is the instance's: one Player can draw another
model's textures while your Link and every other actor keep theirs.

**How the real Player wears it** (`lichii/hook/coop_native_look.{h,cpp}`, `CoopNativeLook::Copy`): the player's puppet
is the donor (kept made, parked out of sight). Each frame, for unit u, material m, drawn place p (< the material's
samplers, +0xa2), the real Player's place that differs from the donor's gets the donor's texture through
`kSetTexture`; a place already the same costs only reads, and one the game binds again (a tunic change) is put back
the next frame. Character Select's palette entries past the samplers are never drawn and are left alone. Gear: each
piece worn in an equipment handle (`CoopCharColours::Worn`, the same walk as Equipment Hidden) takes the donor piece's
textures in the same handle.

**What stops it** (the caller shows the puppet for that player, logged once with `Result::why`):
- `body_mismatch`: another unit, material or sampler count (for example a kit whose `Player_<Age>` is Snail's model
  against the pack's copies of the game's model, if their layouts differ: unknown until the owner's log).
- `gear_mismatch`: a piece in a handle on one side only, or another item there (the real Player wears YOUR save's
  sword, shield, tunic kind and boots: which reads choose them is native-player-0121-3's world-guard trace).
- a character picked (another model, not textures) stays the puppet.

**Wired (native-look-0121 2/n; the row 11 switch decides whether any of it runs).**
- Planner: a real Player's target names its donor (`Target::donor`: the actor the plain copy would be, with their
  tunic copy and colour) and the player's `Planner::LookKey` (age, colour, tunic copy, look copy, gear).
  `NativeShows` no longer refuses a colour, tunic copy or look copy; a character still stays the puppet.
- Director: each donor is a target of its own, number `kDonorBase` (0x40) + n, `Show::hide`: made, parked under the
  floor and deleted by the same code as a hidden puppet, so no tag, Navi, map icon, sound, lift or PvP goes with it
  (all of those go by a player number below 32 or a shown copy). It wears its player's gear while parked (only a
  donor: `Equip` still skips hidden puppets), so the real Player can take the gear textures. `NativeLooks()` lists
  each live real Player with its live donor and its block's `kNativeLook` cell.
- Hookshot (`coop_hookshot.cpp` `CopyNativeLooks`, each frame before the wardrobe): `CoopNativeLook::Dresser` runs
  `Copy` for each (64 calls each, 192 a frame), says once when a player wears their look, and refuses a player
  (`CoopPuppet::NativeLookFailed`) after a mismatch seen for 3 s without a break or no donor/model in 15 s. A refused
  player is the plain copy until their LookKey changes; the other players' real Players go on (not `NativeFailed`,
  which ends them all). Eyes, hair parameters and the grip: the real Player is already one of the wardrobe's and
  the gear parameters' targets (`DressTargets` lists every live slot).
- Until the first copy (a frame or a few after the real Player is made) it shows your look.

**Animations (native-look-0121 3/n).** The real Player is given only the move stick (above), so it shows by itself
only what the stick makes: standing and moving. `Planner::NativeMoves` takes the sender's AS command (PLAYER_SAMPLE
field 7): "Wait", "Walk", "Run" (the slot-0 names seen in a game, `coop/host/scene.hpp`) or none yet = the real
Player; any other command = their puppet, which shows it as in 0.12.0 (AS command played, gear and items in hand,
Ocarina notes, sounds). That covers sword swings, rolls, jumps, items and the Ocarina, Z-targeting and the shield,
the crawl when downed, emotes, idle animations (row 324), carrying and lifting, swimming, climbing; riding and PvP
were already the puppet (`NativeShows`). A pose copied onto the real Player's own AS was not taken: the game's Player
code picks its animation every frame from its own state, so a played command would be replaced on the next frame
(not proven either way without a game run), and a button given to it would act in the viewer's world.
- To the puppet at once (the action is never missed); back to the real Player once they have moved for
  `kNativeBackMs` (0.5 s) without another action.
- No gap (`Director::HandOver`): to the puppet, the live donor slot takes the player's number (it is that puppet:
  same actor, already made, parked) and the real Player is deleted at once. Back, the puppet slot becomes the donor
  and stays drawn as a stand-in (its target is a copy of the player's) until the new real Player is live, then it is
  parked as the donor. A slot still deleting when its number is handed on takes `kLeavingBase` + n.
- Each hand-over is logged: `Pn: their puppet shows it ('<command>')` / `Pn: the real Player again ...`. A command
  the real Player could show by itself (a jump off a ledge, a landing) joins the list once its name is seen there.
