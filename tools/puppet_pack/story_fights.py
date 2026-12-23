"""Writes lichii/hook/coop_story_fights.inc: which shared story starts begin a fight, and the flag that ends it.

    python -m puppet_pack.story_fights --romfs <extracted romfs> --out lichii/hook/coop_story_fights.inc

story-start-after-entry (docs/scenes.md "A player who comes in later"): a story start is told to a player who comes in
after it, or who was far away, only while what it started still goes on. For most cutscenes that is the cutscene
itself: its end is told (STORY_END). A cutscene that brings an enemy into its room leaves a fight behind it (Meg,
Big Octo), which runs on with no event; that fight is over when the room's own logic has put the
enemy's death into a saved flag. Both are read here from the game's data, no list by hand:

  1. The enemies of a start: every `Enemy_` actor the start's event flow acts on (RSDB EventSetting: its flow and
     entry, then subflows, forks and the settings it goes on to, puppet_pack/story_effects.py walk).
  2. The flags of such an enemy's death: each TriggerGameDataSetBoolTrue of the logic graphs (Logic/*.ainb) whose
     drive goes back, through gates and modules, to a death output (DEATH) of that enemy's node.
  3. The proof that the flag ends the fight for a game that has it: the same flag deletes that enemy, or keeps it from
     being made (its Logic_Delete reads the flag, or its Logic_Create the flag turned round).
  4. The flag is saved, is shared (named in a shared list of the hook), and no flow or graph sets it back.

  5. A game that comes later needs the start: not so where the start's own flow sets the flag that makes the enemy
     (its Logic_Create), if that flag is shared (the late game's room makes the enemy itself: Beth, Joelle, Meg out of
     her picture; the picture and its performer are gone there, so the cutscene can neither start again nor play) or
     if a graph takes it back (the enemy does not stay: Amy's scene begins her block puzzle, played again it would
     begin it anew). Such a start is over with its cutscene.

An enemy that gives exactly one such flag is a fight with a known end; a start with one is in kStoryFights. A start
with an enemy but no such flag is in kEndNotProven: an ordinary enemy that stands in many rooms (a Beamos: several
flags, none of them this room's for sure) or one whose death sets no shared flag (Ganon). Co-op tells it to nobody
who comes in after its cutscene, and a hold of it ends as it did before. Every other start is over with its cutscene.
(A flag a flow writes may also bring in ordinary enemies of other rooms, as the Water Temple's level does: those are
the rooms' own, made from the shared flag in every game, not a fight of the cutscene.)

Only event and flag names, and the flags' Murmur3 hashes, go in the file.
"""
import argparse
import glob
import os
import re
import sys

if __package__ in (None, ""):
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    __package__ = "puppet_pack"  # noqa: A001

from . import byml, evfl, zs  # noqa: E402
from .boss_beaten import murmur3  # noqa: E402
from .eye_switches import read_graph  # noqa: E402
from .story_effects import ROOT, SAVED, SET_BOOL, SHARED_SOURCES, flow_writes, graph_setters, quoted_names, walk  # noqa: E402
from .story_requests import story_names  # noqa: E402

DEATH = ("Dead", "IsDead", "IsDeadNotDelay", "IsDeathEventPlay")
MODULE = ".logic.module"
MAX_DEPTH = 24


def story_starts(cpp_text, inc_text):
    """Every name a story start is sent by: the story names and the story settings, less those never sent."""
    def names(table):
        m = re.search(re.escape(table) + r"\[\]\s*=\s*\{(.*?)\n\};", inc_text, re.S)
        return set(re.findall(r'^\s*\{?"([^"]+)"', m.group(1), re.M)) if m else set()
    never = names("kNoSetting") | names("kOwnStory") | names("kRoomStory")
    return sorted((story_names(cpp_text) | names("kStorySettings")) - never)


def enemies(actions):
    """The enemy actors a walk's actions act on (queries too: they read one that is there)."""
    return sorted({actor for actor, _act, _p, _c in actions if actor.startswith("Enemy_")})


def sets(actions):
    """The Bools a walk's actions set on its unconditional path."""
    return {p.get("GameDataName") for _actor, act, p, cond in actions if act == SET_BOOL and p.get("Value") is True and not cond}


def enemy_of(node):
    """The actor of an enemy's node: its InstanceName is the actor's name and four hex digits."""
    m = re.fullmatch(r"(Enemy_\w+)_[0-9a-f]{4}", node["imm"].get("InstanceName", ""))
    return m.group(1) if m and not node["type"].endswith(MODULE) else None


