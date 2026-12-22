"""Tests for puppet_pack.story_fights (which story starts leave a fight, and the flag that ends it). No romfs here:
the rules on made-up graphs, and the committed coop_story_fights.inc checked against the hook's lists."""
import os
import re
import sys
import unittest

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
sys.path.insert(0, os.path.join(REPO, "tools"))
from puppet_pack import story_fights as sf  # noqa: E402
from puppet_pack.story_effects import SHARED_SOURCES, quoted_names  # noqa: E402


def node(kind, ins=(), outs=(), flag=None, **imm):
    return {"type": kind, "in": {"bool": list(ins)}, "out": {"bool": list(outs)}, "imm": imm,
            "sdef": {"GameDataNameBool": flag} if flag else {}, "bdef": {}}


def enemy(name, ins):
    return node("ActorLogicEnemy", ins, ("Dead", "Logic_Alive"), InstanceName=name)


def read(flag):
    return node("HoldGameDataGetBoolSimple", (), ("Bool",), flag)


def set_true(flag, src, out):
    return node("TriggerGameDataSetBoolTrue", [("IsDrive", src, out)], (), flag)


def graphs(**files):
    return sf.Graphs({k.replace("__", "."): (v, lambda base, n: []) for k, v in files.items()})


class GraphRules(unittest.TestCase):
    def test_a_death_that_sets_the_flag_that_deletes_the_enemy(self):
        g = graphs(Room=[enemy("Enemy_Meg_12ab", [("Logic_Delete", 1, 0)]), read("DefeatMeg"),
                         node("OperateOR", [("BoolMulti", 0, 0)], ("False", "True")), set_true("DefeatMeg", 2, 1)])
        self.assertEqual(sf.ends("Enemy_Meg", g.deaths(), g.gone(), lambda f: True), ["DefeatMeg"])
        self.assertEqual(sf.ends("Enemy_Meg", g.deaths(), g.gone(), lambda f: False), [])

    def test_alive_or_a_negated_death_sets_no_end(self):
        g = graphs(Room=[enemy("Enemy_Meg_12ab", []), set_true("A", 0, 1),
                         node("OperateOR", [("BoolMulti", 0, 0)], ("False", "True")), set_true("B", 2, 0)])
        self.assertEqual(g.deaths(), {})

    def test_a_flag_that_only_keeps_it_from_being_made_counts_and_one_that_makes_it_does_not(self):
        g = graphs(Room=[enemy("Enemy_Meg_12ab", [("Logic_Create", 2, 0)]), read("Over"),
                         node("OperateOR", [("BoolMulti", 1, 0)], ("False", "True"))])
        self.assertEqual(g.gone(), {"Enemy_Meg": {"Over"}})
        g = graphs(Room=[enemy("Enemy_Meg_12ab", [("Logic_Create", 1, 0)]), read("Appear")])
        self.assertEqual(g.gone(), {})

    def test_through_a_module_both_ways(self):
        module = [enemy("Enemy_Octo_00ff", [("Logic_Delete", 1, 0)]), node("", (), ("Logic_Delete",), Name="Delete"),
                  node("", [("Out", 0, 0)], (), Name="BossOut")]
        g = graphs(Octo__logic__module=module,
                   Room=[node("Octo.logic.module", [("Delete", 1, 0)], ("BossOut",), InstanceName="Octo_1"),
                         read("OctoDefeat"), set_true("OctoDefeat", 0, 0)])
        self.assertEqual(g.deaths(), {"Enemy_Octo": {"OctoDefeat"}})
        self.assertEqual(g.gone(), {"Enemy_Octo": {"OctoDefeat"}})

    def test_classify(self):
        deaths = {"Enemy_Meg": {"DefeatMeg", "Chest"}, "Enemy_Beamos": {"A", "B"}}
        gone = {"Enemy_Meg": {"DefeatMeg"}, "Enemy_Beamos": {"A", "B"}}
        cast = {"Fight": ["Enemy_Meg", "Enemy_Meg_Dummy"], "Many": ["Enemy_Beamos"], "None": ["Enemy_Ganon"], "Talk": []}
        fights, unproven = sf.classify(["Fight", "Many", "None", "Talk"], cast.get, deaths, gone, lambda f: True)
        self.assertEqual(fights, [("Fight", "DefeatMeg")])
        self.assertEqual([s for s, _why in unproven], ["Many", "None"])

    def test_an_enemy_the_starts_own_flag_makes_is_no_fight_of_it(self):
        g = graphs(Room=[enemy("Enemy_Beth_12ab", [("Logic_Create", 1, 0), ("Logic_Delete", 2, 0)]), read("Generate"),
                         read("DefeatBeth")])
        self.assertEqual(g.made(), {"Enemy_Beth": {"Generate"}})
        ends = {"Enemy_Beth": {"DefeatBeth"}}
        fights, unproven = sf.classify(["Painting", "Hall"], lambda s: ["Enemy_Beth"], ends, ends, lambda f: True,
                                       lambda start, e: start == "Painting")
        self.assertEqual((fights, unproven), ([("Hall", "DefeatBeth")], []))
        self.assertEqual(sf.sets([("GameDataActor", sf.SET_BOOL, {"GameDataName": "Generate", "Value": True}, False),
                                  ("GameDataActor", sf.SET_BOOL, {"GameDataName": "Off", "Value": False}, False),
                                  ("GameDataActor", sf.SET_BOOL, {"GameDataName": "Maybe", "Value": True}, True)]),
                         {"Generate"})

    def test_starts_leave_out_what_is_never_sent(self):
        cpp = 'constexpr std::string_view kNames[] = {\n    "A", "B", "C", "D",\n};\n'
        inc = ('constexpr StorySetting kStorySettings[] = {\n    {"S", "A"},\n};\n'
               'constexpr StoryOwn kOwnStory[] = {\n    {"B", "takes it"},\n};\n'
               'constexpr StoryOwn kRoomStory[] = {\n    {"C", "turns it"},\n};\n'
               'constexpr std::string_view kNoSetting[] = {\n    "D",\n};\n')
        self.assertEqual(sf.story_starts(cpp, inc), ["A", "S"])


