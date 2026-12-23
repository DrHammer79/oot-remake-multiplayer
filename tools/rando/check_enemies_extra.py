"""Check enemies/extra (the multiplayer-only enemy moves given to the randomizer's builder) with no game files.

The rules are enemies/extra/README.md's. What the builder itself refuses is refused here too where that needs no game
files (its own reader: the keys, the names, the cards of cards/ written out, the entries against
multiplayer.schema.json); on top of it come our own: a file only adds (no changes, no enhanced), and holds a
gamedata_int_gte card on Squadala_FightPlayerCount with value >= 2 that keeps the action for one player, so one player
meets the enemy as it was.
Also: OOTRR.txt's extra_behaviors line, when there is one, is 1 (anything else would silently leave the files out).

    python tools/rando/check_enemies_extra.py [folder]

Prints OK and the number of enemy files, or one line per problem and exits 1.
"""

import argparse
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
FOLDER = ROOT / "enemies" / "extra"
PIN = ROOT / "tools" / "release" / "kit" / "hookshot" / "OOTRR.txt"
SCHEMA = "multiplayer.schema.json"
FIGHT_CARDS = "fight_cards.json"
FLAG = "Squadala_FightPlayerCount"
GATE = "gamedata_int_gte"
CHAIN = "attack_chain"
GATE_KEYS = {"flag", "value", "command", "when_true", "when_false", "default"}
ENEMY_KEYS = {"format", "enemy", "base", "changes", "multiplayer", "layout", "inherit_base_layers"}
ENEMY_FILE = re.compile(r"^(\d{3})-[a-z0-9]+(?:-[a-z0-9]+)*\.json$")
WORD = re.compile(r"^[A-Za-z0-9_]+$")
# The builder's own validator knows these words and refuses a schema with any other.
SCHEMA_WORDS = {"$schema", "$defs", "$ref", "title", "description", "type", "enum", "const", "required", "properties",
                "additionalProperties", "items", "minItems", "uniqueItems", "minLength", "minimum"}
TYPES = {
    "object": lambda v: isinstance(v, dict),
    "array": lambda v: isinstance(v, list),
    "string": lambda v: isinstance(v, str),
    "boolean": lambda v: isinstance(v, bool),
    "null": lambda v: v is None,
    "integer": lambda v: is_int(v),
    "number": lambda v: is_int(v) or isinstance(v, float),
}


class Bad(Exception):
    pass


def is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def is_word(v):
    return isinstance(v, str) and WORD.match(v) is not None


def is_value(v):
    """A card's value: a text, a number, true or false, or a list of texts."""
    return isinstance(v, (str, int, float)) or (isinstance(v, list) and all(isinstance(x, str) for x in v))


def load(path):
    def once(pairs):
        out = {}
        for k, v in pairs:
            if k in out:
                raise Bad("the key %s is there twice" % k)
            out[k] = v
        return out

    def number(text):
        raise Bad("%s is not JSON" % text)

    try:
        v = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=once, parse_constant=number)
    except (ValueError, RecursionError) as e:   # (UnicodeDecodeError and JSONDecodeError are ValueErrors)
        raise Bad("not JSON: %s" % e)
    if not isinstance(v, dict):
        raise Bad("not a JSON object")
    return v


def same(a, b):
    return json.dumps(a, sort_keys=True) == json.dumps(b, sort_keys=True)   # (True is not 1 here)


