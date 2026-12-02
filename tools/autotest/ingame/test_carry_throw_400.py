"""Row 400 (owner rc6 3623585fd, 12-02 06:3x: "throwing still doesnt send the player anywhere and now theyre stuck in a
different pose for the person who threw them"; = rows 399, 384). reports/carry-throw-400.md.

| Test | Who throws | Boot | Kind |
|---|---|---|---|
| test_throw_a_to_b_400 | A lifts and throws B, THROWS times, then lifts B again once (re-lift after a throw) | default kit | B's own place (state) + both module logs + LOOK shots of both games |
| test_throw_b_to_a_400 | the same with B throwing A | default kit | the same |

Place: the lane's boot map, Kakariko (test_smoke.WARP_TO), where the owner threw in rc6: the thrown player stands at
its own arrival place, the thrower NEAR_M behind it along THROW_DIR (the rc6 throw's direction, game-out-A 24237
'at 5.84 0.00 -2.41 m/s'), facing it, so each throw goes the way the owner's did. Each throw starts again from there.
Per throw:
- lift: the thrower presses A; its log says 'P<n> answered our lift <k>: yes' (coop_lift_player_game.cpp) and the
  thrown game's 'P<m> lifts our Link (lift <k>): yes'. HOLD_FRAMES later the thrown player's own place is `held`.
- throw: the thrower presses A again; the thrown game logs 'P<m> threw our Link: it flies from ...'. Its own place is
  sampled every SAMPLE frames for AFTER_FRAMES (5 s at 30): `landed` = the last sample.
- checks (FAIL): the thrown player's own place moved >= MIN_THROW_M (flat) from `held` to `landed`
  (rc6: 0.39 m, A 24235 -> 24298); its game logged the flight's end; 5 s after the throw the thrower's copy of the
  thrown player is within COPY_M of the thrown player's own place (the copy followed the flight).
- pose (FAIL on the fix's log line, shots for the eye): with row 400's module the thrower's game logs, at the end of
  the follow window, 'P<n> carry over <k>: its AS stays on '<name>'' (one per throw, numbered): <name> must not be a carry pose or 'Slide' (rc6
  B 22770: stuck in 'Slide'). rc6's module has no such line: there only the shots show the pose (rc6 red = the
  distance check). Shots of both games 5 s after the first and the last throw (8 per test at most).
MIN_THROW_M: the throw's speed is 120 / 19 = 6.3 m/s (coop_lift_player.h throw_arc); from the hands (rc6 'from' y
98.46 over ground 96.66-97.19, A 24237/24298) the fall takes >= 0.4 s, so >= 2.5 m; 1.5 m leaves room for a slope or
a wall, and is 4x rc6's 0.39 m.
"""
import math
import re

import pytest

import test_dbno_crawl as dc   # to_place, dist (test_lift_317.py uses the same)

SCENE = "KakarikoVillage_Child"     # test_smoke.WARP_TO: the lane's boot map; the owner's rc6 throw was here
THROW_DIR = (5.84, -2.41)           # rc6 game-out-A 24237: the owner's throw (x, z), m/s
NEAR_M = 0.8                        # test_lift_317.NEAR_M: the thrower this far behind (Ruto's Grab CheckLength 0.85)
THROWS = 5                          # brief: at least 5 throws each way
PRESS_FRAMES = 8                    # pair.press default (test_lift_317)
LIFT_FRAMES = 120                   # test_lift_317.LIFT_FRAMES: wait for the lift's answer
HOLD_FRAMES = 45                    # carried this long before the throw (the carry settles: 1.5 s)
SAMPLE = 5                          # frames between samples of the thrown player's place
AFTER_FRAMES = 150                  # 5 s at 30 (brief: "no stuck pose 5 s later")
SETTLE = 10                         # test_lift_317.SETTLE
MIN_THROW_M = 1.5                   # see the docstring
COPY_M = 1.0                        # the thrower's copy of the thrown player this close to its own place, at rest
CARRY = ("Eaten", "Slide")          # rc5/rc6 stuck poses (coop_carried_pose.h kPose 'Eaten'; rc6 B 22770 'Slide')
# lichii/hook/coop_lift_player_game.cpp / coop_objects.cpp / coop_puppet.cpp log lines (rc6 and row 400 alike)
ANSWERED = r"coop: lift: P%d answered our lift (\d+): yes"
TAKEN = r"coop: lift: P%d lifts our Link \(lift (\d+)\): yes"
THREW = r"coop: lift: P%d threw our Link: it flies from"
OVER = r"coop: lift: our thrown Link's own flight is over \(main verb ([^,]+), (\d+) velocity gives"
STAYS = r"coop: puppet: P%d carry over \d+: its AS stays on '([^']*)'"   # row 400 only (coop_puppet.cpp)
TRACE = r"coop: lift: throw \d+ frame \d+ "    # row 400 only (coop_objects.cpp ThrownVelocityStep): the fix's module
FOLLOW_FRAMES = 60                  # after AFTER_FRAMES (5 s): kFollowAfterCarryMs 6 s + margin, the 'stays on' line


