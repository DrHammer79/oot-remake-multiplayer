#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read player logs for the proof lines of shared features nobody had seen work (probe-unseen-sync).

The game that DREW another player's action writes one line per event (lichii/hook/coop_seen.h):

  coop: seen: floor <name> fell <m> m in <ms> ms, from p<n>      #177
  coop: seen: web <name> burned                                   #177
  coop: seen: boulder <name> moved <m> m, from p<n>               #84
  coop: seen: pot <name> carried|broken by p<n>                   #84
  coop: seen: shot boomerang|hook|longshot of p<n> drawn <ms> ms, reach <m> m   #85
  coop: seen: p<n> hidden (other area|our cutscene)              #86
  coop: seen: p<n> held (their cutscene) / coop: seen: p<n> shown #86
  coop: seen: ocarina in hand of p<n> / ocarina note <k> of p<n>  #152
  coop: seen: gear of p<n> (adult|child): tunic <x>, boots <y>    adult gear on a puppet
  coop: seen: local p<n> moved by pad <k>                         local co-op pads
  coop: seen: p<n> activity <name>                                puppet activity names

Usage: seen_check.py <log> [<log> ...]     (give both players' logs)
       seen_check.py --self-test

Prints one row per check: SEEN (count), NOT REACHED (no line: not played, or not drawn), or
WRONG (line N: the line) when a line shows it drawn wrong (a floor that jumped instead of falling,
a shot never drawn, a pad driving another player). Exit 1 when any row is WRONG.
"""
from __future__ import annotations

import re
import sys
from dataclasses import dataclass, field
from typing import Callable, Optional

SEEN = re.compile(r"coop: seen: (.*?)\s*$")
FLOOR = re.compile(r"floor (\S+) fell ([\d.]+) m in (\d+) ms, from p(\d+)$")
WEB = re.compile(r"web (\S+) burned$")
BOULDER = re.compile(r"boulder (\S+) moved ([\d.]+) m, from p(\d+)$")
POT = re.compile(r"pot (\S+) (carried|broken) by p(\d+)$")
SHOT = re.compile(r"shot (boomerang|hook|longshot) of p(\d+) drawn (\d+) ms, reach ([\d.]+) m$")
HIDDEN = re.compile(r"p(\d+) hidden \((.+)\)$")
HELD = re.compile(r"p(\d+) held \(their cutscene\)$")
SHOWN = re.compile(r"p(\d+) shown$")
HAND = re.compile(r"ocarina in hand of p(\d+)$")
NOTE = re.compile(r"ocarina note (\d+) of p(\d+)$")
GEAR = re.compile(r"gear of p(\d+) \((adult|child)\): tunic (\S+), boots (\S+)$")
PAD = re.compile(r"local p(\d+) moved by pad (\d+)$")
ACTIVITY = re.compile(r"p(\d+) activity (\S+)$")

# Seen before this work (scene.hpp): a new name proves something the old logs could not.
KNOWN_ACTIVITIES = {"Wait", "Walk", "Run", "EvtWait"}
MIN_FALL_M = 0.5    # less: the floor was put at its rest place (a jump), not seen falling
MIN_REACH_M = 1.0   # a hook copy whose tip never left its start drew no chain


def floor_wrong(m: re.Match) -> bool:
    return float(m.group(2)) < MIN_FALL_M or int(m.group(3)) == 0


def boulder_wrong(m: re.Match) -> bool:
    return float(m.group(2)) < MIN_FALL_M


def shot_wrong(m: re.Match) -> bool:
    return int(m.group(3)) == 0 or (m.group(1) != "boomerang" and float(m.group(4)) < MIN_REACH_M)


def pad_wrong(m: re.Match) -> bool:
    # Local player k (p<k+1>) is driven by the game's pad k (coop_local_input.h ControllerFor(k) = k).
    return int(m.group(2)) != int(m.group(1)) - 1


@dataclass
class Row:
    name: str
    issue: str
    pattern: re.Pattern
    match: Callable[[re.Match], bool] = lambda m: True
    wrong: Optional[Callable[[re.Match], bool]] = None
    seen: int = 0
    first_wrong: Optional[str] = None
    names: set = field(default_factory=set)


def rows() -> list[Row]:
    return [
        Row("falling floor", "#177", FLOOR, wrong=floor_wrong),
        Row("web burn", "#177", WEB),
        Row("boulder", "#84", BOULDER, wrong=boulder_wrong),
        Row("pot carried", "#84", POT, match=lambda m: m.group(2) == "carried"),
        Row("pot broken", "#84", POT, match=lambda m: m.group(2) == "broken"),
        Row("boomerang", "#85", SHOT, match=lambda m: m.group(1) == "boomerang", wrong=shot_wrong),
        Row("hookshot", "#85", SHOT, match=lambda m: m.group(1) != "boomerang", wrong=shot_wrong),
        Row("hidden in another area", "#86", HIDDEN, match=lambda m: m.group(2) == "other area"),
        Row("hidden in our cutscene", "#86", HIDDEN, match=lambda m: m.group(2) == "our cutscene"),
        Row("held in their cutscene", "#86", HELD),
        Row("shown again", "#86", SHOWN),
        Row("ocarina in hand", "#152", HAND),
        Row("ocarina notes", "#152", NOTE),
        Row("adult gear", "gear", GEAR, match=lambda m: m.group(2) == "adult"),
        Row("local pads", "pads", PAD, wrong=pad_wrong),
        Row("new activity names", "activity", ACTIVITY, match=lambda m: m.group(2) not in KNOWN_ACTIVITIES),
    ]


def check(logs: list[tuple[str, list[str]]]) -> list[Row]:
    table = rows()
    for label, lines in logs:
        for i, line in enumerate(lines, 1):
            s = SEEN.search(line)
            if not s:
                continue
            text = s.group(1)
            for row in table:
                m = row.pattern.search(text)
                if not m or not row.match(m):
                    continue
                if row.wrong and row.wrong(m):
                    row.first_wrong = row.first_wrong or f"{label} line {i}: {text}"
                else:
                    row.seen += 1
                    if row.pattern is ACTIVITY:
                        row.names.add(m.group(2))
    return table


def report(table: list[Row]) -> list[str]:
    out = []
    for row in table:
        if row.first_wrong:
            verdict = f"WRONG ({row.first_wrong})"
        elif row.seen:
            verdict = f"SEEN ({row.seen})"
            if row.names:
                verdict += " " + ", ".join(sorted(row.names))
        else:
            verdict = "NOT REACHED"
        out.append(f"{row.issue} {row.name}: {verdict}")
    return out


def self_test() -> int:
    a = [
        "[  10.000000] Core <Info> coop: seen: floor Obj_InsideTheDekuTree_FallingFloor_A_03 fell 6.0 m in 1200 ms, from p2",
        "[  11.000000] Core <Info> coop: seen: shot hook of p2 drawn 0 ms, reach 0.0 m",
        "coop: seen: local p2 moved by pad 1",
        "coop: seen: p2 activity Wait",
        "coop: seen: p2 activity HorseRide",
    ]
    got = report(check([("A", a)]))
    if got[0] != "#177 falling floor: SEEN (1)" or not got[6].startswith("#85 hookshot: WRONG (A line 2:") \
            or got[1] != "#177 web burn: NOT REACHED" or got[-2] != "pads local pads: SEEN (1)" \
            or got[-1] != "activity new activity names: SEEN (1) HorseRide":
        print("SELF-TEST FAIL", *got, sep="\n")
        return 1
    print("SELF-TEST OK")
    return 0


def main(argv: list[str]) -> int:
    if argv[1:] == ["--self-test"]:
        return self_test()
    paths = argv[1:]
    if not paths:
        print(__doc__)
        return 2
    logs = []
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            logs.append((path, f.read().splitlines()))
    table = check(logs)
    for line in report(table):
        print(line)
    return 1 if any(r.first_wrong for r in table) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