def schema_problems(v, s, root, at=""):
    """What the builder's validator says about v, one text per problem."""
    if not isinstance(s, dict):
        return ["%s: the schema here is not an object" % at]
    out = ["%s: the schema uses %s, which the builder does not know" % (at, k) for k in s if k not in SCHEMA_WORDS]
    if "$ref" in s:
        t = root
        for part in str(s["$ref"]).removeprefix("#/").split("/"):
            t = t.get(part) if isinstance(t, dict) else None
        if t is None:
            return out + ["%s: bad $ref %s" % (at, s["$ref"])]
        out += schema_problems(v, t, root, at)
    if "type" in s:
        kinds = s["type"] if isinstance(s["type"], list) else [s["type"]]
        if not any(k in TYPES and TYPES[k](v) for k in kinds):
            return out + ["%s: wrong type, wanted %s" % (at, " or ".join(map(str, kinds)))]
    if "enum" in s and not any(same(v, e) for e in s["enum"]):
        out.append("%s: %s is not one of the allowed values" % (at, json.dumps(v)))
    if "const" in s and not same(v, s["const"]):
        out.append("%s: %s is not %s" % (at, json.dumps(v), json.dumps(s["const"])))
    if isinstance(v, str) and len(v) < s.get("minLength", 0):
        out.append("%s: shorter than %d" % (at, s["minLength"]))
    if TYPES["number"](v) and "minimum" in s and v < s["minimum"]:
        out.append("%s: %s is below %s" % (at, v, s["minimum"]))
    if isinstance(v, list):
        if len(v) < s.get("minItems", 0):
            out.append("%s: fewer than %d items" % (at, s["minItems"]))
        if s.get("uniqueItems") is True and len({json.dumps(x, sort_keys=True) for x in v}) != len(v):
            out.append("%s: an item is repeated" % at)
        if "items" in s:
            for i, x in enumerate(v):
                out += schema_problems(x, s["items"], root, "%s/%d" % (at, i))
    if isinstance(v, dict):
        out += ["%s: missing field %s" % (at, k) for k in s.get("required", []) if k not in v]
        props, extra = s.get("properties", {}), s.get("additionalProperties")
        for k, x in v.items():
            if k in props:
                out += schema_problems(x, props[k], root, "%s/%s" % (at, k))
            elif extra is False:
                out.append("%s: unexpected field %s" % (at, k))
            elif isinstance(extra, dict):
                out += schema_problems(x, extra, root, "%s/%s" % (at, k))
    return out


def read_card(v):
    """(name, params, expand) of a cards/*.json file."""
    unknown = sorted(set(v) - {"format", "card", "params", "expand"})
    if unknown:
        raise Bad("unknown key %s" % unknown[0])
    if not (is_int(v.get("format")) and v["format"] == 1):
        raise Bad("format must be 1")
    name, params, expand = v.get("card"), v.get("params", {}), v.get("expand")
    if not is_word(name) or name in ("start", "end"):
        raise Bad("card must be a name of letters, digits and _")
    if not isinstance(params, dict):
        raise Bad("params must be an object")
    for k, d in params.items():
        if not is_word(k) or k == "id" or not is_value(d):
            raise Bad("param %s: a name of letters, digits and _ (not id) with a plain default" % k)
    if not isinstance(expand, list) or not expand or not all(isinstance(x, dict) for x in expand):
        raise Bad("expand must be a list of at least one entry")
    for op in expand:
        fill(op, "id", params)   # (every placeholder names a param)
    return name, params, expand


def fill(v, entry_id, bound):
    """v with every ${id} and ${param} written out, as the builder does it."""
    if isinstance(v, list):
        return [fill(x, entry_id, bound) for x in v]
    if isinstance(v, dict):
        return {k: fill(x, entry_id, bound) for k, x in v.items()}
    if not isinstance(v, str) or "${" not in v:
        return v
    values = dict(bound, id=entry_id)

    def one(name):
        if name not in values:
            raise Bad("unknown param %s" % name)
        return values[name]

    whole = re.fullmatch(r"\$\{([^{}]*)\}", v)
    if whole:
        return one(whole.group(1))   # (the value itself: a number stays a number)

    def text(m):
        x = one(m.group(1))
        if isinstance(x, list):
            raise Bad("the list %s cannot be put inside a text" % m.group(1))
        return x if isinstance(x, str) else json.dumps(x)

    out = re.sub(r"\$\{([^}]*)\}", text, v)
    if "${" in re.sub(r"\$\{([^}]*)\}", "", v):
        raise Bad("a ${ with no } in %s" % v)
    return out


