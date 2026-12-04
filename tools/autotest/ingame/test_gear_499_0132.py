"""0.13.2 gate (release-0132b, Coordinator #263 08:23 UTC 2026-12-04, owner row 499): the guest (game 2 = B) puts on the
Kokiri Sword and the Deku Shield; both show on B's Link on both screens and B's sword swings.

| Test | Rows | Boot | Kind |
|---|---|---|---|
| test_guest_sword_shield | 499 | default kit (native other Player on) | state equips + module log + LOOK shots of both games (4) |

Steps:
1. Both child in Kokiri Forest at FrontDekuTree (test_carry_talk_0132 OPEN), facing each other (test_rows.face_each_other).
2. B is given both (`give` PouchData.<name>.StockNum, test_gear.py's way), then wears them (`wear weapon` / `wear shield`,
   coop_testinput.cpp WearFlag: EquipWeapon / EquipShield) and `dress all` (the game's own equip call, as the pause menu's
   equip does; test_gear.py test_adult_gear_shown). B's state `equips` names both (docs/playtest.md "State"); A's log
   'P2 PLAYER_EQUIP: weapon 'Weapon_Sword_Kokiri', shield 'Weapon_Shield_Deku'' (coop_puppet.cpp player_equip Note).
   Shots of both games (B's own Link with both; A's copy of B with both).
3. B presses Y (the sword, docs/playtest.md use_item), shots of both games mid-swing.
NOTE: the pause menu's own Equipment page is not driven here (the bridge has no menu cursor); `dress` is the same game
equip call the page makes. The owner's menu path is in the owner check.
"""
import os
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import test_dbno_crawl as dc   # noqa: E402  (to_place)
import game_names   # noqa: E402
from test_rows import face_each_other   # noqa: E402
from bt_plugin import CRASH_LINE  # noqa: E402

OPEN = ("KokiriForest_Child", "FrontDekuTree")       # test_carry_talk_0132.py OPEN
SWORD = game_names.KOKIRI_SWORD                      # "Weapon_Sword_Kokiri"
SHIELD = "Weapon_Shield_Deku"                        # the child's shield (romfs actor name, 50 uses in the repo)
EQUIP_B = r"P2 PLAYER_EQUIP: weapon '%s', shield '%s'" % (SWORD, SHIELD)   # coop_puppet.cpp player_equip Note on A
SWING_FRAMES = 8


@pytest.mark.budget(300)   # ESTIMATED: one warp + ~600 frames + 4 shots
@pytest.mark.look
@pytest.mark.needs_kit
@pytest.mark.row("499: the guest's Kokiri Sword + Deku Shield show on both screens and the sword swings (0.13.2 gate)")
def test_guest_sword_shield(pair):
    notes = {}
    with pair.setup():
        pair.need_boot_place("child")
        dc.to_place(pair, "child", *OPEN)
        face_each_other(pair)
        for name in (SWORD, SHIELD):
            pair.give("B", "PouchData.%s.StockNum" % name)
    pair.log["A"].mark()
    pair.act("B", "wear weapon %s" % SWORD)
    pair.expect_log("B", r"coop: test wear weapon %s: set" % SWORD, max_frames=60)
    pair.act("B", "wear shield %s" % SHIELD)
    pair.expect_log("B", r"coop: test wear shield %s: set" % SHIELD, max_frames=60)
    pair.step_both(30)
    pair.act("B", "dress all")
    pair.step_both(60)
    e = pair.state("B").get("equips") or {}
    notes["B_equips"] = {k: e.get(k) for k in ("weapon", "shield")}
    assert e.get("weapon") == SWORD and e.get("shield") == SHIELD, "B's own equips after dress: %s" % notes["B_equips"]
    pair.expect_log("A", EQUIP_B, max_frames=300)
    for x in ("A", "B"):
        pair.check_shot(x, "gear499-worn", tolerance=0.80)
    pair.press("B", ["Y"], frames=SWING_FRAMES)
    for x in ("A", "B"):
        pair.check_shot(x, "gear499-swing", tolerance=0.80)
    pair.step_both(30)
    for x in ("A", "B"):
        pair.never_log(x, CRASH_LINE)
    pair.notes.append("gear499: " + ", ".join("%s=%r" % kv for kv in sorted(notes.items())))