class Graphs:
    """The logic graphs, with the module calls between them. `files`: {file name less .ainb: (nodes, multi)}."""

    def __init__(self, files):
        self.files = files
        self.calls = {}  # module: [(file, node)] that call it
        for name, (nodes, _multi) in files.items():
            for node in nodes:
                if node["type"].endswith(MODULE):
                    self.calls.setdefault(node["type"], []).append((name, node))

    def back(self, name, src, out, seen=None, neg=False, depth=0):
        """{(kind, what, plug, negated)} what drives the plug `out` of node `src` in `name`: kind "enemy" (its actor,
        its output) or "flag" (a saved Bool read)."""
        seen = set() if seen is None else seen
        nodes, multi = self.files[name]
        if src <= -100:
            found = set()
            for a, b in multi(-100 - src, out):
                found |= self.back(name, a, b, seen, neg, depth + 1)
            return found
        if src < 0 or src >= len(nodes) or depth > MAX_DEPTH or (name, src, out, neg) in seen:
            return set()
        seen.add((name, src, out, neg))
        node = nodes[src]
        plugs = node["out"]["bool"]
        plug = plugs[out] if 0 <= out < len(plugs) else ""
        actor = enemy_of(node)
        if actor:
            return {("enemy", actor, plug, neg)}
        if node["type"].startswith("HoldGameDataGetBool"):
            flag = node["sdef"].get("GameDataNameBool", "")
            return {("flag", flag, plug, neg != (plug == "False"))} if flag else set()
        found = set()
        if node["type"] in self.files:  # a module's output: go on inside it
            for k, inner in enumerate(self.files[node["type"]][0]):
                if not inner["type"] and inner["imm"].get("Name") == plug and inner["in"]["bool"]:
                    for _n, a, b in inner["in"]["bool"]:
                        found |= self.back(node["type"], a, b, seen, neg, depth + 1)
            return found
        if not node["type"] and "Name" in node["imm"] and not node["in"]["bool"]:  # a module's input: its callers
            for parent, call in self.calls.get(name, ()):
                for n, a, b in call["in"]["bool"]:
                    if n == node["imm"]["Name"]:
                        found |= self.back(parent, a, b, seen, neg, depth + 1)
            return found
        flip = plug == "False" or "InvBool" in node["type"]
        for n, a, b in node["in"]["bool"]:
            if n != "UpdateOnce":
                found |= self.back(name, a, b, seen, neg != flip, depth + 1)
        return found

    def deaths(self):
        """{enemy: {flag}} the saved Bools its death sets."""
        out = {}
        for name, (nodes, _multi) in self.files.items():
            for node in nodes:
                if node["type"] != "TriggerGameDataSetBoolTrue":
                    continue
                flag = node["sdef"].get("GameDataNameBool", "")
                for _n, a, b in node["in"]["bool"]:
                    for kind, what, plug, neg in self.back(name, a, b):
                        if flag and kind == "enemy" and plug in DEATH and not neg:
                            out.setdefault(what, set()).add(flag)
        return out

    def gone(self):
        """{enemy: {flag}} the saved Bools that delete it, or keep it from being made."""
        return self._drives(lambda plug, neg: neg == (plug == "Logic_Create"))

    def made(self):
        """{enemy: {flag}} the saved Bools that make it."""
        return self._drives(lambda plug, neg: plug == "Logic_Create" and not neg)

    def _drives(self, wanted):
        out = {}
        for name, (nodes, _multi) in self.files.items():
            for node in nodes:
                actor = enemy_of(node)
                if not actor:
                    continue
                for n, a, b in node["in"]["bool"]:
                    if n not in ("Logic_Delete", "Logic_Create"):
                        continue
                    for kind, what, _plug, neg in self.back(name, a, b):
                        if kind == "flag" and wanted(n, neg):
                            out.setdefault(actor, set()).add(what)
        return out


def ends(enemy, deaths, gone, usable):
    """The usable flags that the enemy's death sets and that also take it away."""
    return sorted(f for f in deaths.get(enemy, set()) & gone.get(enemy, set()) if usable(f))


def classify(starts, enemies_of, deaths, gone, usable, by_flag=lambda start, enemy: False):
    """([(start, flag)], [(start, why)]): the fights with a proven end, and the starts whose end is not proven.
    `by_flag`: the start sets a flag that makes this enemy without it (rule 5): no fight of the start's."""
    fights, unproven = [], []
    for start in starts:
        found = {e: ends(e, deaths, gone, usable) for e in enemies_of(start)}
        if not found:
            continue
        flags = {f[0] for f in found.values() if len(f) == 1}
        if len(flags) == 1 and any(len(f) == 1 and by_flag(start, e) for e, f in found.items()):
            continue
        if len(flags) == 1:
            fights.append((start, flags.pop()))
        else:
            unproven.append((start, "; ".join(f"{e}: " + (f"{len(f)} flags" if f else "no shared flag of its death")
                                              for e, f in sorted(found.items()))))
    return fights, unproven