def number(pair, x):
    """Game x's own player number: the state's player marked self (playtest core), else the one named as the lane
    names its games (server-out 'player 1 joined: A')."""
    players = (pair.state(x).get("coop") or {}).get("players", [])
    for p in players:
        if p.get("self"):
            return p.get("number")
    for p in players:
        if p.get("name") == x:
            return p.get("number")
    return None


def flat(a, b):
    return math.hypot(a[0] - b[0], a[2] - b[2])


def unit(v):
    n = math.hypot(*v)
    return (v[0] / n, v[1] / n)


def copy_of(pair, x):
    """Game x's copy of the other player (kind player, CoopPuppet_), from one world dump (test_puppet_lift_carry)."""
    actors = (pair.c[x].world().get("world") or {}).get("actors") or []
    copies = [a for a in actors if a.get("kind") == "player" and (a.get("name") or "").startswith("CoopPuppet_")
              and a.get("pos")]
    return copies[0]["pos"] if copies else None


def stand(pair, thrower, thrown, start):
    """The thrown player at `start`, the thrower NEAR_M behind it along THROW_DIR, facing it; SETTLE frames."""
    d = unit(THROW_DIR)
    pair.act(thrown, "place %.2f %.2f %.2f" % tuple(start))
    pair.act(thrower, "place %.2f %.2f %.2f" % (start[0] - d[0] * NEAR_M, start[1], start[2] - d[1] * NEAR_M))
    pair.act(thrower, "face %.2f %.2f" % (start[0], start[2]))
    pair.act(thrown, "face %.2f %.2f" % (start[0] + d[0], start[2] + d[1]))
    pair.step_both(SETTLE)


def lift(pair, thrower, thrown, n_thrown, n_thrower, what):
    """The thrower presses A; the lift's yes on both games (FAIL otherwise). Returns the lift number."""
    m_er, m_en = pair.log[thrower].mark(), pair.log[thrown].mark()
    pair.press(thrower, ["A"], frames=PRESS_FRAMES)
    ran = 0
    while ran < LIFT_FRAMES and not pair.log[thrower].find(ANSWERED % n_thrown, m_er):
        pair.step_both(10)
        ran += 10
    yes = pair.log[thrower].find(ANSWERED % n_thrown, m_er)
    assert yes, "%s: %s pressed A beside %s's copy, no 'P%d answered our lift: yes' in %d frames" % (
        what, thrower, thrown, n_thrown, ran)
    pair.step_both(5)
    assert pair.log[thrown].find(TAKEN % n_thrower, m_en), "%s: %s's game never took the lift" % (what, thrown)
    return int(re.search(ANSWERED % n_thrown, yes).group(1))


def throw(pair, thrower, thrown, n_thrower, n_thrown, what, found):
    """One throw after HOLD_FRAMES in the hands; the thrown player's own place sampled for AFTER_FRAMES."""
    pair.step_both(HOLD_FRAMES)
    held = pair.state(thrown)["pos"]
    m_en, m_er = pair.log[thrown].mark(), pair.log[thrower].mark()
    pair.press(thrower, ["A"], frames=PRESS_FRAMES)
    path, ran = [held], 0
    while ran < AFTER_FRAMES:
        pair.step_both(SAMPLE)
        ran += SAMPLE
        path.append(pair.state(thrown)["pos"])
    landed = path[-1]
    copy = copy_of(pair, thrower)   # (5 s after the throw)
    pair.step_both(FOLLOW_FRAMES)   # the follow window's end: its 'stays on' line (row 400's module)
    far = max(flat(held, p) for p in path)
    top = max(p[1] for p in path) - held[1]
    over = re.search(OVER, "\n".join(pair.log[thrown].since(m_en)))
    stays = [m.group(1) for m in (re.search(STAYS % n_thrown, ln) for ln in pair.log[thrower].since(m_er)) if m]
    row = {
        "what": what, "held": [round(v, 2) for v in held], "landed": [round(v, 2) for v in landed],
        "moved_m": round(flat(held, landed), 2), "farthest_m": round(far, 2), "rose_m": round(top, 2),
        "threw_line": bool(pair.log[thrown].find(THREW % n_thrower, m_en)),
        "over": over.group(0) if over else None,
        "copy_off_m": round(dc.dist(copy, landed), 2) if copy else None,
        "fix_module": bool(pair.log[thrown].find(TRACE, m_en)), "stays": stays,
    }
    found.append(row)
    pair.notes.append("%s: %s" % (what, row))
    return row


