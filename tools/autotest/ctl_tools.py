"""MCP tools that go straight to Longshot's control bridge (HOS_CONTROL; its docs/control.md) for what our module's
play-test bridge does not offer: the full status (fps, stalled, renderer), the Insert menu's options, the save folder's
slots, guest memory reads and writes (HOS_CONTROL_MEM), the age switch, the teleport list and a watch on game flags.

Thin wrappers over hookshot.Bridge (one connection per game, opened at the first call). Our play-test bridge holds the
game between calls and the control bridge answers some commands on the game's thread, so a call that is not answered at
once lets the game run one frame at a time (our `step`) until it is. Input, shots, relaunch and quit are not here: the
play-test tools already do them (and keep the hold). Standard library only."""
import re
import threading
import time

import hookshot as hs

HEX = re.compile(r"^(?:[0-9a-fA-F]{2})+$")
ADDR = re.compile(r"^(?:0x[0-9a-fA-F]+|[0-9]+)$")
FLAG = re.compile(r"^(?:[A-Za-z0-9_.]{1,47}|0x[0-9a-fA-F]{8})$")
MODID = re.compile(r"^[A-Za-z0-9_./:-]{1,96}$")
NAME = re.compile(r"^[A-Za-z0-9_ .-]{1,64}$")
MAX_READ = 4096          # bytes a tool returns (the bridge allows 1 MB: a reply that size is no use to a tester)
MAX_WRITE = 256
MAX_WATCH = 3600         # frames of a flag watch
MAX_FRAMES_WAIT = 12     # one-frame steps a call lets the game run for an answer

