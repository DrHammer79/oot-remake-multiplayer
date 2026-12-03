# The world keeps running in the pause menu (row 299)

Player report 299 (a suggestion, 0.12.0): in co-op, opening the pause menu should not stop the world, as in an MMO;
the reporter also thinks pausing causes desync. The owner wants it (2026-11-27). Design first, a probe before any
build; then a **host option**, solo never changed.

Status: phase 0 (probe) run in a game: PASS (2026-11-27). Phase 1 (the host option) built. **Phase 2: on by default**
(owner 2026-11-29), with every failure falling back to 0.12.0's menu pause; see "Phase 2" at the end.

## How the pause works today

### In the game (read from main 1.1.1, build `e0f3ccfaf50065ae`, 2026-11-27)

The game stops its world through a pause manager with **named holds**, not a single flag:

| What | Where | How it was read |
|---|---|---|
| The manager | GOT slot main+0x4cba6d8 -> a global -> the manager | `SeqOneShotRequestPause`'s run (vtable 0x84bd6e08, slot 39 = main+0xd9aec0): `adrp x9, 0x84cda000; ldr x9, [x9, #0x6d8]; ldr x0, [x9]` |
| Its holds | manager +0 u32 count, +8 -> array of 0x20-byte holds sorted by key | the same run's binary search (`add x14, x10, x13, lsl #5; ldr w14, [x14, #8]`) |
| A hold | +8 u32 key (hash of its name: main+0x1739e0(name, 0)), +0x1c u32 how many hold it | Request: `ldadd` +1 on +0x1c; Release (`SeqOneShotReleasePause`, slot 39 = main+0xdad2c0): `cas` -1, never below 0 |
| After a change | manager +0x48, vtable slot 0, called `(sub, key, 1)` on request, `(sub, key, 0)` on release | both runs: `ldr x8, [x0, #0x48]!; ldr x8, [x8]; blr x8` |
| Named in code | Game Over asks `GameOverPause` (string 0x83db8a79) the same way | main+0x30310e0 |
| The UI's own test | manager +0x30..+0x3c, four u32 tested before a screen acts | main+0x2cf094..0x2cf0c4 |
| Per actor | actor +0x30 bits 10 to 15 (six pause kinds); a paused actor goes to state 5 and does not run | docs/objects.md, "Holding a copy's AI" (0xa6740) |

The pause kinds themselves are data (`System/CombinationDataTableData/PauseConfig`, `engine__system__PauseConfig`;
strings in main), and the pause menu's hold is asked by the Sequence graph, so which hold the + and - menus take is
**not known yet**: the probe reads it.

### In co-op

- A player in a menu sends `PLAYER_STATUS` with `in_menu` (and `paused`): `coop/host/src/sampler.cpp` 60 to 65, from
  patch 0018's menu state (`lichii/hook/coop_hook.cpp` 2598 to 2616, also the quick-switch menu).
- The others treat that player as **away** (`coop/protocol/include/coop/protocol/messages.hpp` `status::away`): PvP
  and enemies leave their puppet alone (`coop_dbno_body.cpp` UnseenWhy), counters and switches stop following them
  (`coop_objects.cpp` kCounterAway / kSwitchAway, row 164), shared starts wait (`coop_hook.cpp` 3304), and a boss
  fight they own is handed on after `fight_owner_paused_us`.
- The host's clock stands in its pause and makes the time up after (docs/time.md, "The host's pause").

So a pause today is handled, but every one of these is a hand-over: the paused game's world stood still while the
others' ran on, and coming back means catching up. That is where pause-caused desync can come from (row 164, the
boss hand-overs).

## The probe (phase 0)

`tools/autotest/ingame/test_pause_world.py` (bridge test, game A, the boot's free play), reads only except one step:

1. `state.pause_world` (new, `hookshot/src/coop_pause_world.h`): the holds with a count above 0 and the four words;
   the first read lists every hold to the log (`coop: pause world: probe: hold N key K count C raw ...`).
2. + opens the menu: which holds it took; Link's snapshot (`snapshot_stale`: Longshot takes it only in a running Link
   update) and how many `world` actors moved in 120 frames.