def write_out(entries, cards):
    """The entries with each card of cards/ replaced by what it stands for."""
    out = []
    for e in entries:
        name = e.get("card") if isinstance(e, dict) and e.get("op") == "behavior" else None
        if not isinstance(name, str) or name not in cards:
            out.append(e)
            continue
        params, expand = cards[name]
        values = e.get("values", {})
        if not isinstance(values, dict) or not isinstance(e.get("id"), str):
            raise Bad("%s: it needs an id, and values as an object" % name)
        for k, x in values.items():
            if k not in params or not is_value(x):
                raise Bad("%s: it takes no %s like this" % (name, k))
        for op in expand:
            made = fill(op, e["id"], dict(params, **values))
            if made.get("op") == "behavior" and isinstance(made.get("card"), str) and made["card"] in cards:
                raise Bad("%s: a card of cards/ cannot stand for another one (%s)" % (name, made["card"]))
            out.append(made)
    return out


def gate_problems(entry):
    """What is wrong with a gamedata_int_gte entry on our count."""
    values = entry["values"]
    out = ["%s takes no %s (its keys: %s)" % (GATE, k, ", ".join(sorted(GATE_KEYS))) for k in sorted(set(values) - GATE_KEYS)]
    if not is_int(values.get("value")) or values["value"] < 2:
        out.append("%s on %s needs a value of 2 or more" % (GATE, FLAG))
    if "default" in values and not same(values["default"], 1):
        out.append("%s: the default of %s is 1" % (GATE, FLAG))
    command = values.get("command", "BasicAttack")
    if values.get("when_false") not in ("", command):   # (left out, the builder takes "Wait": the enemy would stand still)
        out.append('%s on %s: write "when_false": "", so one player meets %s as it was' % (GATE, FLAG, command))
    if values.get("when_true", "") in ("", command):
        out.append("%s on %s: when_true must name another action than %s" % (GATE, FLAG, command))
    return out


def chain_problems(entries):
    """An attack_chain changes its trigger for everybody, and a gate on that same action keeps the changed one for one
    player: so its trigger is an action only a gate's when_true asks for."""
    gates = [e["values"] for e in entries if e["card"] == GATE and e["values"].get("flag") == FLAG]
    asked, gated = [g.get("when_true") for g in gates], [g.get("command", "BasicAttack") for g in gates]
    return ["%s: one player would meet this chain: its trigger must be a gate's when_true, and no gate's command" % e["id"]
            for e in entries if e["card"] == CHAIN
            and (not e["values"].get("trigger") or e["values"]["trigger"] not in asked or e["values"]["trigger"] in gated)]


def enemy_problems(v, cards, schema):
    out = ["unknown key %s" % k for k in sorted(set(v) - ENEMY_KEYS - {"enhanced"})]
    if "enhanced" in v:
        out.append("has enhanced: our files only add multiplayer entries")
    if not (is_int(v.get("format")) and v["format"] == 2):
        out.append("format must be 2")
    enemy, base = v.get("enemy"), v.get("base")
    if not is_word(enemy) or not enemy.startswith("Enemy_") or not is_word(base):
        out.append("enemy and base must be actor names, enemy one that starts with Enemy_")
    elif enemy.startswith("Enemy_C_"):
        if base == enemy or not base.startswith(("Enemy_", "Obj_")):
            out.append("a copied enemy (%s) needs another Enemy_ or Obj_ actor as its base" % enemy)
    elif base != enemy:
        out.append("base must be %s too: one of the game's own enemies is changed in place" % enemy)
    if v.get("changes") != []:
        out.append("changes must be there and empty: our files only add multiplayer entries")
    if not isinstance(v.get("layout", {}), dict):
        out.append("layout must be an object")
    if not isinstance(v.get("inherit_base_layers", True), bool):
        out.append("inherit_base_layers must be true or false")
    entries = v.get("multiplayer")
    if not isinstance(entries, list) or not entries:
        return out + ["multiplayer must be a list of at least one entry"]
    try:
        entries = write_out(entries, cards)
    except Bad as e:
        return out + [str(e)]
    ids, gated, good = set(), False, []
    for i, e in enumerate(entries):
        bad = ["multiplayer[%d]%s" % (i, p) for p in schema_problems(e, schema, schema)] if schema is not None else []
        if not (isinstance(e, dict) and isinstance(e.get("values"), dict) and is_word(e.get("id")) and is_word(e.get("card"))):
            out += bad or ["multiplayer[%d]: needs an id and a card (letters, digits and _) and values" % i]
            continue
        out += bad
        good.append(e)
        if e["id"] in ids:
            out.append("the id %s is there twice" % e["id"])
        ids.add(e["id"])
        flag = e["values"].get("flag")
        if e["card"] == GATE and flag is None:
            out.append("%s %s: name its flag" % (GATE, e["id"]))
        elif flag is not None and not (isinstance(flag, str) and flag.startswith("Squadala_")):
            out.append("%s: the flag %s does not start with Squadala_" % (e["id"], json.dumps(flag)))
        if e["card"] == GATE and flag == FLAG:
            wrong = gate_problems(e)
            out += wrong
            gated = gated or not wrong
    out += chain_problems(good)
    if not gated:
        out.append("no good %s on %s with value 2 or more: one player would meet the added moves" % (GATE, FLAG))
    return out