TOOLS = [
    {"name": "ctl_status", "description": "Longshot's own status for this game: fps, state (boot, intro, menu, loading, play), "
     "stalled, uptime, the picture size, renderer, version, the map and the game snapshot (event, loading, age, life). "
     "More than get_state's snapshot of Link; needs HOS_CONTROL.",
     "inputSchema": {"type": "object", "properties": {}}},
    {"name": "ctl_option", "description": "The Insert menu's settings: with no `name` all of them, with `name` (the key, e.g. "
     "text_speed, or the row's name) that one, with `name` and `value` (a number or true/false) sets it through the "
     "menu's own setter (kept in longshot_options.ini; a `restart` row takes effect at the next start).",
     "inputSchema": {"type": "object", "properties": {"name": {"type": "string"}, "value": {"type": ["number", "boolean"]}}}},
    {"name": "ctl_saves", "description": "The game's save folder: each slot (newest first; `newest` is what Continue loads) "
     "with its files, sizes, times and the scene its caption names. Reads files only.",
     "inputSchema": {"type": "object", "properties": {}}},
    {"name": "ctl_mem_read", "description": "Read guest memory (the game started with HOS_CONTROL_MEM=ro or rw): `addr` "
     "(a number, or a string of digits or 0x hex; the image is at 0x80000000, the heap at 0x1000000000) and `size` "
     "(1 to %d), as hex. Or `ranges`, a list of {addr, size} read together in one frame. The address is mapped "
     "memory or the reply is out_of_range." % MAX_READ,
     "inputSchema": {"type": "object", "properties": {
         "addr": {"type": ["integer", "string"]}, "size": {"type": "integer", "minimum": 1, "maximum": MAX_READ},
         "ranges": {"type": "array", "maxItems": 16, "items": {"type": "object", "properties": {
             "addr": {"type": ["integer", "string"]}, "size": {"type": "integer"}}}}}}},
    {"name": "ctl_mem_write", "description": "Write guest memory (needs HOS_CONTROL_MEM=rw; a throwaway save: a wrong write "
     "can crash the game or be saved): `addr` as for ctl_mem_read and `hex`, the bytes (1 to %d). Prefer flag and give "
     "for game values." % MAX_WRITE,
     "inputSchema": {"type": "object", "required": ["addr", "hex"],
                     "properties": {"addr": {"type": ["integer", "string"]}, "hex": {"type": "string"}}}},
    {"name": "ctl_age", "description": "The Debug tab's Switch age: Link becomes `to` (child or adult; none: the other) and "
     "the map reloads in that age. `sent` false: he is that age already. `refused` carries the game's reason (an event "
     "playing, a load). Not in play (title, file select): timeout. Look with get_state after a few steps.",
     "inputSchema": {"type": "object", "properties": {"to": {"type": "string", "enum": ["child", "adult"]}}}},
    {"name": "ctl_teleports", "description": "The Debug tab's teleport destinations: index, child map and adult map (`warp` "
     "takes a map name). Changes nothing.",
     "inputSchema": {"type": "object", "properties": {}}},
    {"name": "ctl_watch_flags", "description": "Run the game `frames` (1 to %d) and report the flags that changed meanwhile, "
     "and the values of the `flags` (up to 64 names, as flag_read takes them) at the end. `changes` (default true) lists "
     "the changed Bool, Int, Enum and UInt flags by hash (a flag that changed and changed back between two scans is "
     "missed; `more` > 0: some changes were left out, re-read the flags that matter)." % MAX_WATCH,
     "inputSchema": {"type": "object", "required": ["frames"], "properties": {
         "frames": {"type": "integer", "minimum": 1, "maximum": MAX_WATCH},
         "flags": {"type": "array", "maxItems": 64, "items": {"type": "string"}}, "changes": {"type": "boolean"}}}},
    {"name": "ctl_key", "description": "Press and release keys in the game's window as the keyboard (SDL scancodes: 4 is A, 40 "
     "Enter, 41 Esc, 73 Insert, 79 to 82 the arrows): `scancode`, or `scancodes` (up to 16, in order). Linux with a window "
     "only (else unavailable).",
     "inputSchema": {"type": "object", "properties": {"scancode": {"type": "integer", "minimum": 0, "maximum": 511},
         "scancodes": {"type": "array", "maxItems": 16, "items": {"type": "integer", "minimum": 0, "maximum": 511}}}}},
    {"name": "ctl_menu_key", "description": "One press of an Insert menu key now (up, down, left, right, confirm, back, insert, "
     "tab_prev, tab_next, tab, page_up, page_down, home, end, delete, backspace, f1, f10). The menu takes one press of a "
     "key a frame: step between two of the same. The game never sees it. See ctl_status overlays for the result.",
     "inputSchema": {"type": "object", "required": ["key"], "properties": {"key": {"type": "string"}}}},
    {"name": "ctl_pointer", "description": "Put the free mouse (the Insert menu's and the mods' UI) at window pixel x, y: "
     "`action` move (default), down, up (a click is down, a step or two, up) or leave (gives the mouse back); `button` "
     "left, right, middle. Linux with a window only.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["move", "down", "up", "leave"]},
         "x": {"type": "integer"}, "y": {"type": "integer"}, "button": {"type": "string", "enum": ["left", "right", "middle"]}}}},
    {"name": "ctl_record", "description": "Record the input (action start or stop); `path` (default: the player's "
     "recordings folder), `route` false keeps the guest words. Stop replies `written`. See ctl_status recorder.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["start", "stop"]},
         "path": {"type": "string"}, "route": {"type": "boolean"}}}},
    {"name": "ctl_play", "description": "Replay a recording (action start or stop); `path` (default: the last made), `sync` "
     "(updates between corrections, 0 none), `sync_max` (metres). Link is taken to the recording's age and map first (a "
     "load): follow ctl_status recorder. Errors: busy, not_found, wrong_map.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["start", "stop"]},
         "path": {"type": "string"}, "sync": {"type": "integer", "minimum": 0}, "sync_max": {"type": "number", "minimum": 0}}}},
    {"name": "ctl_mods", "description": "Longshot's mods: `action` list (default: id, name, state, faults, any prompt), logs "
     "(`mod`, `lines` of the last, default 200) or reload (`mod`, a folder script mod). Never answers a mod's question or "
     "grants a permission.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["list", "logs", "reload"]},
         "mod": {"type": "string"}, "lines": {"type": "integer", "minimum": 1, "maximum": 2000}}}},
    {"name": "ctl_trace", "description": "The function hit trace (reverse engineering; unavailable in a build that counts "
     "nothing): action start, or stop with a `name` (letters, digits, _ . -) that stages the window's counts as "
     "re-<name>.trace in the game's temp folder.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["start", "stop"]},
         "name": {"type": "string"}}}},
    {"name": "ctl_watch_mem", "description": "The write watch (needs HOS_CONTROL_MEM and a build with LONGSHOT_WATCH_STORES=1): "
     "action start with `addr` and `size` (1 to 1 MiB), or stop with a `name`; stop replies hits, kept and the staged "
     "re-<name>.watch.",
     "inputSchema": {"type": "object", "properties": {"action": {"type": "string", "enum": ["start", "stop"]},
         "addr": {"type": ["integer", "string"]}, "size": {"type": "integer", "minimum": 1, "maximum": 1048576},
         "name": {"type": "string"}}}},
]
NAMES = frozenset(t["name"] for t in TOOLS)


