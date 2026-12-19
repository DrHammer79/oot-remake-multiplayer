"""The fairy grant with every bottle full: the Bottled Fairy card is never offered and nothing given (tester-kit-reach T1.4).

ingame-proofs-0144-34/-35: 'fairy all-full' was never run for time; the recipe is known (-34.md:28): each bottle owned
(setflag ...BottleInfo.Bottle<X>.IsValid 1) and holding the Letter, a real non-fairy value (setenum <its BottleItem hash>
Letter; the hashes: lichii/hook/coop_testinput.cpp NOFAIRY = coop/host game_items.hpp letters::kBottles), then a forced
offer of the card (the dev '/rogue offer 239', LICHII_COOP_ROGUE_DEV=1, a run on) and a pick (/rogue pick, or a level-up).
The grant's own lines (build-trial-fairy-pick-0145, fix-fairy-grant-not-readable-0144; coop_rogue_levels.cpp RollPick,
coop_rogue_grants.cpp GiveFairy/Frame):
  - the forced card refused: 'rogue (dev): offer 239 Bottled Fairy not put in: <why>; the usual roll'    -> PASS
  - the card offered anyway: 'rogue (dev): offer 239 Bottled Fairy in slot 1', an 'rogue: offers N ...239...' line,
    or a grant 'BottleX.BottleItem = Fairy set'                                                      -> FAIL
  - 'rogue: grant Bottled Fairy lv N: NOT given ... every bottle holds something: no room for a fairy' -> PASS (safe)
Only the lines after the full script's 'next offer forced: 239' line count (the fill came before it).

    python -I tools/autotest/kit_fairy.py full --session S X     (live.py do X: fill the five bottles, force the offer, ask a pick)
    python -I tools/autotest/kit_fairy.py script                 (the do script it sends)
    python -I tools/autotest/kit_fairy.py check --session S X    (or: check LOG)   FAIRY-FULL PASS / FAIL / NOT RUN, exit 1 unless PASS
"""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FAIRY_ID = 239   # lv::kGrantFairy 0xEF
# (bottle letter, BottleItem hash): coop_testinput.cpp NOFAIRY kBottleItems, in letters::kBottles order (A..E)
BOTTLES = (("A", "0x7d48df76"), ("B", "0x1edd164a"), ("C", "0xb80c70a8"), ("D", "0xe4c1b1fc"), ("E", "0x365e1953"))
VALID = "PlayerStatus.AssignableItem.BottleInfo.Bottle%s.IsValid"
FULL_WITH = "Letter"   # game_items.hpp kLetter: a real value that is not a fairy


def full_script():
    lines = []
    for letter, item in BOTTLES:
        lines += ["setflag %s 1" % (VALID % letter), "setenum %s %s" % (item, FULL_WITH)]
    lines += ["wait 60", "chat /rogue offer %d" % FAIRY_ID, "wait 60", "chat /rogue pick", "wait 300"]
    return "; ".join(lines)


FORCED = re.compile(r"rogue \(dev\): next offer forced: %d\b" % FAIRY_ID)
NOT_PUT = re.compile(r"rogue \(dev\): offer %d .*not put in: (.*)" % FAIRY_ID)
IN_SLOT = re.compile(r"rogue \(dev\): offer %d .* in slot \d" % FAIRY_ID)
OFFERS = re.compile(r"rogue: offers \d+ ([\d,]+)")
GIVEN = re.compile(r"rogue: grant Bottled Fairy lv \d+: .*Bottle[A-E]\.BottleItem = Fairy set")
NO_ROOM = re.compile(r"rogue: grant Bottled Fairy lv \d+: .*no room for a fairy")


def check(lines):
    """[(level, text)] from one game's log lines."""
    start = max((i for i, ln in enumerate(lines) if FORCED.search(ln)), default=None)
    if start is None:
        return [("NOT RUN", "no 'rogue (dev): next offer forced: %d' line: the full script not sent, no run on, or "
                            "LICHII_COOP_ROGUE_DEV=1 not set" % FAIRY_ID)]
    after = lines[start + 1:]
    out = []
    for ln in after:
        m = OFFERS.search(ln)
        if IN_SLOT.search(ln):
            out.append(("FAIL", "the card was offered with every bottle full: %s" % ln.strip()[-160:]))
        elif m and str(FAIRY_ID) in m.group(1).split(","):
            out.append(("FAIL", "an offer holds the Bottled Fairy card: %s" % ln.strip()[-160:]))
        elif GIVEN.search(ln):
            out.append(("FAIL", "a fairy was given into a full bottle set: %s" % ln.strip()[-160:]))
        elif NOT_PUT.search(ln):
            out.append(("PASS", "the forced card was refused: %s" % NOT_PUT.search(ln).group(1).strip()[:140]))
        elif NO_ROOM.search(ln):
            out.append(("PASS", "the grant was not given: %s" % ln.strip()[-160:]))
    if not out:
        out.append(("NOT RUN", "no roll after the forced offer (no 'rogue (dev): offer %d ...' line): /rogue pick not "
                               "taken, or no level-up yet" % FAIRY_ID))
    return out


def verdict(lines):
    levels = {lvl for lvl, _ in lines}
    return "FAIL" if "FAIL" in levels else "NOT RUN" if "NOT RUN" in levels or not levels else "PASS"


def _read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()


def _log_of(session, x):
    with open(os.path.join(session, "session.json"), encoding="utf-8") as f:
        return json.load(f)["games"][x]["log"]


def main(argv=None, run=subprocess.run):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("script", help="the live.py do script of 'full'")
    f = sub.add_parser("full", help="every bottle full, the card forced, a pick asked (live.py do X)")
    c = sub.add_parser("check", help="the verdict from game X's log (or a log file)")
    for q in (f, c):
        q.add_argument("--session")
        q.add_argument("target", help="A or B (with --session), or a log file (check)")
    a = p.parse_args(argv)
    if a.cmd == "script":
        print(full_script())
        return 0
    if a.cmd == "full":
        if not a.session or a.target not in ("A", "B"):
            p.error("full: --session S A|B")
        r = run([sys.executable, "-I", os.path.join(HERE, "live.py"), "do", "--session", a.session, a.target,
                 full_script()], capture_output=True, text=True)
        print(r.stdout.strip()[-2000:])
        print("FAIRY-FULL: sent to %s (exit %s); next: kit_fairy.py check --session %s %s" % (
            a.target, r.returncode, a.session, a.target))
        return r.returncode
    path = _log_of(a.session, a.target) if a.session else a.target
    lines = check(_read(path))
    for lvl, text in lines:
        print("%-7s %s" % (lvl, text))
    v = verdict(lines)
    print("FAIRY-FULL %s" % v)
    return 0 if v == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