def check(folder):
    """(problems, number of enemy files)."""
    folder = pathlib.Path(folder)
    if not folder.is_dir():
        return ["%s is not a folder" % folder], 0
    out, cards, schema, numbers, enemies = [], {}, None, {}, []

    def read(path, rel):
        try:
            return load(path)
        except (Bad, OSError) as e:
            out.append("%s: %s" % (rel, e))
            return None

    if (folder / SCHEMA).is_file():
        schema = read(folder / SCHEMA, SCHEMA)
    else:
        out.append("%s is missing" % SCHEMA)
    if (folder / "cards").is_dir():
        for p in sorted((folder / "cards").iterdir(), key=lambda p: p.name):
            rel = "cards/" + p.name
            if not p.is_file() or not re.match(r"^[a-z0-9_-]+\.json$", p.name):
                out.append("%s: only name.json files (small letters) belong here" % rel)
                continue
            v = read(p, rel)
            if v is None:
                continue
            try:
                name, params, expand = read_card(v)
                if name in cards:
                    raise Bad("the card %s is there twice" % name)
                cards[name] = (params, expand)
            except Bad as e:
                out.append("%s: %s" % (rel, e))
    for p in sorted(folder.iterdir(), key=lambda p: p.name):
        if p.name in ("README.md", SCHEMA) or (p.name == "cards" and p.is_dir()):
            continue
        if p.name == FIGHT_CARDS and p.is_file():
            read(p, p.name)
            continue
        m = ENEMY_FILE.match(p.name) if p.is_file() else None
        if not m:
            out.append("%s: not an NNN-name.json file (three digits, small letters)" % p.name)
            continue
        if m.group(1) in numbers:
            out.append("%s: the number %s is %s's" % (p.name, m.group(1), numbers[m.group(1)]))
        numbers.setdefault(m.group(1), p.name)
        enemies.append(p)
    for p in enemies:
        v = read(p, p.name)
        if v is not None:
            out += ["%s: %s" % (p.name, x) for x in enemy_problems(v, cards, schema)]
    return out, len(enemies)


def pin_problems(text):
    said = [line.split("=", 1)[1].strip() for line in text.splitlines() if re.match(r"^\s*extra_behaviors\s*=", line)]
    return ["OOTRR.txt: extra_behaviors must be 1 or left out, once"] if said and said != ["1"] else []


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("folder", nargs="?", default=str(FOLDER))
    a = ap.parse_args(argv)
    problems, count = check(a.folder)
    problems += pin_problems(PIN.read_text(encoding="utf-8"))
    for p in problems:
        print("check_enemies_extra: %s" % p)
    if problems:
        return 1
    print("check_enemies_extra: OK, %d enemy file(s) (not built: that needs the game's files)" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