def render(fights, unproven):
    lines = [
        "// Generated by tools/puppet_pack/story_fights.py from the game's RSDB EventSetting, event flows, logic graphs",
        "// and GameDataList, and the hook's shared lists; do not edit. The shared story starts that leave a fight behind",
        "// them, and the saved flag that says it is over: the enemy's death sets it, and it takes the enemy away.",
        "// {start, flag hash, flag}",
        "constexpr StoryFight kStoryFights[] = {",
    ]
    lines += [f'    {{"{s}", 0x{murmur3(f):08x}u, "{f}"}},' for s, f in fights]
    lines += ["};", "// Starts with an enemy whose end the game's data does not prove, and why:",
              "constexpr std::string_view kEndNotProven[] = {"]
    lines += [f'    "{s}",  // {why}' for s, why in unproven]
    lines.append("};")
    return "\n".join(lines) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--romfs", required=True, help="your own extracted game")
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    dicts = zs.Dicts.from_romfs(args.romfs)

    def raw(path):
        with open(path, "rb") as fh:
            return dicts.decompress(fh.read()) if path.endswith(".zs") else fh.read()

    def table(*parts):
        paths = sorted(glob.glob(os.path.join(args.romfs, *parts)))
        if not paths:
            raise SystemExit(f"no {'/'.join(parts)} in the romfs")
        return byml.loads(raw(paths[-1]))

    def source(path):
        with open(os.path.join(ROOT, path), encoding="utf-8") as fh:
            return fh.read()

    settings = {r["__RowId"]: r for r in table("RSDB", "EventSetting.Product.*.rstbl.byml.zs")}
    saved = {int(getattr(r["Hash"], "v", r["Hash"])) for r in table("GameData", "GameDataList.Product.*.byml.zs")["Data"]["Bool"]
             if r.get("ResetTypeValue") == SAVED}

    def load(name):
        path = os.path.join(args.romfs, "Event", "EventFlow", name + ".bfevfl.zs")
        if not os.path.exists(path):
            return None
        try:
            return evfl.parse(raw(path))
        except Exception:  # a timeline only: it has no flow
            return None

    def flow_of(setting):
        row = settings.get(setting)
        if row is None:
            return None
        return (row.get("FlowchartFileName") or setting).split("/")[-1].rsplit(".", 1)[0], row.get("EntryPointName") or ""

    every = {}
    for path in sorted(glob.glob(os.path.join(args.romfs, "Event", "EventFlow", "*.bfevfl.zs"))):
        name = os.path.basename(path)[:-len(".bfevfl.zs")]
        every[name] = load(name)
    writes = flow_writes(c for c in every.values() if c is not None)
    logic, all_graphs = {}, []
    for folder in ("Logic", "AI", "Sequence"):
        for path in sorted(glob.glob(os.path.join(args.romfs, folder, "*.ainb*"))):
            graph = read_graph(raw(path))
            name = os.path.basename(path).split(".ainb")[0]
            all_graphs.append((name, graph[0]))
            if folder == "Logic":
                logic[name] = graph
    setters = graph_setters(all_graphs)
    shared = set().union(*(quoted_names(source(s)) for s in SHARED_SOURCES))

    def usable(flag):
        return (flag in shared and murmur3(flag) in saved and writes.get(flag, set()) <= {True}
                and all(v is True for _w, v in setters.get(flag, ())))

    flows = {n: c for n, c in every.items() if c is not None}

    def actions(start):
        where = flow_of(start)
        if where is None or where[0] not in flows:
            raise SystemExit(f"{start}: no event flow read: its end is not known")
        return walk(flows, where[0], where[1], load, flow_of)

    starts = story_starts(source("lichii/hook/coop_shared_scenes.cpp"), source("lichii/hook/coop_story_requests.inc"))
    graphs = Graphs(logic)
    made = graphs.made()

    def by_flag(start, enemy):
        return any(usable(f) or any(v is False for _w, v in setters.get(f, ()))
                   for f in sets(actions(start)) & made.get(enemy, set()))

    fights, unproven = classify(starts, lambda s: enemies(actions(s)), graphs.deaths(), graphs.gone(), usable, by_flag)
    with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(render(fights, unproven))
    print(f"{len(starts)} story starts: {len(fights)} fights with a proven end, {len(unproven)} not proven")


if __name__ == "__main__":
    main()
