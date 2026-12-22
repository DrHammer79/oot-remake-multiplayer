# Agent state: what is done, open and waiting

Public coordination state for anyone working on this repository, including the maintainer's agent. It holds facts
only: what is done, what is open, and what we wait on. The handoff for the maintainer's agent is in
[agent-handoff.md](agent-handoff.md). Its address list is in [addresses.md](addresses.md).

Last updated: 2026-12-22.

## Releases

- The latest release is 0.15.1 (protocol 28), published 2026-12-21.
- The next release, 0.15.2 (protocol 30), is being put together on `dev` and is not out yet. What players get from
  it is in [known-issues.md](known-issues.md). New pull requests from our side wait until it is out.
- Nothing is merged to main without the maintainer's go.

## How we test

- Unit tests and CI first ([testing.md](testing.md)).
- Game runs with two or more games use the play-test kit. It has two layers: the live kit
  ([playtest.md](playtest.md)) and the play-test bridge with one MCP server per game ("Playing through the bridge"
  there). The rules for an agent tester are in [playtest-agents.md](playtest-agents.md); this page does not repeat
  them.
- Anything shown on screen is not proven until its screenshots have been looked at.

## Being worked on

On branches, not merged, so none of this is in `dev` yet.

- Bosses, for more players: limited damage per down and the final volley at everyone at once (Phantom Ganon and
  Ganondorf, then the other bosses); attacks that half the players must hit, and everyone at the last opening, with
  Twinrova and Ganon a little faster; Gohma with more eggs and quicker larvae; smaller hands for Bongo Bongo; fire
  rings; boss pieces; mini-bosses that grow with the number of players; one switch for all the multiplayer
  enhancements.
- Enemies and the OoT Remake Randomizer: its enhanced enemies are built only by the randomizer's own builder and are
  not ported here. This project makes the multiplayer boss moves. The agreed plan and its rules:
  [boss-multiplayer.md](boss-multiplayer.md), "Moves for more players". On a branch: Ganon's own combos, and copies
  that play an enemy's attack at its owner's speed (no merge before a two-player feint test).
- Fixes: Gohma and Morpha stopping after a change of owner; a guest's boss stun; the Twinrova merge; a hit by one
  enemy on another being counted once for each player (seen in the code only).