def _addr(v, key="addr"):
    if isinstance(v, bool) or not (isinstance(v, int) and v >= 0 or isinstance(v, str) and ADDR.match(v)):
        raise ValueError("%s: a whole number or a string of digits or 0x and hex" % key)
    return v


def _size(v, hi=MAX_READ):
    if isinstance(v, bool) or not isinstance(v, int) or not 1 <= v <= hi:
        raise ValueError("size: 1 to %d" % hi)
    return v


class Control:
    """One game's control bridge. `path`: the pipe or socket HOS_CONTROL names; `connect` opens it (a test gives its own);
    `client` is the play-test client, stepped when the game does not answer while held."""

    def __init__(self, path, client, connect=hs.Bridge.connect):
        self.path, self.client, self._connect = path, client, connect
        self.bridge = None

    def _bridge(self):
        if not self.path:
            raise ValueError("no control bridge: start the game with HOS_CONTROL set and give this server --control "
                             "(or --lane: the lane's pipe)")
        if self.bridge is None or self.bridge.closed:
            self.bridge = self._connect(self.path)
        return self.bridge

    def close(self):
        if self.bridge is not None:
            self.bridge.close()
            self.bridge = None

    def _ask(self, cmd, **args):
        """One control request. The game is held between our calls: when no answer comes at once, one frame at a time
        runs (our `step`) until it does."""
        b = self._bridge()
        out = {}

        def go():
            try:
                out["r"] = b.request(cmd, reply_timeout=60.0, check=False, **args)
            except Exception as e:   # (reported to the caller below)
                out["e"] = e
        t = threading.Thread(target=go, daemon=True)
        t.start()
        for _ in range(MAX_FRAMES_WAIT + 1):
            t.join(0.3)
            if not t.is_alive():
                break
            self.client.step(1)
        t.join(5.0)
        if t.is_alive():
            raise TimeoutError("%s: the control bridge gave no answer (is the game in play?)" % cmd)
        if "e" in out:
            raise out["e"]
        r = out["r"]
        if not r.get("ok"):
            raise hs.BridgeError(r)
        return r

    def call(self, name, args):
        if name == "ctl_status":
            return self._ask("status")
        if name == "ctl_option":
            n, v = args.get("name"), args.get("value")
            if n is None and v is not None:
                raise ValueError("value needs a name")
            if n is not None and (not isinstance(n, str) or not NAME.match(n)):
                raise ValueError("name: the setting's key or row name")
            if n is None:
                return self._ask("option_get")
            if v is None:
                return self._ask("option_get", name=n)
            return self._ask("option_set", name=n, value=v)
        if name == "ctl_saves":
            return self._ask("saves")
        if name == "ctl_teleports":
            return self._ask("teleport")
        if name == "ctl_age":
            to = args.get("to")
            if to not in (None, "child", "adult"):
                raise ValueError("to: child or adult")
            # The game takes it at Link's next update: _ask runs frames until it answers (sent, sent false, refused),
            # then a few more run for the reload to start. (With "wait": false the reply is always sent null.)
            r = self._ask("age", **({"to": to} if to else {}))
            r["stepped"] = self.client.step(10).get("frame")
            return r
        if name == "ctl_mem_read":
            if args.get("ranges") is not None:
                rs = args["ranges"]
                if not isinstance(rs, list) or not 1 <= len(rs) <= 16:
                    raise ValueError("ranges: 1 to 16 of {addr, size}")
                return self._ask("mem_read_many", ranges=[{"addr": _addr(r.get("addr")), "size": _size(r.get("size"))}
                                                          for r in rs])
            return self._ask("mem_read", addr=_addr(args.get("addr")), size=_size(args.get("size")))
        if name == "ctl_mem_write":
            h = args.get("hex")
            if not isinstance(h, str) or not HEX.match(h) or len(h) > 2 * MAX_WRITE:
                raise ValueError("hex: 1 to %d bytes as hex digits" % MAX_WRITE)
            return self._ask("mem_write", addr=_addr(args.get("addr")), hex=h)
        if name == "ctl_watch_flags":
            return self._watch(args)
        if name == "ctl_key":
            sc, scs = args.get("scancode"), args.get("scancodes")
            if (sc is None) == (scs is None):
                raise ValueError("give scancode or scancodes")
            ks = [sc] if scs is None else scs
            if not isinstance(ks, list) or not 1 <= len(ks) <= 16 or any(
                    isinstance(k, bool) or not isinstance(k, int) or not 0 <= k <= 511 for k in ks):
                raise ValueError("scancodes: 1 to 16 whole numbers, 0 to 511")
            return self._ask("key", scancodes=ks)
        if name == "ctl_menu_key":
            k = args.get("key")
            if not isinstance(k, str) or not re.match(r"^[A-Za-z0-9_]{1,16}$", k):
                raise ValueError("key: an Insert menu key's name")
            return self._ask("menu_key", key=k)
        if name == "ctl_pointer":
            act = args.get("action", "move")
            if act not in ("move", "down", "up", "leave"):
                raise ValueError("action: move, down, up or leave")
            a = {"action": act}
            if act != "leave":
                for k in ("x", "y"):
                    if isinstance(args.get(k), bool) or not isinstance(args.get(k), int):
                        raise ValueError("%s: a whole number of window pixels" % k)
                    a[k] = args[k]
            if args.get("button") is not None:
                if args["button"] not in ("left", "right", "middle"):
                    raise ValueError("button: left, right or middle")
                a["button"] = args["button"]
            return self._ask("pointer", **a)
        if name in ("ctl_record", "ctl_play", "ctl_trace", "ctl_watch_mem"):
            return self._startstop(name, args)
        if name == "ctl_mods":
            act = args.get("action", "list")
            if act == "list":
                return self._ask("mods")
            m = args.get("mod")
            if act not in ("logs", "reload") or not isinstance(m, str) or not MODID.match(m):
                raise ValueError("action: list, logs or reload; logs and reload need a mod id")
            if act == "reload":
                return self._ask("mod_reload", mod=m)
            n = args.get("lines", 200)
            return self._ask("mod_logs", mod=m, lines=_size(n, 2000))
        raise ValueError("no tool %s" % name)

    def _startstop(self, name, args):
        cmd = name[4:]
        if cmd == "watch_mem":
            cmd = "watch"
        act = args.get("action", "start")
        if act not in ("start", "stop"):
            raise ValueError("action: start or stop")
        a = {"action": act}
        if cmd in ("record", "play") and args.get("path") is not None:
            if not isinstance(args["path"], str) or not args["path"] or len(args["path"]) > 500:
                raise ValueError("path: a file path")
            a["path"] = args["path"]
        if cmd == "record" and args.get("route") is not None:
            a["route"] = args["route"] is True
        if cmd == "play":
            for k in ("sync", "sync_max"):
                if args.get(k) is not None:
                    if isinstance(args[k], bool) or not isinstance(args[k], (int, float)) or args[k] < 0:
                        raise ValueError("%s: a number, 0 or more" % k)
                    a[k] = args[k]
        if cmd in ("trace", "watch"):
            if act == "stop":
                n = args.get("name")
                if not isinstance(n, str) or not re.match(r"^[A-Za-z0-9_.-]{1,64}$", n):
                    raise ValueError("name: 1 to 64 of letters, digits, _ . -")
                a["name"] = n
            elif cmd == "watch":
                a["addr"] = _addr(args.get("addr"))
                a["size"] = _size(args.get("size"), 1 << 20)
        return self._ask(cmd, **a)

    def _watch(self, args):
        frames = args.get("frames")
        if isinstance(frames, bool) or not isinstance(frames, int) or not 1 <= frames <= MAX_WATCH:
            raise ValueError("frames: 1 to %d" % MAX_WATCH)
        flags = args.get("flags") or []
        if not isinstance(flags, list) or len(flags) > 64 or any(not isinstance(f, str) or not FLAG.match(f) for f in flags):
            raise ValueError("flags: up to 64 flag names (1 to 47 letters, digits, _ or .) or 0x and 8 hex digits")
        b = self._bridge()
        changed, last, more = {}, {}, [0]

        def on_event(ev):
            g = ev.get("game") if ev.get("event") == "game" else None
            if g:
                changed.update(g.get("changed") or {})
                more[0] = max(more[0], g.get("more") or 0)
                last["game"] = g
        b.on_event = on_event
        try:
            sub = dict(events=["game"], every=1, changes=args.get("changes", True) is not False)
            if flags:
                sub["flags"] = flags
            self._ask("subscribe", **sub)
            left = frames
            while left > 0:
                n = min(left, 60)
                self.client.step(n)
                left -= n
                time.sleep(0.05)   # (events arrive on the reader thread)
            time.sleep(0.2)
            self._ask("unsubscribe")
        finally:
            b.on_event = None
        g = last.get("game") or {}
        return {"frames": frames, "changed": changed, "more": more[0], "flags": g.get("flags") or {},
                "map": g.get("map"), "sampled": bool(g)}
