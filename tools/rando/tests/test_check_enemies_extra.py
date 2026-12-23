"""Tests of tools/rando/check_enemies_extra.py: the repo's own folder, and made-up folders with one thing wrong each."""

import contextlib
import copy
import io
import json
import pathlib
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import check_enemies_extra as ce  # noqa: E402

GOHMA = {
    "format": 2, "enemy": "Enemy_DungeonBoss_Gohma", "base": "Enemy_DungeonBoss_Gohma", "changes": [],
    "multiplayer": [
        {"op": "behavior", "id": "chain", "card": "attack_chain",
         "values": {"trigger": "SpecialAttack01", "steps": ["BasicAttack", "BasicAttack"], "gap": 6, "recovery": 36}},
        {"op": "behavior", "id": "gate", "card": "gamedata_int_gte",
         "values": {"flag": ce.FLAG, "value": 2, "command": "BasicAttack", "when_true": "SpecialAttack01", "when_false": ""}},
    ],
}
CARD = {
    "format": 1, "card": "coop_gate", "params": {"min_players": 2},
    "expand": [{"op": "behavior", "id": "${id}_gate", "card": "gamedata_int_gte",
                "values": {"flag": ce.FLAG, "value": "${min_players}", "when_true": "SpecialAttack01", "when_false": ""}}],
}


