"""Tests for hookshot/patches-v4 0058 (fix-longshot-menu-input-0143): the Insert menu takes the pads the game would,
whichever window is in front (v3's patch 0039 on Longshot 4; v3's own test is tools/hookshot/menu_pads_behind_test.py).

In local co-op one game is always behind the other and its picked pad plays it. Checked on the patch's text: host/nn_hid.c
read_input behind goes through Longshot 4.3.0's own pads_for_game (one pad path in front and behind; Longshot's
host/tests/pads runs it), with the pads not this game's it zeroes pad_raw_now, keys_behind gives nothing while the menu
is open, and menu_input.rs begin() reads the pads with no front test (its keys keep theirs).

    python tools/hookshot/tests/test_menu_pads_behind_v4.py
"""
import os
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCH = os.path.join(REPO, "hookshot", "patches-v4", "0058-coop-v4-menu-pads-behind.patch")


def file_part(text, path):
    part = text[text.index("diff --git a/%s b/%s" % (path, path)):]
    end = part.find("\ndiff --git", 1)
    return part if end < 0 else part[:end]


def lines(part, sign):
    return [line[1:] for line in part.split("\n") if line.startswith(sign) and not line.startswith(sign * 3)]


class MenuPadsBehindV4(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(PATCH, encoding="utf-8") as f:
            cls.text = f.read()
        cls.hid = file_part(cls.text, "host/nn_hid.c")
        cls.menu = file_part(cls.text, "game/crates/api/src/services/menu_input.rs")

    def test_header(self):
        self.assertIn("Base: Longshot v4.3.0 (19d540587) + patches-v4 0001-0057.", self.text)

    def test_read_input_one_pad_path(self):
        added = "\n".join(lines(self.hid, "+"))
        # (Longshot's own function, in the hunk's context: no second copy of it here)
        self.assertIn("             pads_for_game(buttons, stick, ps, NULL);", self.hid.split("\n"))
        self.assertNotIn("pads_to_game(", added)
        self.assertIn("else InterlockedExchange(&pad_raw_now, 0);", added)
        self.assertIn("if (hos_input_keyboard_mode() == 1 && !hos_input_held()) keys_behind(buttons, stick);", added)
        # (npad_states' read for a recorded frame: the picked pad counts there too, and no stale pads behind)
        self.assertIn("|| hos_input_pad_pick() > 0) {", added)

    def test_menu_reads_the_pads_with_no_front_test(self):
        self.assertIn("        let pads = if i.front { i.pad } else { 0 };", lines(self.menu, "-"))
        self.assertIn("        let pads = i.pad;", lines(self.menu, "+"))
        self.assertNotIn("list_keys", "\n".join(lines(self.menu, "-") + lines(self.menu, "+")), "the keys keep their front test")
        tests = file_part(self.text, "game/crates/api/src/services/menu_input/tests.rs")
        self.assertIn("fn the_pads_work_the_menu_with_the_window_behind()", tests)


if __name__ == "__main__":
    unittest.main()
