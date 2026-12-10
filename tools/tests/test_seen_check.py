# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/seen_check.py on fake logs: SEEN, NOT REACHED and WRONG for every row.

The lines are the exact shapes of lichii/hook/coop_seen.h (tests/lichii/seen_test.cpp holds the same strings).
"""
from __future__ import annotations

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

import seen_check  # noqa: E402

P = "[  12.500000] Core <Info> coop: "

GOOD = [
    P + "seen: floor Obj_InsideTheDekuTree_FallingFloor_A_03 fell 6.0 m in 1200 ms, from p2",
    P + "seen: web Obj_InsideTheDekuTree_SpiderWeb_A_01 burned",
    P + "seen: boulder Obj_Boulder_A_01 moved 3.2 m, from p1",
    P + "seen: pot Obj_Pot_A_01 carried by p3",
    P + "seen: pot Obj_Pot_A_01 broken by p4",
    P + "seen: shot boomerang of p1 drawn 900 ms, reach 0.0 m",
    P + "seen: shot hook of p2 drawn 640 ms, reach 8.2 m",
    P + "seen: p3 hidden (other area)",
    P + "seen: p3 hidden (our cutscene)",
    P + "seen: p3 held (their cutscene)",
    P + "seen: p3 shown",
    P + "seen: ocarina in hand of p2",
    P + "seen: ocarina note 5 of p2",
    P + "seen: gear of p2 (adult): tunic Armor_Goron, boots none",
    P + "seen: local p2 moved by pad 1",
    P + "seen: p2 activity HorseRide",
]


def verdicts(*logs: list[str]) -> dict[str, str]:
    table = seen_check.check([(f"L{i}", lines) for i, lines in enumerate(logs)])
    return {f"{r.issue} {r.name}": line.split(": ", 1)[1] for r, line in zip(table, seen_check.report(table))}


class SeenCheckTest(unittest.TestCase):
    def test_all_seen(self):
        got = verdicts(GOOD)
        self.assertEqual(len(got), 16)
        for name, verdict in got.items():
            self.assertTrue(verdict.startswith("SEEN (1)"), f"{name}: {verdict}")

    def test_nothing_reached_in_a_solo_log(self):
        solo = ["[   1.000000] Core <Info> coop: world: 00ab Obj_Pot_A_01 put where another player left it",
                "some other line"]
        for name, verdict in verdicts(solo).items():
            self.assertEqual(verdict, "NOT REACHED", name)

    def test_two_logs_are_read_together(self):
        got = verdicts(GOOD[:6], GOOD[6:])
        self.assertTrue(all(v.startswith("SEEN") for v in got.values()), got)

    def test_wrong_lines(self):
        wrong = [
            P + "seen: floor Obj_InsideTheDekuTree_FallingFloor_A_01 fell 0.0 m in 0 ms, from p2",
            P + "seen: boulder Obj_Boulder_A_01 moved 0.1 m, from p1",
            P + "seen: shot boomerang of p1 drawn 0 ms, reach 0.0 m",
            P + "seen: shot longshot of p2 drawn 500 ms, reach 0.2 m",
            P + "seen: local p3 moved by pad 1",
        ]
        got = verdicts(wrong)
        self.assertEqual(got["#177 falling floor"],
                         "WRONG (L0 line 1: floor Obj_InsideTheDekuTree_FallingFloor_A_01 fell 0.0 m in 0 ms, from p2)")
        self.assertTrue(got["#84 boulder"].startswith("WRONG (L0 line 2:"))
        self.assertTrue(got["#85 boomerang"].startswith("WRONG (L0 line 3:"))
        self.assertTrue(got["#85 hookshot"].startswith("WRONG (L0 line 4:"))
        self.assertTrue(got["pads local pads"].startswith("WRONG (L0 line 5:"))
        self.assertEqual(got["#177 web burn"], "NOT REACHED")

    def test_wrong_wins_over_seen(self):
        got = verdicts([GOOD[6], P + "seen: shot hook of p2 drawn 0 ms, reach 0.0 m"])
        self.assertTrue(got["#85 hookshot"].startswith("WRONG"))

    def test_known_activities_prove_nothing_new(self):
        got = verdicts([P + "seen: p2 activity Wait", P + "seen: p2 activity Run"])
        self.assertEqual(got["activity new activity names"], "NOT REACHED")

    def test_main_exit_codes(self):
        with tempfile.TemporaryDirectory() as d:
            good, bad = os.path.join(d, "a.log"), os.path.join(d, "b.log")
            with open(good, "w", encoding="utf-8") as f:
                f.write("\n".join(GOOD))
            with open(bad, "w", encoding="utf-8") as f:
                f.write(P + "seen: local p2 moved by pad 3\n")
            self.assertEqual(seen_check.main(["x", good]), 0)
            self.assertEqual(seen_check.main(["x", good, bad]), 1)
            self.assertEqual(seen_check.main(["x"]), 2)

    def test_self_test(self):
        self.assertEqual(seen_check.self_test(), 0)


if __name__ == "__main__":
    unittest.main()