3. `act menu hold release N` (test only): the game's own release of each hold the menu took, done at the next menu
   screen update (patch 0030's `hos_coop_game_screen`, the game's thread): the same reading again, menu still open.
4. The left stick 30 frames under the open menu: does Link walk?
5. + shuts the menu: the holds back to free play's (the menu's own release finds 0 and stays there).

Its `probe: ...` notes answer: which hold is the menu's; with it let go, does the world (NPCs, enemies, Link's update)
run while the menu draws; does the pad reach Link through the menu.

## Options

| | What | For | Against |
|---|---|---|---|
| A | Let go of the menu's own hold while the menu is open (the game's own release, module only, at each menu screen update; only the hold the menu took, only in a session with the host's option on) | No game patch; the game's own path; solo untouched (needs a session) | Things that assume a paused world while a menu shows: Link's input, the menu's own Link model, sounds; must be measured |
| B | A wrap on the request (patch 0005's table: one row), dropping the menu's request | Never paused at all | A game rebuild; same assumptions as A |
| C | Keep the pause, shorten the hand-overs (longer grace for an `in_menu` player) | Smallest change | Not what the row asks: the paused player's world still stands |

## Risks to measure before building

- **Input**: with the world running, Link's update may read the pad the menu is using (step 4). If so, Link's input is
  held off while the menu shows (patch 0017's input-off wrap, `docs/native-player.md`).
- **Being hit**: a menu player's Link stands in a running world. Today the others' enemies ignore an away player; with
  this option the player is not away (MMO rule: you can be hit). The option's text says so.
- **Status**: with the option on, a menu player sends `in_menu` but not `paused`, so counters, switches and boss
  ownership keep following them (no hand-over: the desync this row is about).
- **Timers and events**: the world's timers run (a heat or water timer, a minigame). An event (cutscene) keeps its own
  pause: only the menu's hold is let go, never another's.
- **Solo and co-op idle**: unchanged (no session, or the option off: nothing is released).

## Verdict

The probe ran once on lane 2 (`pause-world-a01fc8e2-2`, 2026-11-27 23:21 UTC, run tree a01fc8e21 = integrate-0121
53d40ab3e + this branch c4dd61e1f; summary.json `test_pause_world_probe` PASS, 166 s; game A, child Link in Kakariko
Village, the boot's free play). Its readings:

| Step | Holds (slot: key, count) | The four UI words | Link's snapshot | `world` actors moved / seen |
|---|---|---|---|---|
| Free play | none | 0, 0, 0, 0 | fresh | 0 / 19 |
| + menu open | 16: 0xba597383, 1 | 2134548244, 747643567, 75423, 0 | stale (Link's update stopped) | 1 / 23 |
| Menu open, hold 16 let go | none | 0, 0, 0, 0 | fresh (Link's update runs) | 3 / 26 |
| Stick 30 frames under the open menu | none | - | Link walked (-118.9, 96.68, 58.7) -> (-117.39, 96.82, 58.34) | - |
| + menu shut | none (equal to free play's) | 0, 0, 0, 0 | fresh | 2 / 26 |

The release line: `coop: pause world: test release 16 key 0xba597383: count 1 -> 0, notify 0x80b1ba60 called`; the
menu's own release at shut found 0 and stayed there.

What this settles:

- **The + menu takes one hold**, key 0xba597383, and only that one. Letting it go with the game's own release restarts
  Link's update while the menu stays open, and shutting the menu leaves the holds as in free play. **Option A works
  with no game patch**: release only that key, only while the menu is open, only in a session with the host's option on.
- **The pad reaches Link through the menu** (risk "Input": confirmed). Option A must hold Link's input off while the menu
  shows (patch 0017's input-off wrap), and a test must show Link stands still under the menu.

What it does not settle (phase 1 must prove each in a game):

- **The UI words go back to 0 when the hold is let go** (they read the manager's +0x30..+0x3c, which screens test before
  they act). The menu may then stop taking input or act as if shut. Phase 1 must show the menu still opens pages, moves
  its cursor and shuts, with screenshots on each game (user-facing).
- **Other actors**: Kakariko's free play moved 0 of 19 actors, so "3 moved" with the hold let go is weak proof that NPCs
  and enemies run. Phase 1 measures in a scene with moving enemies.
- The - menu (and the quick-switch menu) were not read: the probe only opened +.

Next (phase 1, the host option): option A in the module behind the host's option, Link's input off while the menu
shows, `in_menu` without `paused` sent; tests: the menu works (shots), Link stands, enemies move under the menu, solo
and co-op idle unchanged (nothing released).

## Phase 1: the host option (design, B #158 GO 2026-11-27)

Branch `pause-world-299-p1` off integrate-0121. Default **off** (phase 2 turned it on): no session, or the option off,
nothing is released and nothing changes (solo, co-op idle and today's co-op pause stay exactly as they are).

1. **The setting** (`lichii/hook/coop_pause_world_mode.{h,cpp}`, made as `coop_switch_stand_mode.h`): the host's choice
   in coop-options.ini (`pause_world = on`; no line: off), sent in the host's `MOD_SETTINGS` (491) as mod id `coop`, key
   `pause_world`, value `on`/`off` (docs/protocol.md "co-op's own host settings": no new type, no version, so no clash
   with row 298's protocol 19); an older host sends none: off. In force from the next Host, as Shared floor switches.
   Wired where CoopSwitchStandMode is: `coop_mod_share.cpp` (OnWelcomed, OnHosting, OnHostSettings, the host's list
   and its key filter), `coop_pause.cpp` (SessionNow, Host), `coop_pause_files.cpp`, `coop_title_menu.{h,cpp}`
   Read/Write.
2. **The row** on the Host settings page (`coop_pause_menu.cpp` HostRuleLines, after Shared floor switches, the same
   `Toggle` + `ruled_help`; `Act::kPauseWorld`, Change as kFloorSwitches): "World runs in menus", help: "On: in a game you
   host, the world keeps going while a player is in the pause menu (enemies can still hit them). Used at your next
   Host." The game's own panes and font (the existing Toggle row), no new pane.
3. **The release** (`coop_pause_world_module.cpp` OnScreen, the game's thread): while the setting is in force, in a
   session, and a game menu is up (`CoopMapPage::MenuState()->menu_open || CoopPauseTab::GameMenuUp()`, as row 199),
   release each held hold whose key is in **one table** of menu holds (`coop_pause_world.h kMenuHolds`; +: 0xba597383
   from the phase 0 run; the - menu's and the quick-switch menu's keys are read first by the phase 1 test's probe
   step, never guessed) with the game's own release (the probe's Release). Only those keys: an event's or Game Over's
   hold is never touched. The menu's own release at shut finds 0 and stays there (cas, never below 0).
   **The menu gate** (design-pause-run Changes 2026-12-03): 0.13.0's OnScreen released these keys at every screen update
   in a session with no menu test, but the same three holds are also taken by the ocarina's (`Sequence/OcarinaPauseOn`)
   and the load check's (`Sequence/LoadCheck`) sequences, which are not menus. Now (`CoopPauseWorld::MenuGate`, `MayGo`,
   `PlanFor`): PreGamePause 0xb584333e and GamePause 0xba597383 go only while a menu kind is in front (+, -, the R item
   choice, forms); PostGamePause 0x90ddf88b (the closing state) also for `kTailUs` = 1 s after one was in front, so the
   close does not stop the world; otherwise nothing goes and the load check pauses as the game does.
   **The ocarina's notes** (design-pause-run-v2 phase 1a, owner 2026-12-03 "nothing pauses in multiplayer"): the notes
   screen `Ocarina_00` is a fifth menu kind (`MenuKind::kOcarina`): open = one of patch 0018's running screens has the
   `UIOcarinaScreen` vtable main+0x4bea4f8 (guest 0x84c0a4f8, named by its factory 0x84c0a860: `tools/game_scan/vtables.py`)
   in state 1 or 2 (+0x1a6), read as the R item choice's `QuickSwitchOpen` (`CoopPauseWorld::OcarinaOpen`). In a session
   its holds go as a menu's; the picture is the item choice's (`ShortCutBG_00` panes, the layer call); our Link's input is
   held off while the world runs (the notes are read by `Sequence/Ocarina.module`'s `SeqQueryControllerTrigMaskChecker`,
   not by Link: not proven in a game). Solo and co-op idle: kIdle, the ocarina stops the world as always. The load check
   is unchanged: released only while the + menu is in front (its System page), kept once its load starts.
   A hold that is not the menu's, held 30 screen updates in a session, is logged once per key per session:
   `coop: pause world: other hold key 0x<k> count <n> held` (design-pause-run appendix).
4. **Root cause of "the UI words go to 0"**: the words at manager +0x30 are what the notify sub keeps for the holds in
   force, and screens test them (main+0x2cf094..0x2cf0c4) before acting. Before building 3, read that test in main: if it
   only asks "is a pause in force" for screens that are not the menu's own, nothing to do; if the menu's own screens
   need it, the release keeps the menu's bits (set them back after the notify, from the reading before) instead of
   leaving 0. The phase 1 test proves the menu still acts: with the option on, L/R moves the - menu's pages
   (`menu.map_page` / `menu.minus.tab`), the cursor moves, B/+ shuts it.
5. **Link's input** off while a menu is up and its hold was let go (patch 0017's input-off wrap, docs/native-player.md
   "Its own input"): the phase 0 run showed the stick walks Link under the menu.
6. **Status**: with the setting in force a menu player sends `in_menu` but not `paused`/away, so enemies, counters,
   switches and boss ownership keep following them (no hand-over: the desync row 299 is about).
7. **The test** (`tools/autotest/ingame/test_pause_world.py`, a second test): a scene with moving enemies (not
   Kakariko's free play, where 0 of 19 actors moved: weak) for "the world runs"; option off: the menu holds as today;
   option on: the menu's holds let go, enemies moved, Link stands under the stick, the menu still pages and shuts;
   framebuffer shots on each game of the Host settings page with the new row and of the open menu with the world
   running (user-facing), compared to stored refs (NO-REF until the owner approves).

### Phase 1 reading: the UI words and the menu's holds (main 1.1.1, build `e0f3ccfaf50065ae`)

- **The four words are a 128-bit set**, one bit per hold in force. A screen tests a hold this way: if any word is not 0,
  it looks the key up in the manager's +0x40 hash table (key -> bit number), then tests that bit. The test at
  main+0x2cf094..0x2cf0c4 (in main+0x2cf010) tests only keys 0x7bf055fc and 0x0778e566, not the menu's.
- **The menu's holds**: one screen object keeps one of three holds by its state (+0x384), from the table at
  main+0x3f16804 {1: 0xb584333e, 2: 0xba597383, 3: 0x90ddf88b}. Each change releases the old state's key and asks the
  new one (Request main+0xafb980, `ldadd` +1; Release main+0xafba70, `cas` -1 never below 0): state 1 at main+0x33eb440,
  1 -> 2 at main+0x2d6880 (0xba597383, the key phase 0 saw while the menu was open), -> 3 at main+0x33ec974, 3 -> 0 at
  main+0x2d6840.
- **Nothing tests those three bits**: each key appears in code only at those Request/Release calls (an immediate
  scan of main's text for `mov`/`movk` pairs), never in a bit test. So the release may leave the menu's bits at 0;
  item 4 needs no code. The test still proves the menu acts with the hold let go (pages, cursor, shut).
- So `kMenuHolds` is that table's three keys, all from code (none guessed). The test's probe step logs which of them
  the - menu and the quick-switch menu take; a menu that takes a key not in the table stays paused as today.

### Phase 1 test (`test_pause_world.py` `test_pause_world_mode`, boot live-stalfos-weak-room)

Game A, two Stalfos walking at Link. A probe step first (notes only): which holds the - menu and the quick-switch
menu (R held) take with the option off. Option off: the + menu takes a hold, `world_runs` false, Link's snapshot
stale, B reads A's status with in_menu or paused. `act menu world on`: the Settings page lists "World runs in menus"
(a shot on each game); the + menu's 'menu hold' release line comes, its hold is gone, `world_runs` true, Link's
snapshot fresh, a Stalfos moved, B reads A's status without in_menu/paused, Link stands under a held stick (shots on
each game); the - menu with the option on: world runs, Map, R Multiplayer, L Map, MINUS shuts (`menu_up` false).
`act menu world off`: the + menu holds the world again. State it reads: `pause_world` {in_force, world_runs,
menu_up}, `coop.players[].status` (the other player's last PLAYER_STATUS bits, docs/playtest.md).

## Phase 2: on by default (owner 2026-11-29, branch `defaults-298-299`)

The owner: rows 298 and 299 must be on by default, the host can still turn each off on the Settings tab.

- **The default.** `coop-options.ini` with no `pause_world` line is on; the host's off is `pause_world = off` (an rc's
  `pause_world = on` line still reads on). `CoopPauseWorldMode`'s choice starts on too. In force only in a session, from
  the host's `MOD_SETTINGS`: solo and co-op idle pause exactly as before, and a guest under a host that sends no entry
  stays off. A 0.12.0 game is protocol 18 and cannot join a 0.13.0 (protocol 19) session, so no old peer meets it.
- **What "pausing still exists" meant** (the 11-29 audit): (1) the option was off unless the host found it: every menu
  stopped the world and handed things over (the fix: on by default); (2) the quick-switch item menu (UIShortCutScreen)
  was never a "menu up" for the release, so if it takes one of the menu's holds the world ran under it with our Link's
  input not held off and the others told we are paused; now it counts as a menu in front (`coop_hookshot.cpp`
  hos_coop_game_screen), the same test PLAYER_STATUS's in_menu uses; (3) the host's clock was told "paused" in a menu
  even with the world running (`coop_hook.cpp` CoopTime::Frame): harmless (the catch-up only counts reads where the
  clock stood) but wrong, now not while the world runs.
- **What still pauses, by design:** an event (cutscene), Game Over, an item get or text box: their holds are not the
  menu's and are never touched. The quick-switch menu, if it takes a hold that is not in `kMenuHolds`: read from main
  (build of `dump/main.plain`, 2026-11-29): the PauseMgr Request (there main+0xafba80, key in w0) has only four
  callers: the menu's three states (0x2d6994 0xba597383, 0x33eb548 0xb584333e, 0x33eca7c 0x90ddf88b) and one
  config-gated handler (0xb731d8, key 0x95dfb2f7, no Release caller: not a menu). So no other screen asks this
  manager for a hold through that path; whether the quick-switch stops the world through the menu's keys or another way
  (the Sequence graph's SeqOneShotRequestPause) is not proven without a game: if it is another way, it pauses as in
  0.12.0 (nothing is let go, `WorldFree` false, the others see it paused).
- **Fallbacks, each to 0.12.0's pause, logged once a session** (`CoopPauseWorld::PlanFor`, `coop_pause_world_module.cpp`):
  the exe cannot call the game's release (no call/cas in its API); the pause manager cannot be read; a release failed
  (no notify function, the holds unreadable, the notify call failed, or an exception): then nothing more is released
  until the session ends. Log `coop: pause world: <why>: menus pause the world as in 0.12.0 (fallback; said once a
  session)`. A release now reads the notify function before it lets the count down, so a failure never leaves a count
  at 0 with the hold's bit still set (the world paused after the menu). The first release of a session is logged in
  full, the rest are quiet.
- **Stale state:** `WorldRuns` (our Link's input off, PLAYER_STATUS without in_menu) is true only while screen updates
  keep coming (`Fresh`, 250 ms): with no screen update after a menu went, our Link is never left without input.
- Tests: `tests/hookshot/pause_world_test.cpp` (PlanFor, the menu gate, Fresh), `tests/hookshot/pause_menu_test.cpp` (the rows on by
  default, the ini lines), `tests/lichii/pause_world_mode_test.cpp` (the default choice in force when we host).

## Phase 0 reading: the live picture under a menu (design-pause-run, 2026-12-03)

Read from `dump/main.plain` (build `e0f3ccfaf50065ae`, the build of the tables above: `SeqOneShotRequestPause`'s slot 39
there is still main+0xd9aec0) with capstone; `main+X` = game address `0x80020000 + X`. A vtable slot holds a main
offset. This answers design-pause-run "Not proven" 1 and 4 (`coord-multiplayer/reports/design-pause-run.md`).

### 1. `SeqOneShotSetLayerVisible` (the layer the menus hide)

| What | Value | How it was read |
|---|---|---|
| The node's class | vtable `0x84bdd210` (main+0x4bbd210) | name string `0x83d7aa42`; its only code ref is the name getter `0x83305460`, which sits in slot 19 of this vtable (`0x84bdd2a8`), as `SeqOneShotRequestPause`'s getter sits in slot 19 of `0x84bd6e08` |
| Properties (slot 28 = main+0xa2eb10) | `LayerTag` at node `+0x20`, `IsVisible` at node `+0x28`: each a pointer (low 2 bits masked) to the value, u32 and u8 | slot 28 binds name `0x83d5c367` "LayerTag" to `x0+0x20` and `0x83d9070b` "IsVisible" to `x0+0x28` |
| The run (slot 39) | main+0x32e4ea0 (`0x83304ea0`). It calls NO game function for the flag: it writes the flag itself | disassembly below |
| Tag to look up | the u32 at `*(node+0x20)`: `0xb9f65e9a`, `0xabb747f4`, `0x450f9d67` pass through, anything else becomes `0x1b6ce343` (the menus' tag) | `csel` on the three constants -> index into the u32 table at `0x83f05220` = `{0x1b6ce343, 0xb9f65e9a, 0xabb747f4, 0x450f9d67}`; that table is main data at file offset `0x3ee44f0`, the first of design section 2's five "tag in main's data" places |
| Tag -> layer index | `R = *(*(0x84eb50a8) + 0x38)` (global in bss, main+0x4e950a8; phase 1 re-read: `ldr x9,[x9]; ldr x21,[x9,#0x38]`, one load deeper than first written). Under `nn::os::LockMutex(R+0x120)`: for each bit i (0..31) set in u32 `R+0x108`, group `g = *(R+8+8*i)` (skip 0); `g+0x10` count (skipped unless count-1 < u32 `g+0`), `g+8` a sorted u32 array; binary search for the tag; on the first hit, index = s32 `g+0x38`. Then `UnlockMutex` | the run, `0x83304efc..0x83304fd4`; the lock pair are PLT `0x83c62460` / `0x83c62470`, imports `_ZN2nn2os9LockMutexEPNS0_9MutexTypeE` / `_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE` (MOD0 .rela.plt, GOT main+0x4cbf3f8 / +0x400) |
| Index -> layer | `T = *(0x84ea1cf0)` (bss, main+0x4e81cf0): count u32 `T+0x20`, array = the pointer `*(T+0x28)` (phase 1 re-read: `ldr x8,[x8,#0x28]; ldr x20,[x8,w9,uxtw #3]`); layer = `array[index < count ? index : 0]`; a negative index or a 0 layer = nothing done | `0x83304fd8..0x83304ffc` |
| **The flag** | **layer `+0x88` (u16) bit 0 = visible.** Written only when it differs from `IsVisible`: `nn::os::LockMutex(*(layer+0x20) + 0x4c0)`, `flag = (flag & 0xfffe) \| IsVisible`, `UnlockMutex` | `0x83305000..0x8330503c` (`ldrh w8,[x20,#0x88]; and w8,w8,#1; cmp w8,w21; b.eq` skip) |
| Done | node `+0x18` gets bit 31 (the one-shot's done mark) | `0x83305040..0x83305050` |

- So phase 1's "the game's own layer-visible call" is this write, done the way the run does it: look the layer up with
  tag `0x1b6ce343`, read `+0x88` bit 0 (the "never call when the flag already reads visible" rule is the run's own
  `b.eq`), and set it under the same mutex with the two imports. No game function to call; nothing to patch.
- The close sequence uses the same node class (one class per node name), so its "visible 1" is the same write; the
  phase table's fallback (the close sequence's caller of the same tag) is not needed.
- Not read here: what else reads `+0x88` bit 0 (the table global `0x84ea1cf0` has 36 code refs). That the world is
  drawn with the bit set under a menu stays design "Not proven" 2 (phase 1's owner check).

### 2. `SeqOneShotCloseScreen` and the screen lookup (`MenuBG_00`)

| What | Value | How it was read |
|---|---|---|
| The node's class | vtable `0x84bce368` (docs/game-ui.md lists it) | name getter `0x832ee790` in its slot 19 (`0x84bce400`) |
| Properties (slot 28 = main+0x86a4f0) | `ScreenName` at node `+0x20` (pointer to the string pointer), `IsDirect` at `+0x30` (pointer to the u8: `ldr x8,[x19,#0x30]; ldrb w8,[x8]`) | slot 28 binds `0x83e11f1d` "ScreenName" and `0x83da97fe` "IsDirect" |
| The run (slot 39) | main+0xb80e60 (`0x80ba0e60`) | disassembly |
| Lookup | `mgr = **0x84c9e098` (GOT main+0x4c7e098); `h = f_801939e0(name, 0)` (MurmurHash3, seed 0); `index = (*(mgr+0x48))->vtable[10](*(mgr+0x48), h)`; `screen = *(mgr+0x10)[index < u32 *(mgr+8) ? index : 0]` | `0x80ba0e70..0x80ba0eb8`: the same lookup as `SeqOneShotOpenScreen` (docs/game-ui.md "Opening a screen") |
| Close | only if `screen` != 0, state `+0x1a6` == 0 and request s8 `+0x1a5` >= 1: `screen->vtable[6](screen, IsDirect ? -4 : -1)` | `0x80ba0ebc..0x80ba0f0c` |
| `MenuBG_00` | hash `0xf5b7168b` (docs/game-ui.md); `PlusMinusPauseOff.module.ainb` has `SeqOneShotCloseScreen` with `ScreenName` strings `MenuBG_00` and `MenuOverlay_00` | ainb strings |

- So `MenuBG_00`, though its UIScreen row has no Class, is a screen object in the UI manager's array: the game's own
  close sequence finds it by this lookup with its name hash. Its layout is `*(screen+0x28)` (docs/game-ui.md:97,
  `coop_pause_tab.h` kScreenLayout), and its panes are found as the tab strip finds its parts (`kFindPane`). The same
  lookup with `0xc5a49707` gives `ShortCutBG_00`.
- A miss is not a 0: the lookup clamps a bad index to slot 0. Phase 1 must check the screen it gets (its layout's
  `P_Capture_00` pane found by name; else `g_failed` and the 0.12.0 pause), never trust the index alone.

### 3. The LayerTag word in the Sequence files (design review nit 1)

The u32 `0x1b6ce343` itself sits at file offset `0x1ee8` (PlusMinusPauseCapture), `0x1da8` (PlusMinusPauseOff),
`0xe08` (ShortCutPauseOn) and `0xb10` (ShortCutPauseOff) of each `.module.ainb`, once in each (searched today). Design
section 2's first offsets are the starts of the records; the value is the record's word at `+0xc`.

### 4. Phase 1: the picture follows WorldRuns (design-pause-run phase 1, `coop_pause_world_module.cpp` Follow)

- While `WorldRuns()`: layer `0x1b6ce343` visible again (bit 0 of `+0x88` set only when it reads hidden, under its
  mutex) and the backdrop's picture panes hidden (`kBackdropPanes`: `MenuBG_00` `P_Capture_00`; `ShortCutBG_00`
  `P_CaptureBG_00`, `P_CaptureClearBG_00`), each found by name after the screen lookup above (no slot-0 clamp).
- Every path that makes `WorldRuns()` false (menu shut, host option off, fallback, failed release, exception) goes
  through Follow, which shows the panes we hid again in the same update; the layer is left to the game's close.
- If the menu screen updates stop after a menu shuts with the panes still hidden (nothing calls OnScreen), they stay
  hidden until the next OnScreen (the next menu's first update, solo too through kIdle) restores them. Nothing shows
  wrong meanwhile: the game's close sequence closes the backdrop screen (`MenuBG_00` / `ShortCutBG_00`), so the hidden
  panes are not drawn.