def judge(pair, rows, thrower, n_thrown):
    bad = []
    for r in rows:
        if r["moved_m"] < MIN_THROW_M:
            bad.append("%s: the thrown player moved %.2f m (< %.1f m): not thrown" % (r["what"], r["moved_m"], MIN_THROW_M))
        if not r["over"]:
            bad.append("%s: no 'flight is over' line in the thrown game" % r["what"])
        if r["copy_off_m"] is None or r["copy_off_m"] > COPY_M:
            bad.append("%s: %s's copy of the thrown player is %s m from its own place (> %.1f)" % (
                r["what"], thrower, r["copy_off_m"], COPY_M))
        # review-carry-400 preflight 06:53: on row 400's module (its throw trace in the thrown game) EVERY throw has its
        # own 'stays on' line on the thrower's game, none a carry pose; no line there = no proof = FAIL. rc6's module
        # has neither line: its pose is the shots' (its red is the distance).
        if r["fix_module"]:
            if not r["stays"]:
                bad.append("%s: no 'P%d carry over: its AS stays on' line on %s's game" % (r["what"], n_thrown, thrower))
            stuck = [x for x in r["stays"] if x in CARRY or x.startswith("Lift")]
            if stuck:
                bad.append("%s: %s's copy of P%d stayed in a carry pose after the throw: %s" % (
                    r["what"], thrower, n_thrown, stuck))
    if not any(r["fix_module"] for r in rows):
        pair.notes.append("no row-400 throw trace: rc6's module, the pose is judged by the shots only")
    assert not bad, "; ".join(bad)


def run(pair, thrower, thrown, tag):
    found = []
    with dc.restored(pair, {}):
        with pair.setup():
            pair.need_boot_place("child")
            dc.to_place(pair, "child", SCENE, None)
            start = pair.state(thrown)["pos"]
            n_thrown, n_thrower = number(pair, thrown), number(pair, thrower)
            assert n_thrown and n_thrower, "player numbers not read (%r, %r)" % (n_thrown, n_thrower)
        for i in range(1, THROWS + 1):
            stand(pair, thrower, thrown, start)
            lift(pair, thrower, thrown, n_thrown, n_thrower, "%s throw %d" % (tag, i))
            throw(pair, thrower, thrown, n_thrower, n_thrown, "%s throw %d" % (tag, i), found)
            if i in (1, THROWS):
                dc.shots(pair, "throw400-%s-%d-5s" % (tag, i), twice=False)
        # Re-lift after a throw (Coordinator #225): picked up again where it landed, and thrown again.
        landed = pair.state(thrown)["pos"]
        stand(pair, thrower, thrown, landed)
        lift(pair, thrower, thrown, n_thrown, n_thrower, "%s re-lift" % tag)
        throw(pair, thrower, thrown, n_thrower, n_thrown, "%s re-lift throw" % tag, found)
        dc.shots(pair, "throw400-%s-relift-5s" % tag, twice=False)
        judge(pair, found, thrower, n_thrown)


@pytest.mark.budget(900)   # ESTIMATED: a warp + 6 x (~120 + 45 + 150 frames) + 6 shots + world dumps
@pytest.mark.look
@pytest.mark.row("400: A throws B 5x + a re-lift: B flies >= 1.5 m, A's copy of B follows and is not stuck in a pose")
def test_throw_a_to_b_400(pair):
    run(pair, "A", "B", "a2b")


@pytest.mark.budget(900)
@pytest.mark.look
@pytest.mark.row("400: B throws A 5x + a re-lift: A flies >= 1.5 m, B's copy of A follows and is not stuck in a pose")
def test_throw_b_to_a_400(pair):
    run(pair, "B", "A", "b2a")
