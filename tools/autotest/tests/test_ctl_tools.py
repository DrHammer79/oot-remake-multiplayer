"""Tests for ctl_tools.py (the MCP tools that go to Longshot's control bridge), with a fake bridge. Needs no game.
Run: python -I tools/autotest/tests/test_ctl_tools.py"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import ctl_tools  # noqa: E402
import hookshot  # noqa: E402
import mcp_playtest  # noqa: E402


class FakeBridge:
    def __init__(self, replies=None, late=0):
        self.sent, self.closed, self.on_event, self.replies, self.late = [], False, None, replies or {}, late

    def request(self, cmd, reply_timeout=30.0, check=True, **args):
        self.sent.append((cmd, args))
        if self.late > 0 and cmd != "unsubscribe":
            import time
            time.sleep(0.5)    # a game that is held: no answer until it runs a frame
        if cmd == "subscribe" and self.on_event:
            self.on_event({"event": "game", "game": {"map": "M", "flags": {"A.B": 3}, "changed": {"0x1": 5}, "more": 1}})
        return dict({"ok": True, "frame": 7}, **self.replies.get(cmd, {}))

    def close(self):
        self.closed = True


class FakeClient:
    def __init__(self):
        self.steps = []

    def step(self, n=1):
        self.steps.append(n)
        return {"frame": 100 + len(self.steps)}


def make(**kw):
    b, c = FakeBridge(**kw), FakeClient()
    return ctl_tools.Control("pipe", c, connect=lambda path: b), b, c


class Ctl(unittest.TestCase):
    def test_commands_and_arguments(self):
        ctl, b, c = make(replies={"option_get": {"option": {"key": "text_speed"}}})
        self.assertEqual(ctl.call("ctl_status", {})["frame"], 7)
        ctl.call("ctl_option", {})
        ctl.call("ctl_option", {"name": "text_speed"})
        ctl.call("ctl_option", {"name": "text_speed", "value": 3})
        ctl.call("ctl_saves", {})
        ctl.call("ctl_teleports", {})
        ctl.call("ctl_mem_read", {"addr": "0x80000000", "size": 8})
        ctl.call("ctl_mem_read", {"ranges": [{"addr": 1, "size": 2}]})
        ctl.call("ctl_mem_write", {"addr": 4300000000, "hex": "2a000000"})
        self.assertEqual([s[0] for s in b.sent], ["status", "option_get", "option_get", "option_set", "saves", "teleport",
                                                  "mem_read", "mem_read_many", "mem_write"])
        self.assertEqual(b.sent[3][1], {"name": "text_speed", "value": 3})
        self.assertEqual(b.sent[6][1], {"addr": "0x80000000", "size": 8})
        self.assertEqual(c.steps, [])   # answered at once: no frame ran

    def test_new_commands(self):
        ctl, b, _ = make()
        ctl.call("ctl_key", {"scancode": 41})
        ctl.call("ctl_key", {"scancodes": [4, 40]})
        ctl.call("ctl_menu_key", {"key": "down"})
        ctl.call("ctl_pointer", {"x": 5, "y": 6})
        ctl.call("ctl_pointer", {"action": "leave"})
        ctl.call("ctl_record", {"route": False})
        ctl.call("ctl_record", {"action": "stop"})
        ctl.call("ctl_play", {"path": "a.rec", "sync": 1})
        ctl.call("ctl_mods", {})
        ctl.call("ctl_mods", {"action": "logs", "mod": "system/menu", "lines": 5})
        ctl.call("ctl_mods", {"action": "reload", "mod": "m"})
        ctl.call("ctl_trace", {})
        ctl.call("ctl_trace", {"action": "stop", "name": "t1"})
        ctl.call("ctl_watch_mem", {"addr": "0x80000000", "size": 16})
        ctl.call("ctl_watch_mem", {"action": "stop", "name": "w"})
        self.assertEqual(b.sent, [
            ("key", {"scancodes": [41]}), ("key", {"scancodes": [4, 40]}), ("menu_key", {"key": "down"}),
            ("pointer", {"action": "move", "x": 5, "y": 6}), ("pointer", {"action": "leave"}),
            ("record", {"action": "start", "route": False}), ("record", {"action": "stop"}),
            ("play", {"action": "start", "path": "a.rec", "sync": 1}), ("mods", {}),
            ("mod_logs", {"mod": "system/menu", "lines": 5}), ("mod_reload", {"mod": "m"}),
            ("trace", {"action": "start"}), ("trace", {"action": "stop", "name": "t1"}),
            ("watch", {"action": "start", "addr": "0x80000000", "size": 16}), ("watch", {"action": "stop", "name": "w"})])
        for name, args in (("ctl_key", {}), ("ctl_key", {"scancodes": [1] * 17}), ("ctl_pointer", {"x": 1}),
                           ("ctl_trace", {"action": "stop"}), ("ctl_watch_mem", {"size": 4}), ("ctl_mods", {"action": "logs"})):
            with self.assertRaises(ValueError, msg=name):
                ctl.call(name, args)
        self.assertEqual(len(b.sent), 15)

    def test_bad_arguments_send_nothing(self):
        ctl, b, _ = make()
        for name, args in (("ctl_option", {"value": 1}), ("ctl_mem_read", {"addr": "x", "size": 4}),
                           ("ctl_mem_read", {"addr": 1, "size": 0}), ("ctl_mem_read", {"addr": 1, "size": 99999}),
                           ("ctl_mem_write", {"addr": 1, "hex": "abc"}), ("ctl_age", {"to": "old"}),
                           ("ctl_watch_flags", {"frames": 0}), ("ctl_watch_flags", {"frames": 5, "flags": ["bad flag"]})):
            with self.assertRaises(ValueError, msg=name):
                ctl.call(name, args)
        self.assertEqual(b.sent, [])

    def test_error_reply_raises(self):
        ctl, _, _ = make(replies={"mem_read": {"ok": False, "error": "forbidden", "message": "no"}})
        with self.assertRaises(hookshot.BridgeError):
            ctl.call("ctl_mem_read", {"addr": 1, "size": 1})

    def test_held_game_runs_frames_until_answered(self):
        ctl, _, c = make(late=1)
        ctl.call("ctl_saves", {})
        self.assertTrue(c.steps and set(c.steps) == {1})

    def test_age_waits_for_the_answer_then_steps(self):
        ctl, b, c = make()
        r = ctl.call("ctl_age", {"to": "adult"})
        self.assertEqual(b.sent[0], ("age", {"to": "adult"}))
        self.assertEqual(c.steps, [10])
        self.assertEqual(r["stepped"], 101)

    def test_watch_flags_collects_changes(self):
        ctl, b, c = make()
        r = ctl.call("ctl_watch_flags", {"frames": 100, "flags": ["A.B"]})
        self.assertEqual([s[0] for s in b.sent], ["subscribe", "unsubscribe"])
        self.assertEqual(b.sent[0][1], {"events": ["game"], "every": 1, "changes": True, "flags": ["A.B"]})
        self.assertEqual(c.steps, [60, 40])
        self.assertEqual((r["changed"], r["more"], r["flags"]), ({"0x1": 5}, 1, {"A.B": 3}))
        self.assertIsNone(b.on_event)

    def test_no_path_says_how(self):
        ctl = ctl_tools.Control(None, FakeClient())
        with self.assertRaisesRegex(ValueError, "HOS_CONTROL"):
            ctl.call("ctl_status", {})

    def test_control_path_and_tool_list(self):
        self.assertEqual(mcp_playtest.control_path("p2", explicit="x"), "x")
        self.assertEqual(mcp_playtest.control_path("p2", lane=2), "coop-lane2-B")
        os.environ["HOS_CONTROL"] = "one-game"
        try:   # (a pair never gives both games the one $HOS_CONTROL)
            self.assertEqual(mcp_playtest.control_path("p2"), "one-game")
            self.assertIsNone(mcp_playtest.control_path("p2", use_env=False))
        finally:
            del os.environ["HOS_CONTROL"]
        names = {t["name"] for t in mcp_playtest.PLAYER_TOOLS}
        self.assertTrue(ctl_tools.NAMES <= names)


if __name__ == "__main__":
    unittest.main()