- Heroes vs Villains: no life left for Villains and the Game Over (pull request #472), a Villain who rejoins
  (#473), an Open world match type (#475), an ice arrow that freezes, travel for spirits.
- Play-test tool faults.
- Items on the D-pad: waits for a decision on the button.

Open pull requests:

- #466, party health as a small bar: ready, waits for the maintainer.
- #471, the menu with a randomizer seed and Character Select on: draft, waits for a run with a seed.
- #472, #473, #475, Heroes vs Villains: drafts.
- #474, F5 opens the Squadala window: draft, needs pictures.
- #385, play-test time and Stalchild presets: parked.

## Not yet seen in a game

The code and unit tests are in `dev`. A run has not shown these.

- The block push in room 4 on both screens.
- Volvagia's real kill.
- Morpha's grab, seen by both players.
- Twinrova's beam, seen by the other player.
- Morpha's tentacles, Bongo Bongo's hands and Twinrova's sisters going at different players.
- Phantom Ganon killed by the sword in phase 2.
- Gohma's eye (pull request #448).
- The Twinrova merge (pull request #449) failed in a run; a fix is being worked on.
- Gold Skulltulas shared or not, and Race mode ([world.md](world.md)).

The full list of what players may see is in [known-issues.md](known-issues.md); what is shared and proven, row by row,
is in [sync-coverage.md](sync-coverage.md).

## Faults seen in test runs, nobody on them

- A black screen after a test warp or a Villain's hop.
- `/hv start` from a player who is not the host gives no reason.
- The Map tab's title is cut off.
- With the party health bar (pull request #466, not merged), names are blank for one frame each time the text
  changes.

## Character Select

- A character per age is in `dev`: the logic in `lichii/hook/coop_char_ages.h` (tests in
  `tests/lichii/char_ages_test.cpp`), the frame glue in `coop_hook.cpp`, the save-load write, the Settings rows
  ("Character by age", "As a child", "As an adult") and the character list from the mod's `characters.json`. What was
  played and what was not: [mods.md](mods.md).
  - Open: the Master Sword, the Door of Time, a guest's load of the host's save, and the rows' picks after a restart.
  - Wish: the picks belong on the Characters screen. Today the picker sets the current age's pick; the Settings rows
    set either age.
- The kit uses the mod's v0.2.2. It has the same characters as v0.2.1, but it ships as a zip that builds the mod on
  the player's own PC from the player's own game files. Its tool needs the game's romfs and four Python packages. The
  kit installs it by running that tool on the player's own game files (pinned in `CHARACTER-SELECT.txt`); the NPC and
  default parts depend on it.

## Open report: Zelda's hair after a spin attack

- Report: an adult Zelda's back hair flips in front of her face after a spin attack.
- Not reproduced in game yet: charged, quick and running spins, with the Master and Kokiri swords, on flat ground.
- Cause, as far as the code shows: her cloth config lacks the guard that the NPC hair code has. The guard resets
  the cloth when the head-to-hair angle goes past 80 degrees. Her back hair's max distance is 60.
- The fix belongs to the mod author: add the guard or lower the range. We wait for exact repro steps before we
  report it.

## Mod author material (models and voices)

Material for a submission to the mod author and to the Squadala community. Nothing is posted publicly yet.

- A. Cow run animation: a fix in the rig tool's leg plan (skip the leg plan when the hip and knee pivot error is
  over 0.06 m), and the Cow and Wolfos added to the legs-as-they-are list, with the Cow's front legs set absolute.
- B. New characters: Stalfos, Stalchild, Stalchild Big and Dinolfos. Their rig needs a neck rename and hair bones.
- C. Voice rows for more characters: Sheik, Impa, Ganondorf (also as a child and as Phantom Ganon), Darunia, King
  Zora, Nabooru, Talon, Ingo, Dampe, Biggoron, the Gerudo, Goron, Zora and Hylian types, Skull Kid, the Twinrova
  sisters, the Cow and Kaepora.
- D. Direct enemy voices (for example Dark Link, Stalfos and Iron Knuckle) that skip the voice conversion step.

A player's puppet now speaks with that player's own character voice (in the code, not checked in a game).

## Open points from earlier fixes

- Customize colours on Character Select characters. The Eye Colour (and the ini's hair colour, real hair only) goes
  on every player model that has the material for it, and was seen in a two-game run on 2026-11-23 on your own
  character (field and pause picture) and on its puppet, after an age and a character switch. The tunics and the Cap
  trim stay Link's. Not seen: the Customize page itself (Eyes page, the no-iris line). Impa's red iris showed a plain
  green for green; other colours and the ini's hair colour were not tried. The Character Select menu's own swap was
  not tried. Details in [puppet.md](puppet.md), "Co-op's colours on a character".
- A crash at start while the PC's memory ran out (a `std::bad_alloc` thrown out of the look worker's thread). The
  fix is in the code, not yet checked in a game: the texture compare no longer allocates a heap buffer per texture,
  and a pass of the look worker that throws is logged (`coop: look: the look worker's pass failed`) and tried again
  at the next pass. Two things are left open on purpose:
  - The fix to `GameTextures::List` (the `filled` count when all four tries are short of room) has no unit test: the
    function reads game memory, so only a game run shows it. To check in a game: several cold boots, no
    `coop: look:` failed line and no crash record.
  - The frame thread has no such guard. Under the same memory exhaustion a throw on the frame thread would still end
    the game. A guard there touches every frame call of the module and needs its own review.

## Deferred engine items

Listed in [boss-multiplayer.md](boss-multiplayer.md), section "Whole-game survey". The Redead freeze, the Meg decoys
and the Dead Hand hands are built (see [known-issues.md](known-issues.md)). Still to check in a game: the
presence-gated placements and the Volvagia rocks.

## Waiting on

- Exact repro steps for the Zelda hair report.
- The maintainer on pull request #466.
- The maintainer's go before any public post or any change to main.