class Extra(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp(prefix="enemies-extra-"))
        self.addCleanup(shutil.rmtree, self.dir, True)
        shutil.copy(ce.FOLDER / ce.SCHEMA, self.dir / ce.SCHEMA)
        (self.dir / "README.md").write_text("x", encoding="utf-8")

    def put(self, name, v):
        p = self.dir / name
        p.parent.mkdir(exist_ok=True)
        p.write_text(v if isinstance(v, str) else json.dumps(v), encoding="utf-8")

    def one(self, want, **changes):
        """GOHMA with some keys changed (None: taken out) has a problem that says `want`."""
        v = copy.deepcopy(GOHMA)
        v.update(changes)
        self.put("001-gohma.json", {k: x for k, x in v.items() if x is not None})
        self.says(want)

    def says(self, want):
        problems = ce.check(self.dir)[0]
        self.assertTrue(any(want in p for p in problems), "%r not in %r" % (want, problems))

    def entries(self, want, *entries):
        self.one(want, multiplayer=list(entries))

    def test_the_repos_own_folder_is_good(self):
        self.assertEqual(ce.check(ce.FOLDER)[0], [])
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(ce.main([]), 0)
        self.assertIn("OK", out.getvalue())

    def test_the_readmes_example_is_good(self):
        text = (ce.FOLDER / "README.md").read_text(encoding="utf-8")
        self.put("001-gohma.json", text.split("```json\n")[1].split("```")[0])
        self.assertEqual(ce.check(self.dir), ([], 1))

    def test_good_files(self):
        self.put("001-gohma.json", GOHMA)
        self.put("002-knight.json", dict(GOHMA, enemy="Enemy_C_Knight", base="Enemy_IronKnuckle_White"))
        self.put("fight_cards.json", {})
        self.assertEqual(ce.check(self.dir), ([], 2))

    def test_a_broken_file_is_named_and_main_fails(self):
        self.put("001-gohma.json", "{")
        self.says("001-gohma.json: not JSON")
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(ce.main([str(self.dir)]), 1)
        self.assertIn("001-gohma.json", out.getvalue())
        self.put("001-gohma.json", "[]")
        self.says("not a JSON object")
        self.put("001-gohma.json", '{"format": 2, "format": 2}')
        self.says("twice")
        self.put("001-gohma.json", '{"format": NaN}')
        self.says("NaN")
        self.assertEqual(len(ce.check(self.dir / "none")[0]), 1)

    def test_names(self):
        self.put("001-gohma.json", GOHMA)
        for bad in ("gohma.json", "01-gohma.json", "002-Gohma.json", "notes.txt"):
            self.put(bad, GOHMA)
            self.says("%s: not an NNN-name.json file" % bad)
        self.put("001-other.json", GOHMA)
        self.says("001-other.json: the number 001 is 001-gohma.json's")

    def test_head(self):
        self.one("format must be 2", format=1)
        self.one("format must be 2", format=True)
        self.one("actor names", enemy=None)
        self.one("actor names", enemy="Obj_Pot", base="Obj_Pot")
        self.one("changed in place", base="Enemy_IronKnuckle_White")
        self.one("needs another", enemy="Enemy_C_Gohma", base="Enemy_C_Gohma")
        self.one("unknown key notes", notes="x")

    def test_only_adds(self):
        self.one("changes must be there and empty", changes=None)   # (the builder wants the key)
        self.one("changes must be there and empty", changes=GOHMA["multiplayer"])
        self.one("has enhanced", enhanced=[])
        self.one("at least one entry", multiplayer=None)
        self.one("at least one entry", multiplayer=[])

    def test_entries_against_the_schema(self):
        chain, gate = GOHMA["multiplayer"]
        self.entries("missing field values", {k: v for k, v in chain.items() if k != "values"}, gate)
        self.entries('"override" is not "behavior"', dict(chain, op="override"), gate)
        self.entries("unexpected field note", dict(chain, note="x"), gate)
        self.entries("wrong type", dict(chain, values={"gap": None}), gate)
        self.entries("wrong type", dict(chain, values={"steps": [1]}), gate)
        self.entries("wrong type", 3, gate)
        self.entries("the id gate is there twice", gate, gate)

    def test_the_gate(self):
        chain, gate = GOHMA["multiplayer"]

        def on(**values):
            return dict(gate, values=dict(gate["values"], **values))
        self.entries("one player would meet", chain)
        self.entries("needs a value of 2 or more", on(value=1))
        self.entries("needs a value of 2 or more", on(value=True))
        self.entries("takes no min", dict(gate, values={"flag": ce.FLAG, "min": 2}))
        self.entries("the default of", on(default=2))
        self.entries("name its flag", dict(gate, values={"value": 2}))
        self.entries("does not start with Squadala_", on(flag="PlayerCount"))
        self.entries("one player would meet", on(flag="Squadala_Other"))

    def test_one_player_keeps_the_action(self):
        chain, gate = GOHMA["multiplayer"]

        def on(**values):
            v = dict(gate["values"], **values)
            return dict(gate, values={k: x for k, x in v.items() if x is not None})
        self.entries('write "when_false": ""', chain, on(when_false=None))   # (the builder's own is Wait)
        self.entries('write "when_false": ""', chain, on(when_false="Wait"))
        self.entries("when_true must name another", on(when_true=None))
        self.entries("when_true must name another", on(when_true="BasicAttack", command=None))
        self.put("001-gohma.json", dict(GOHMA, multiplayer=[chain, on(when_false="BasicAttack", command=None)]))
        self.assertEqual(ce.check(self.dir), ([], 1))
        met = "one player would meet this chain"
        self.entries(met, dict(chain, values=dict(chain["values"], trigger="BasicAttack")), gate)   # (the gated action)
        self.entries(met, dict(chain, values=dict(chain["values"], trigger="LargeAttack")), gate)   # (asked by no gate)
        self.entries(met, dict(chain, values={"move": "Iron Knuckle: heavy finish"}), gate)

    def test_our_cards(self):
        chain = GOHMA["multiplayer"][0]
        use = {"op": "behavior", "id": "co", "card": "coop_gate", "values": {"min_players": 3}}
        self.put("cards/coop_gate.json", CARD)
        self.put("001-gohma.json", dict(GOHMA, multiplayer=[chain, use]))
        self.assertEqual(ce.check(self.dir), ([], 1))
        self.put("001-gohma.json", dict(GOHMA, multiplayer=[chain, {k: v for k, v in use.items() if k != "values"}]))
        self.assertEqual(ce.check(self.dir), ([], 1))   # (the params' own values)
        self.entries("needs a value of 2 or more", dict(use, values={"min_players": 1}))
        self.entries("takes no players", dict(use, values={"players": 3}))
        self.put("cards/again.json", CARD)
        self.says("the card coop_gate is there twice")
        self.put("cards/again.json", dict(CARD, card="outer", expand=[use]))
        self.entries("cannot stand for another one", dict(use, card="outer", values={}))
        self.put("cards/again.json", dict(CARD, card="outer", expand=[{"op": "${nothing}"}]))
        self.says("unknown param nothing")
        self.put("cards/again.json", dict(CARD, card="outer", expand=[{"op": "x${id"}]))
        self.says("with no }")
        self.put("cards/again.json", dict(CARD, card="outer", expand=[]))
        self.says("at least one entry")

    def test_text_params_are_written_into_texts(self):
        self.assertEqual(ce.fill({"a": ["${id}_${n}", "${n}"]}, "x", {"n": 3}), {"a": ["x_3", 3]})
        with self.assertRaises(ce.Bad):
            ce.fill("a ${n}", "x", {"n": ["b"]})

    def test_schema(self):
        (self.dir / ce.SCHEMA).unlink()
        self.says("multiplayer.schema.json is missing")
        self.put("001-gohma.json", GOHMA)
        self.put(ce.SCHEMA, {"type": "object", "pattern": "x"})
        self.says("the schema uses pattern")

    def test_the_pin_line(self):
        self.assertEqual(ce.pin_problems("# extra_behaviors=yes\nrelease=v1\n"), [])
        self.assertEqual(ce.pin_problems("extra_behaviors=1\n"), [])
        for bad in ("extra_behaviors=yes\n", "extra_behaviors=\n", "extra_behaviors=1\nextra_behaviors=1\n"):
            self.assertEqual(len(ce.pin_problems(bad)), 1, bad)


if __name__ == "__main__":
    unittest.main()
