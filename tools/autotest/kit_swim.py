"""Water and horse verbs for the play-test kit (MCP plan item 6): swim, dive, mount, ride, dismount.

They read the state's `swimming` and `riding` (docs/playtest.md, "State"): `swimming` is our Link's main action verb
Swim (84) or WaterDive (18) (coop_playtest_core.h MotionMembers); `riding` is the ride module's read, the same one
that sends PLAYER_RIDE (lichii/hook/coop_ride.cpp WeRide). Either is null in a module without them: the verbs then
say so (`no read`) and never guess.

Buttons: getting on and off Epona is A, the way tools/autotest/ingame/test_epona.py does it (`press A 12`, then up to
150 frames for the ride line). The dive button is not proven on the Longshot build: `dive` takes `button` (A by
default) and judges the dive by the height going down, not by the button."""
import math

import kit_move as km
import playtest_client as pc
import playtest_helpers as ph

VERBS = ("swim", "dive", "mount", "ride", "dismount")
MAX_FRAMES = 600
CHUNK = 8
STUCK_LOOKS = 4
STEP_M = 0.1              # a look that brings Link less than this nearer made no progress
EPONA = "Animal_Epona_Adult"   # the horse actor (test_epona.py EPONA)
MOUNT_NEAR_M = 1.5        # test_epona.py BESIDE: the old rows got on from 1.5 m
PRESS_FRAMES = 12         # test_epona.py: 'press A 12'
MOUNT_WAIT = 150          # test_epona.py: 'wait 150' after each press
MOUNT_TRIES = 2
DISMOUNT_STOP = 30        # frames with no stick before the press: the horse stops first
DISMOUNT_WAIT = 120
DIVE_M = 0.5              # a dive: the height went this far below where the swim started
DIVE_FRAMES = 60
SURFACE_LOOK = 4


def _flag(st, key):
    v = st.get(key)
    return v if isinstance(v, bool) else None


def _no_read(st, key):
    return "the state has no `%s` (a module without the read, or no Link: %s)" % (
        key, pc.no_position_reason(st) if not st.get("pos") else "no verb read")


def _travel(client, x, z, key, tolerance, max_frames, chunk, spur=False):
    """Stick toward (x, z) while the state's `key` (swimming or riding) stays true. Results: arrived, stuck (no nearer
    for STUCK_LOOKS looks), left (`key` went false: out of the water, off the horse), not swimming / not riding (false
    at the start), no read, or a stop (km._Watch)."""
    st = km._st(client)
    out = km._base(st)
    word = "swimming" if key == "swimming" else "riding"
    if _flag(st, key) is None:
        return km._out(out, "no read", _no_read(st, key), st)
    if not st[key]:
        return km._out(out, "not " + word, "the state's `%s` is false: Link is not %s" % (key, word), st)
    watch = km._Watch(st)
    still, best = 0, None
    while True:
        st = km._st(client)
        pos = km._pos(st)
        if pos is None:
            return km._out(out, "stuck", pc.no_position_reason(st), st)
        dist = math.hypot(x - pos[0], z - pos[2])
        out["trace"].append([out["frames"], round(pos[0], 2), round(pos[1], 2), round(pos[2], 2)])
        if dist <= tolerance:
            return km._out(out, "arrived", "%.2f m from the point" % dist, st)
        stop = watch.stop(st)
        if stop:
            return km._out(out, stop.split(" (")[0], stop, st)
        if _flag(st, key) is False:
            return km._out(out, "left", "the state's `%s` went false at %.2f m from the point (%s)" % (
                key, dist, "out of the water" if key == "swimming" else "off the horse"), st)
        if best is not None and dist > best - STEP_M:
            still += 1
            if still >= STUCK_LOOKS:
                return km._out(out, "stuck", "no nearer for %d looks (%.2f m left)" % (still, dist), st)
        else:
            still, best = 0, dist if best is None else min(best, dist)
        if out["frames"] >= max_frames:
            return km._out(out, "timed out", "after %d frames, %.2f m left" % (out["frames"], dist), st)
        n = min(chunk, max_frames - out["frames"])
        yaw = pc.yaw_to(pos, x, z) % 360
        if spur:
            out["spurs"] = out.get("spurs", 0) + 1
            client.input(None, ["A"], 2)   # (a stick of [angle, strength] in a press is the camera's; a spur is A alone)
            out["frames"] += 2
        r = client.move(yaw, 1.0, n, check=False)
        why = km._refused(r)
        if why:
            return km._out(out, "stopped", "move refused: " + why, st)
        out["frames"] += n


def swim(client, x, z, tolerance=0.8, max_frames=MAX_FRAMES, chunk=CHUNK):
    """Swim to (x, z) on the surface: the stick toward the point while `swimming` stays true."""
    return _travel(client, x, z, "swimming", tolerance, max_frames, chunk)


def ride(client, x, z, tolerance=2.0, spur=False, max_frames=MAX_FRAMES, chunk=CHUNK):
    """Ride Epona to (x, z): the stick toward the point while `riding` stays true. `spur`: A before each push."""
    return _travel(client, x, z, "riding", tolerance, max_frames, chunk, spur=spur)


