"""Fake-game reactions for test_carry_throw_400.py (row 400, carry-throw-400's own file). They prove the test's logic,
not the game: each line said is the module's own text (the patterns in test_carry_throw_400.py, from
lichii/hook/coop_lift_player_game.cpp, coop_objects.cpp and coop_puppet.cpp).

Scoped (B #149): acts ONLY while a test of test_carry_throw_400.py runs (pytest's PYTEST_CURRENT_TEST: the fake games
run in the test process); it sets no state key and blocks no other press.
- A press of A by one game within NEAR of the other (same scene): a lift, both games say their 'yes' lines.
- The next A press of the carrier: the carried game's Link goes THROW_M along the carrier's facing, its game says the
  throw and the flight's end; the carrier's game says its copy's AS stays on 'Wait' (row 400's line).
Selftest switch BT_FAKE_THROW400_BUG=nofly (tests/test_ingame_throw_400.py): the thrown Link stays where it was held
(rc6's bug: the test FAILs); stuck: the carrier's copy stays on 'Slide' (FAIL); nostays: the fix's throw trace but no
'stays on' line (no pose proof: FAIL, review-carry-400 preflight 06:53).
"""
import math
import os

NEAR = 1.0
THROW_M = 3.0


def on(game):
    return "test_carry_throw_400.py" in os.environ.get("PYTEST_CURRENT_TEST", "") and not game.at_title


def bug(name):
    return os.environ.get("BT_FAKE_THROW400_BUG") == name


def me(game):
    return 1 if game.tag == "A" else 2


def st400(game):
    if not hasattr(game, "t400"):
        game.t400 = {"carry": False, "lift": 0}
    return game.t400


def press(game, buttons):
    if "A" not in buttons or not on(game):
        return False
    s, o = st400(game), game.other
    if o is None:
        return False
    n, m = me(game), me(o)
    if s["carry"]:
        s["carry"] = False
        if not bug("nofly"):
            yaw = math.radians(game.facing)
            o.pos = [o.pos[0] + THROW_M * math.sin(yaw), o.pos[1], o.pos[2] + THROW_M * math.cos(yaw)]
        at = list(o.pos)
        o.later(2, lambda: o.say("coop: lift: P%d threw our Link: it flies from %.2f %.2f %.2f at 5.84 0.00 -2.41 m/s "
                                 "(its controller's own SetLinearVelocity, then its own Fall)" % (n, at[0], at[1], at[2])))
        o.later(4, lambda: o.say("coop: lift: throw 1 frame 0 (+0 ms): main verb 33, at %.2f %.2f %.2f, launch place put, "
                                 "velocity given" % (at[0], at[1], at[2])))
        o.later(30, lambda: o.say("coop: lift: our thrown Link's own flight is over (main verb 32, 30 velocity gives)"))
        pose = "Slide" if bug("stuck") else "Wait"
        s["stays"] = s.get("stays", 0) + 1
        k = s["stays"]
        if not bug("nostays"):
            game.later(180, lambda: game.say("coop: puppet: P%d carry over %d: its AS stays on '%s' (the pose copy "
                                             "alone again)" % (m, k, pose)))
        return False
    if o.scene != game.scene or math.hypot(game.pos[0] - o.pos[0], game.pos[2] - o.pos[2]) > NEAR:
        return False
    s["carry"] = True
    s["lift"] += 1
    k = s["lift"]
    o.later(6, lambda: o.say("coop: lift: P%d lifts our Link (lift %d): yes" % (n, k)))
    game.later(9, lambda: game.say("coop: lift: P%d answered our lift %d: yes" % (m, k)))
    return False