class Committed(unittest.TestCase):
    def setUp(self):
        def text(path):
            with open(os.path.join(REPO, path), encoding="utf-8") as f:
                return f.read()
        self.inc = text("lichii/hook/coop_story_fights.inc")
        self.rows = re.findall(r'\{"(\w+)", 0x([0-9a-f]{8})u, "(\w+)"\}', self.inc)
        self.open = re.findall(r'^    "(\w+)",  // (.*)$', self.inc, re.M)
        self.starts = sf.story_starts(text("lichii/hook/coop_shared_scenes.cpp"),
                                      text("lichii/hook/coop_story_requests.inc"))
        self.shared = set().union(*(quoted_names(text(s)) for s in SHARED_SOURCES))

    def test_rows_are_starts_and_shared_flags(self):
        self.assertTrue(self.rows)
        for start, flag_hash, flag in self.rows:
            with self.subTest(start):
                self.assertIn(start, self.starts)
                self.assertEqual(int(flag_hash, 16), sf.murmur3(flag))
                self.assertIn(flag, self.shared)
        self.assertFalse({r[0] for r in self.rows} & {s for s, _w in self.open})

    def test_meg_and_big_octo_are_there(self):
        ends = {start: flag for start, _h, flag in self.rows}
        self.assertEqual(ends["Dm_ForestTemple_0015"], "ForestTemple_DefeatMeg")
        self.assertEqual(ends["Get_StoneOfWater_RutoGetStone"], "Get_StoneOfWater_BigOctoDefeat")
        # Rule 5: these sisters come by a shared flag, and Amy's scene is her puzzle's.
        named = set(ends) | {s for s, _why in self.open}
        self.assertFalse(named & {f"Dm_ForestTemple_{n}" for n in ("0011", "0012", "0013", "0017", "0021", "0022",
                                                                    "0031", "0032")})
        self.assertEqual(ends["Dm_InsideJabu_Jabu_0030"], "Get_StoneOfWater_BigOctoDefeat")

    def test_render_writes_the_file_back(self):
        self.assertEqual(sf.render([(s, f) for s, _h, f in self.rows], self.open), self.inc)


if __name__ == "__main__":
    unittest.main()