def dive(client, button="A", frames=DIVE_FRAMES):
    """Dive from the surface: `button` pressed, then `frames` frames looked at every SURFACE_LOOK frames. Results:
    dived (the height went DIVE_M or more below the start; `depth_m` is the deepest), no dive (it did not), not
    swimming, no read, or a stop. `verbs` lists the action verbs seen on the way."""
    st = km._st(client)
    out = km._base(st)
    if _flag(st, "swimming") is None:
        return km._out(out, "no read", _no_read(st, "swimming"), st)
    if not st["swimming"]:
        return km._out(out, "not swimming", "the state's `swimming` is false: dive from the water's surface", st)
    pos = km._pos(st)
    if pos is None:
        return km._out(out, "no dive", pc.no_position_reason(st), st)
    top, low, verbs = pos[1], pos[1], []
    watch = km._Watch(st)
    client.input(None, [button], 2)
    out["frames"] += 2
    out["button"] = button
    while out["frames"] < frames:
        n = min(SURFACE_LOOK, frames - out["frames"])
        client.step(n)
        out["frames"] += n
        st = km._st(client)
        name = st.get("verb_name") or st.get("verb")
        if name is not None and (not verbs or verbs[-1] != name):
            verbs.append(name)
        p = km._pos(st)
        if p is not None:
            low = min(low, p[1])
            out["trace"].append([out["frames"], round(p[1], 2)])
        stop = watch.stop(st)
        if stop:
            out.update(verbs=verbs, depth_m=round(top - low, 2))
            return km._out(out, stop.split(" (")[0], stop, st)
    out.update(verbs=verbs, depth_m=round(top - low, 2))
    if top - low >= DIVE_M:
        return km._out(out, "dived", "down %.2f m from the surface" % (top - low), st)
    return km._out(out, "no dive", "the height went down only %.2f m after %s (%d frames)" % (
        top - low, button, frames), st)


def _nearest_horse(client, name):
    w = client.world()["world"] or {}
    why = ph._no_list(w)
    if why:
        return None, why
    pos = km._pos(km._st(client))
    best = None
    for a in w.get("actors", []):
        if a.get("name") == name and a.get("pos") and pos:
            d = math.dist(pos, a["pos"])
            if best is None or d < best[0]:
                best = (d, a)
    return (best[1] if best else None), None


def _wait_riding(client, want, frames, out):
    """Steps up to `frames`, looking every 10; True once `riding` is `want`."""
    used = 0
    while used < frames:
        n = min(10, frames - used)
        client.step(n)
        used += n
        out["frames"] += n
        if _flag(km._st(client), "riding") is want:
            return True
    return False


def mount(client, ident=None, name=EPONA, max_frames=MAX_FRAMES):
    """Get on the horse: the nearest `name` (or the actor `ident` from get_world), walked to within MOUNT_NEAR_M,
    turned to, A pressed PRESS_FRAMES frames, then up to MOUNT_WAIT frames for `riding`; MOUNT_TRIES rounds. Results:
    mounted, already riding, no horse (none in the world list), not reached (the walk stopped; `walk` says why),
    not mounted (A gave no ride), no read."""
    st = km._st(client)
    out = km._base(st)
    if _flag(st, "riding") is None:
        return km._out(out, "no read", _no_read(st, "riding"), st)
    if st["riding"]:
        return km._out(out, "already riding", "the state's `riding` is true", st)
    if ident is None:
        horse, why = _nearest_horse(client, name)
        if why:
            return km._out(out, "no horse", why, st)
        if horse is None:
            return km._out(out, "no horse", "no %s in the world list (adult Link in Hyrule Field or Lon Lon Ranch; "
                           "Epona's Song calls her)" % name, st)
        ident = horse.get("id")
    for attempt in range(1, MOUNT_TRIES + 1):
        walk = ph.go_to_actor(client, ident, name, near_m=MOUNT_NEAR_M,
                              max_frames=max(1, min(ph.MAX_FRAMES, max_frames - out["frames"])))
        out["frames"] += walk.get("frames", 0)
        out["walk"] = {k: walk.get(k) for k in ("arrived", "reason", "distance")}
        if not walk.get("arrived"):
            return km._out(out, "not reached", "the walk to %s: %s" % (name, walk.get("reason")), km._st(client))
        f = ph.face(client, ident, name)
        out["frames"] += (f.get("turn") or {}).get("frames", 0)
        client.input(None, ["A"], PRESS_FRAMES)
        out["frames"] += PRESS_FRAMES
        out["tries"] = attempt
        if _wait_riding(client, True, MOUNT_WAIT, out):
            return km._out(out, "mounted", "on %s after %d press(es)" % (name, attempt), km._st(client))
        if out["frames"] >= max_frames:
            break
    return km._out(out, "not mounted", "A beside %s gave no ride after %d tries" % (name, out.get("tries", 0)),
                   km._st(client))


def dismount(client):
    """Get off: DISMOUNT_STOP frames with no stick (the horse stops), A pressed PRESS_FRAMES frames, then up to
    DISMOUNT_WAIT frames for `riding` false. Results: dismounted, still riding, not riding, no read."""
    st = km._st(client)
    out = km._base(st)
    if _flag(st, "riding") is None:
        return km._out(out, "no read", _no_read(st, "riding"), st)
    if not st["riding"]:
        return km._out(out, "not riding", "the state's `riding` is false", st)
    client.step(DISMOUNT_STOP)
    out["frames"] += DISMOUNT_STOP
    client.input(None, ["A"], PRESS_FRAMES)
    out["frames"] += PRESS_FRAMES
    if _wait_riding(client, False, DISMOUNT_WAIT, out):
        return km._out(out, "dismounted", "off the horse", km._st(client))
    return km._out(out, "still riding", "A gave no dismount in %d frames" % DISMOUNT_WAIT, km._st(client))
