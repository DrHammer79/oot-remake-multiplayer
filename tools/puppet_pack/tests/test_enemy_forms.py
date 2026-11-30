"""Tests for the enemy forms' actors (row 342, enemy_forms.py). Synthetic data only: no game files.

    python tools/puppet_pack/tests/test_enemy_forms.py
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

from puppet_pack import build, byml, enemy_forms, rstb  # noqa: E402
from puppet_pack.boss_beaten import murmur3  # noqa: E402

LAND = 860217336     # Enemy_Stalchild_LandBattle's brain verb (romfs SchedulerParam)
EVENT = 1811304898   # EnemyBase_EventAIAndHidden's
OTHER = 12345        # (a brain verb of another container: left out)

AP = "Actor/Enemy_Stalchild.engine__actor__ActorParam.bgyml"
BASE = "Actor/EnemyBase.engine__actor__ActorParam.bgyml"
BSA = "Component/BSAParam/Enemy_Stalchild.game__component__BSAParam.bgyml"
SCHED = "BSA/SchedulerParam/Enemy_Stalchild.game__bsa__SchedulerParam.bgyml"
AI = "AI/Enemy_Stalchild.action.root.ainb"
PRES_DIR = "Component/BattlePresentationParam/"
PRES_SUFFIX = ".game__component__BattlePresentationParam.bgyml"
NO_BGM = PRES_DIR + "EnemyNoBattleBgm" + PRES_SUFFIX
MID_BOSS = PRES_DIR + "Enemy_IronKnuckle_Pair" + PRES_SUFFIX
PLAYER_AFF = "Component/AffiliationParam/Player.game__component__AffiliationParam.bgyml"
PLAYER_BB = "Component/Blackboard/BlackboardParamTable/ComponentAffiliation.engine__component__BlackboardParamTable.bgyml"


def enemy_members():
    return {
        BASE: byml.dumps({"Components": {
            "AffiliationRef": "?Component/AffiliationParam/EnemyCommon.game__component__AffiliationParam.bgyml",
            "DropRef": "?Component/DropParam/Drop_LowLevelEnemy_00.game__component__DropParam.bgyml"}}),
        AP: byml.dumps({"$parent": "Work/Actor/EnemyBase.engine__actor__ActorParam.gyml", "Components": {
            "BSARef": "?" + BSA,
            "ActorGameDataSetting": "?Component/ActorGameDataSetting/BancResetNoItemWarp.game__component__ActorGameDataSetting.bgyml",
            "ModelInfoRef": "?Component/ModelInfo/Enemy_Stalchild.engine__component__ModelInfo.bgyml",
            # A mid-boss presentation (as Enemy_IronKnuckle_Black's in the romfs): never the form's.
            "BattlePresentationRef": "?" + MID_BOSS}}),
        MID_BOSS: byml.dumps({"$parent": "Work/" + PRES_DIR + "EnemyMiddleBoss" + PRES_SUFFIX[:-6] + ".gyml",
                              "BattleGroupNameHash": byml.UInt(1853412701), "IsEnabledBattleGroup": True}),
        NO_BGM: byml.dumps({"BattlePresentationConditionList": []}),
        BSA: byml.dumps({"ActionSlotMainAin": "Work/AI/Root/Enemy_Stalchild.action.root.ain",
                         "BrainAinPath": "Work/AI/Root/Enemy_Stalchild.brain.root.ain",
                         "SchedulerParamPath": "Work/BSA/SchedulerParam/Enemy_Stalchild.game__bsa__SchedulerParam.gyml"}),
        SCHED: byml.dumps({"BrainVerbs": [
            {"ActionSeqContainer": "Work/Game/BSA/ActionSeqContainer/Enemy_Stalchild_LandBattle.game__bsa__ActionSeqContainer.gyml",
             "BrainVerb": byml.UInt(LAND), "EnterProcs": [], "LeaveProcs": []},
            {"ActionSeqContainer": "Work/Game/BSA/ActionSeqContainer/EnemyBase_EventAIAndHidden.game__bsa__ActionSeqContainer.gyml",
             "BrainVerb": byml.UInt(EVENT), "EnterProcs": [], "LeaveProcs": []},
            {"ActionSeqContainer": "Work/Game/BSA/ActionSeqContainer/EnemyBase_Wander.game__bsa__ActionSeqContainer.gyml",
             "BrainVerb": byml.UInt(OTHER), "EnterProcs": [], "LeaveProcs": []}],
            "UseCustomScheduler": False}),
        AI: b"AIB fake",
        "Component/ModelInfo/Enemy_Stalchild.engine__component__ModelInfo.bgyml": byml.dumps({"FmdbName": "x"}),
    }


def player():
    members = {
        PLAYER_AFF: byml.dumps({"BlackboardTableRef": "Work/" + PLAYER_BB[:-6] + ".gyml", "DefaultAffiliation": byml.UInt(1)}),
        PLAYER_BB: byml.dumps({}),
    }
    return members, {"AffiliationRef": "?" + PLAYER_AFF}


def form(members=None, player_parts=None):
    pm, pc = player_parts or player()
    return enemy_forms.build_form(members or enemy_members(), "Enemy_Stalchild", "CoopForm_Stalchild", pm, pc,
                                  build.flatten_actor_param, build.collect_members, build.ref_to_member,
                                  build.actor_param_path)


def hook_kinds():
    """The rows of lichii/hook/coop_enemy_forms_kinds.h kKinds: (enemy, actor, {nonzero verbs})."""
    import re
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    with open(os.path.join(root, "lichii", "hook", "coop_enemy_forms_kinds.h"), encoding="utf-8") as f:
        text = f.read()
    table = text[text.index("kKinds{{"):text.index("}};", text.index("kKinds{{"))]
    rows = []
    for m in re.finditer(r'\{\.enemy = "(\w+)", \.actor = "(\w+)",(.*?)\}', table, re.S):
        fields = dict(re.findall(r"\.(\w+) = (-?\d+)\b(?![.f])", m.group(3)))
        verbs = {int(fields[k]) for k in ("walk", "run", "attack", "a_verb", "a_back", "r_verb") if int(fields[k])}
        rows.append((m.group(1), m.group(2), verbs))
    return rows


def fake_ainb(commands=(), nodes=(), verbs=()):
    """A minimal AI file as ainb.py reads one: commands (names), nodes (type names) and `ActionVerb` immediate
    parameters with `verbs` (0x10 each after the nodes: name, 0x0000ffff, type, value), the string pool last."""
    import struct
    strings = b""
    offsets = {}
    for n in list(commands) + list(nodes) + (["ActionVerb"] if verbs else []):
        if n not in offsets:
            offsets[n] = len(strings)
            strings += n.encode() + b"\0"
    head = bytearray(0x74)
    head[0:4] = b"AIB "
    pool = 0x74 + 0x18 * len(commands) + 0x3C * len(nodes) + 0x10 * len(verbs)
    struct.pack_into("<IIII", head, 4, 0x408, 0, len(commands), len(nodes))
    struct.pack_into("<I", head, 0x24, pool)
    body = bytearray()
    for c in commands:
        e = bytearray(0x18)
        struct.pack_into("<I", e, 0, offsets[c])
        body += e
    for n in nodes:
        e = bytearray(0x3C)
        struct.pack_into("<I", e, 8, offsets[n])
        body += e
    for v in verbs:
        body += struct.pack("<IIII", offsets["ActionVerb"], 0xFFFF, 0x800000, v)
    return bytes(head + body + strings)


CONT = "Game/BSA/ActionSeqContainer/Enemy_Stalchild_LandBattle.game__bsa__ActionSeqContainer.bgyml"
FIGHT_AI = "AI/Enemy_Stalchild_LandBattle.actionseq.root.ainb"
STALCHILD_MOVES = ["Walk", "Run", "BasicAttack", "Disappear", "Appear", "Wait"]
STALCHILD_ASKS = (1, 40, 96, 112)  # its fight AI's ActionVerbs (Appear 95: the container's Simple, below)


def checked_members(fight_nodes=("ExecuteBSAInvokeActionVerbWithArgs",), commands=STALCHILD_MOVES, fight_in_pack=True,
                    asks=STALCHILD_ASKS, simple_verb="Appear"):
    m = enemy_members()
    m[AI] = fake_ainb(commands=commands, nodes=("ExecuteGenericDummyAction",))
    m[CONT] = byml.dumps({"ActionSeqs": [
        {"$type": "game__bsa__ActionSeq_Simple", "AinPath": "Work/AI/Root/Simple.actionseq.root.ain",
         "ActionVerb": byml.UInt(murmur3(simple_verb))},
        {"$type": "game__bsa__ActionSeq_RangeKeepMove",
         "AinPath": "Work/AI/Root/Enemy_Stalchild_LandBattle.actionseq.root.ain"}]})
    fight = fake_ainb(nodes=("QueryBSAGetActionVerb",) + tuple(fight_nodes), verbs=asks)
    gai = {}
    (m if fight_in_pack else gai)[FIGHT_AI] = fight
    return m, gai


def check(members, gai, name="CoopForm_Stalchild"):
    return enemy_forms.check_form(members, "Enemy_Stalchild", name, gai, build.flatten_actor_param,
                                  build.ref_to_member)


class CheckFormTest(unittest.TestCase):
    """A kind is made only when the game can drive it (forms-kinds-342): its fight AI names an ask node and its
    action root plays every move the hook asks."""

    def test_a_drivable_kind_passes(self):
        m, gai = checked_members()
        self.assertEqual(check(m, gai), 1)

    def test_a_fight_ai_without_an_ask_node_is_left_out(self):
        # (0.13.0 rc2's 7 s drop back: a container whose AI asks no move names no node)
        m, gai = checked_members(fight_nodes=())
        with self.assertRaisesRegex(enemy_forms.FormError, "names no node"):
            check(m, gai)

    def test_a_fight_ai_in_ai_global_counts_only_with_it(self):
        m, gai = checked_members(fight_in_pack=False)
        self.assertEqual(check(m, gai), 1)
        with self.assertRaises(enemy_forms.FormError):
            check(m, {})

    def test_a_move_the_action_root_lacks_is_left_out(self):
        m, gai = checked_members(commands=["Walk", "Run", "BasicAttack", "Disappear", "Appear:Fast", "Wait"])
        with self.assertRaisesRegex(enemy_forms.FormError, "no Appear command"):
            check(m, gai)  # (a variation is not the plain command the hook asks)

    def test_no_fight_container_or_unknown_kind(self):
        m, gai = checked_members()
        sched = byml.loads(m[SCHED])
        sched["BrainVerbs"] = [v for v in sched["BrainVerbs"] if enemy_forms._num(v["BrainVerb"]) != LAND]
        m[SCHED] = byml.dumps(sched)
        with self.assertRaisesRegex(enemy_forms.FormError, "no LandBattle"):
            check(m, gai)
        with self.assertRaisesRegex(enemy_forms.FormError, "not a kind"):
            check(*checked_members(), name="CoopForm_Nothing")
        m, gai = checked_members()
        del m[CONT]
        with self.assertRaises(enemy_forms.FormError):
            check(m, gai)

    def test_every_move_must_be_one_its_own_ai_asks(self):
        # (review-a105-3: a move the enemy's AI never asks may need what only its AI sets up)
        m, gai = checked_members(asks=(40, 96, 112), simple_verb="Appear")
        with self.assertRaisesRegex(enemy_forms.FormError, "asks Walk"):
            check(m, gai)
        m, gai = checked_members(simple_verb="Wait")
        with self.assertRaisesRegex(enemy_forms.FormError, "asks Appear"):
            check(m, gai)  # Appear only asked by the Simple container's own verb
        m, gai = checked_members(fight_in_pack=False)
        self.assertEqual(check(m, gai), 1)  # asks read from AI.Global too
        m, gai = checked_members()
        self.assertEqual(enemy_forms.asked_verbs(m, gai, byml.loads(m[BSA]), build.ref_to_member, {"Appear": 95}),
                         {1, 40, 95, 96, 112})

    def test_a_kind_whose_ai_starts_an_event_or_writes_gamedata_is_left_out(self):
        # P7 (review-a105-6): Nabooru's Iron Knuckle and the Gerudo Thief start their fight event from the brain root
        # (BossCommon.StartEvent.module); the Thief's InterruptDie writes its GameData (a save write). A form must not.
        self.assertEqual(enemy_forms.FORM_REFUSED_NODES, ("StartEvent", "SetNonStructGameData", "SetGameData"))
        for node in ("BossCommon.StartEvent.module", "OneShotSetNonStructGameDataBool"):
            with self.subTest(node=node):
                m, gai = checked_members()
                m["AI/Enemy_Stalchild.brain.root.ainb"] = fake_ainb(nodes=("ExecuteGenericDummyAction", node))
                with self.assertRaisesRegex(enemy_forms.FormError, "starts an event or writes GameData"):
                    check(m, gai)
                # ... also in a file only AI.Global holds (a container's fight AI)
                m, gai = checked_members(fight_in_pack=False,
                                         fight_nodes=("ExecuteBSAInvokeActionVerbWithArgs", node))
                with self.assertRaisesRegex(enemy_forms.FormError, FIGHT_AI):
                    check(m, gai)
        m, gai = checked_members()
        self.assertEqual(enemy_forms.refused_nodes(m, gai, byml.loads(m[BSA])), [])
        self.assertEqual(check(m, gai), 1)  # a plain query or dummy node is fine

    def test_the_refused_nodes_are_looked_for_in_every_kept_ai_file(self):
        # review-a105-6 (dbe8b3668): every BSAParam root (ActionSlotSubAin, PostSensorUtilityAinPath ... in AI.Global)
        # and every module a node runs (`<X>.module`, followed recursively: pack first, then AI.Global).
        bad = "OneShotSetNonStructGameDataBool"
        for key in ("ActionSlotSubAin", "PostSensorUtilityAinPath", "NoCalcSkipUtilityAin", "ActionSlotSPAin"):
            with self.subTest(root=key):
                m, gai = checked_members()
                bsa = byml.loads(m[BSA])
                bsa[key] = "Work/AI/Root/Enemy/Enemy_Other.sub.action.root.ain"
                m[BSA] = byml.dumps(bsa)
                gai["AI/Enemy_Other.sub.action.root.ainb"] = fake_ainb(nodes=(bad,))
                with self.assertRaisesRegex(enemy_forms.FormError, "Enemy_Other.sub.action.root.ainb " + bad):
                    check(m, gai)
        # A module in AI.Global, run from the pack's brain root, which runs another module that writes GameData.
        m, gai = checked_members()
        m["AI/Enemy_Stalchild.brain.root.ainb"] = fake_ainb(nodes=("EnemyCommon.Die.module",))
        gai["AI/EnemyCommon.Die.module.ainb"] = fake_ainb(nodes=("ExecuteGenericDummyAction", "Inner.Record.module"))
        gai["AI/Inner.Record.module.ainb"] = fake_ainb(nodes=(bad,))
        with self.assertRaisesRegex(enemy_forms.FormError, "Inner.Record.module.ainb " + bad):
            check(m, gai)
        kept = enemy_forms.kept_ai_files(m, gai, byml.loads(m[BSA]))
        self.assertIn("AI/EnemyCommon.Die.module.ainb", kept)
        self.assertIn("AI/Inner.Record.module.ainb", kept)
        # The pack's own copy of a module is the one read (pack first); a module in neither is skipped.
        m["AI/Inner.Record.module.ainb"] = fake_ainb(nodes=("ExecuteGenericDummyAction",))
        self.assertEqual(check(m, gai), 1)
        m, gai = checked_members()
        m["AI/Enemy_Stalchild.brain.root.ainb"] = fake_ainb(nodes=("Missing.Thing.module",))
        self.assertEqual(check(m, gai), 1)
        # Only P2-P6's files count for asked moves: a verb a shared module asks is not the enemy's own ask.
        m, gai = checked_members(asks=(40, 96, 112))
        m["AI/Enemy_Stalchild.brain.root.ainb"] = fake_ainb(nodes=("Shared.Walk.module",))
        gai["AI/Shared.Walk.module.ainb"] = fake_ainb(nodes=("ExecuteGenericDummyAction",), verbs=(1,))
        with self.assertRaisesRegex(enemy_forms.FormError, "asks Walk"):
            check(m, gai)

    def test_only_p1s_stalchild_run_is_kept_unasked(self):
        # Row 0 stays as P1 shipped it (A #105 21:57): its Run is not asked by its AI but is kept; no other kind's.
        self.assertEqual(enemy_forms.P1_KEPT, {"CoopForm_Stalchild": ("Run",)})
        self.assertIn(("Run", 4), enemy_forms.MOVES["CoopForm_Stalchild"])
        m, gai = checked_members()  # (STALCHILD_ASKS has no Run 4)
        self.assertEqual(check(m, gai), 1)
        m, gai = checked_members(commands=["Walk", "BasicAttack", "Disappear", "Appear", "Wait"])
        with self.assertRaisesRegex(enemy_forms.FormError, "no Run command"):
            check(m, gai)  # (still checked against the action root)

    def test_ai_global_is_the_newest_product_pack(self):
        with tempfile.TemporaryDirectory() as pack:
            self.assertEqual(enemy_forms.read_ai_global(os.path.join(pack, "none"), None), {})
            self.assertEqual(enemy_forms.read_ai_global(pack, None), {})
            for n in ("AI.Global.Product.99.pack.zs", "AI.Global.Product.111.pack.zs", "AI.Global.Product.x.pack.zs",
                      "AIScheduleParam.pack.zs"):
                open(os.path.join(pack, n), "wb").close()
            seen = []
            self.assertEqual(enemy_forms.read_ai_global(pack, lambda p: seen.append(os.path.basename(p)) or {"a": b""}),
                             {"a": b""})
            self.assertEqual(seen, ["AI.Global.Product.111.pack.zs"])

    def test_ainb_readers(self):
        from puppet_pack import ainb
        data = fake_ainb(commands=["BasicAttack", "Jump:ToBehind"], nodes=["A", "B", "A"])
        self.assertEqual(ainb.command_names(data), ["BasicAttack", "Jump:ToBehind"])
        self.assertEqual(ainb.count_nodes(data, "A"), 2)
        self.assertEqual(ainb.count_nodes(data, "C"), 0)
        self.assertEqual(ainb.int_params(fake_ainb(nodes=["A"], verbs=(1, 112)), "ActionVerb"), [1, 112])
        self.assertEqual(ainb.int_params(data, "ActionVerb"), [])


class EnemyFormTest(unittest.TestCase):
    def test_the_form_keeps_its_fight_and_event_containers(self):
        files = form()
        comps = byml.loads(files["Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml"])["Components"]
        # Flat (no $parent), the enemy's own components, the player's affiliation, no save and no drops.
        self.assertEqual(comps["ModelInfoRef"], "?Component/ModelInfo/Enemy_Stalchild.engine__component__ModelInfo.bgyml")
        self.assertEqual(comps["AffiliationRef"], "?" + PLAYER_AFF)
        self.assertNotIn("ActorGameDataSetting", comps)
        self.assertNotIn("DropRef", comps)
        own_bsa = "Component/BSAParam/CoopForm_Stalchild.game__component__BSAParam.bgyml"
        self.assertEqual(comps["BSARef"], "?" + own_bsa)
        bsa = byml.loads(files[own_bsa])
        self.assertEqual(bsa["SchedulerParamPath"],
                         "Work/BSA/SchedulerParam/CoopForm_Stalchild.game__bsa__SchedulerParam.gyml")
        self.assertEqual(bsa["ActionSlotMainAin"], "Work/AI/Root/Enemy_Stalchild.action.root.ain")  # its own moves
        sched = byml.loads(files["BSA/SchedulerParam/CoopForm_Stalchild.game__bsa__SchedulerParam.bgyml"])
        self.assertEqual([enemy_forms._num(v["BrainVerb"]) for v in sched["BrainVerbs"]], [LAND, EVENT])
        self.assertIs(sched["UseCustomScheduler"], False)

    def test_every_form_gets_the_no_battle_presentation(self):
        # review-a105-6 13: a mid-boss enemy's presentation (its BGM, its battle group) is never the form's.
        files = form()
        comps = byml.loads(files["Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml"])["Components"]
        self.assertEqual(comps["BattlePresentationRef"], "?" + NO_BGM)
        self.assertEqual(comps["BattlePresentationRef"], "?" + enemy_forms.FORM_BATTLE_PRESENTATION)
        self.assertIn(NO_BGM, files)  # the game's own member, kept from the enemy's pack
        self.assertEqual(byml.loads(files[NO_BGM]), {"BattlePresentationConditionList": []})  # unchanged
        # The others' copy is made from the form's files: the same presentation.
        copy, copy_files = enemy_forms.make_copy_variant(files, "CoopForm_Stalchild", build.actor_param_path)
        copy_comps = byml.loads(copy_files[build.actor_param_path(copy)])["Components"]
        self.assertEqual(copy_comps["BattlePresentationRef"], "?" + NO_BGM)
        # A source with no presentation at all gets it too.
        m = enemy_members()
        ap = byml.loads(m[AP])
        del ap["Components"]["BattlePresentationRef"]
        m[AP] = byml.dumps(ap)
        comps = byml.loads(form(m)["Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml"])["Components"]
        self.assertEqual(comps["BattlePresentationRef"], "?" + NO_BGM)
        # A pack without the member is left out, never given an invented one.
        m = enemy_members()
        del m[NO_BGM]
        with self.assertRaises(enemy_forms.FormError):
            form(m)

    def test_every_enemy_file_is_kept_but_its_actor_param(self):
        files = form()
        for k in (BASE, BSA, SCHED, AI):  # the AI roots load from the actor's own pack
            self.assertIn(k, files)
        self.assertNotIn(AP, files)
        self.assertEqual(files[AI], b"AIB fake")
        self.assertIn(PLAYER_AFF, files)
        self.assertIn(PLAYER_BB, files)  # what the player's affiliation names comes with it
        self.assertFalse([k for k in files if k.endswith(".ainb") and "CoopForm" in k])  # no AI file of ours (issue 198)

    def test_errors(self):
        m = enemy_members()
        del m[SCHED]
        with self.assertRaises(enemy_forms.FormError):
            form(m)
        m = enemy_members()
        del m[BSA]
        with self.assertRaises(enemy_forms.FormError):
            form(m)
        with self.assertRaises(enemy_forms.FormError):
            form(player_parts=({}, {}))
        with self.assertRaises(enemy_forms.FormError):
            enemy_forms.form_scheduler({"UseCustomScheduler": False})

    def test_row(self):
        row = enemy_forms.form_row({"__RowId": "Enemy_Stalchild", "ELinkUserName": "Enemy_Stalchild",
                                    "SLinkUserName": "Enemy_Stalchild", "CalcRadius": 30.0},
                                   "CoopForm_Stalchild", build.INFO_OVERRIDES)
        self.assertEqual(row["__RowId"], "CoopForm_Stalchild")
        self.assertEqual(row["ELinkUserName"], "Enemy_Stalchild")  # its effects and sounds play
        self.assertEqual(row["CalcRadius"], 100000.0)

    def test_the_hook_makes_the_same_forms(self):
        # The hook's rows (coop_enemy_forms_kinds.h kKinds): the same actors in the same order (row 0 the Stalchild,
        # the default), and the same verbs as the moves the pack checks (one source: each verb's command name here).
        rows = hook_kinds()
        self.assertEqual([(e, a) for e, a, _ in rows], list(enemy_forms.FORMS))
        self.assertEqual(enemy_forms.FORMS[0], ("Enemy_Stalchild", "CoopForm_Stalchild"))
        for enemy, actor, verbs in rows:
            with self.subTest(actor=actor):
                self.assertEqual(actor, "CoopForm_" + enemy[len("Enemy_"):])
                self.assertEqual(verbs, {v for _, v in enemy_forms.MOVES[actor]})

    def test_every_kind_is_held_in_the_fight_verb_the_pack_keeps(self):
        self.assertEqual(enemy_forms.FIGHT_BRAIN_VERB, LAND)
        self.assertIn(enemy_forms.FIGHT_BRAIN_VERB, enemy_forms.FORM_KEEP_BRAIN_VERBS)

    def test_the_hook_holds_the_form_in_a_kept_brain_verb(self):
        # 0.13.0 rc2's "back to Link after ~7 s": the hook set a brain verb whose container asks no move (no node).
        # The verb the hook holds the form in must be one the pack keeps, and the fight's (its AI asks moves).
        import re
        root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
        with open(os.path.join(root, "lichii", "hook", "coop_enemy_forms_game.h"), encoding="utf-8") as f:
            m = re.search(r"kDrivenBrainVerb = (\d+)u;", f.read())
        self.assertIsNotNone(m)
        self.assertEqual(int(m.group(1)), LAND)
        self.assertIn(LAND, enemy_forms.FORM_KEEP_BRAIN_VERBS)

    def test_write_leaves_out_a_missing_enemy(self):
        with tempfile.TemporaryDirectory() as romfs:
            os.makedirs(os.path.join(romfs, "Pack", "Actor"))
            with self.assertRaises(build.BuildError):  # no player pack: the build says so
                build.write_enemy_forms(romfs, romfs, None, rstb.Rstb(), {}, [], [], log=lambda *_: None)


class FormCopyTest(unittest.TestCase):
    """Row 342 P3: the other games' copy of a form (enemy_forms.make_copy_variant)."""

    def with_sensor(self):
        m = enemy_members()
        base = byml.loads(m[BASE])
        base["Components"]["SensorHitRef"] = "?Component/SensorHitParam/Enemy.game__component__SensorHitParam.bgyml"
        m[BASE] = byml.dumps(base)
        return m

    def test_the_copy_gives_and_takes_no_hit_but_is_the_form_otherwise(self):
        files = form(self.with_sensor())
        form_comps = byml.loads(files["Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml"])["Components"]
        self.assertIn("SensorHitRef", form_comps)  # the player's own form fights
        name, copy = enemy_forms.make_copy_variant(files, "CoopForm_Stalchild", build.actor_param_path)
        self.assertEqual(name, "CoopFormCopy_Stalchild")
        comps = byml.loads(copy["Actor/CoopFormCopy_Stalchild.engine__actor__ActorParam.bgyml"])["Components"]
        self.assertNotIn("SensorHitRef", comps)
        self.assertEqual({k: v for k, v in form_comps.items() if k != "SensorHitRef"}, comps)
        self.assertNotIn("Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml", copy)
        for k, v in files.items():  # every other file is the form's own (its BSA, scheduler, AI, model)
            if k != "Actor/CoopForm_Stalchild.engine__actor__ActorParam.bgyml":
                self.assertEqual(copy[k], v)

    def test_copy_name_errors(self):
        with self.assertRaises(enemy_forms.FormError):
            enemy_forms.copy_name("Enemy_Stalchild")
        with self.assertRaises(enemy_forms.FormError):
            enemy_forms.make_copy_variant({}, "CoopForm_Stalchild", build.actor_param_path)

    def test_the_hook_makes_the_same_copy_names(self):
        import re
        root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
        with open(os.path.join(root, "lichii", "hook", "coop_form_copies.h"), encoding="utf-8") as f:
            text = f.read()
        self.assertIsNotNone(re.search(r'kCopyPrefix = "CoopFormCopy_";', text))
        self.assertIsNotNone(re.search(r'kFormPrefix = "CoopForm_";', text))
        self.assertTrue(enemy_forms.COPY_VARIANT)


def _make_msbt(entries):
    """An MSBT's bytes (test_msbt.make_msbt, loaded from beside this file): entries [(label, items)]."""
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "_test_msbt_for_forms", os.path.join(os.path.dirname(os.path.abspath(__file__)), "test_msbt.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.make_msbt(entries)


class _Plain:
    """dicts for write_form_names: the archives are written uncompressed here."""
    @staticmethod
    def decompress(data):
        return data


class FormNamesTest(unittest.TestCase):
    """A #105 01:35: the strip shows each form by the game's own name (enemy_forms.NAMES_FILE)."""

    def test_game_names_take_the_text_without_its_tags(self):
        from puppet_pack import msbt
        en = msbt.read(_make_msbt([("Enemy_Foo_Name", ["Foo Bar"]), ("Enemy_Bar_Name", [])]))
        de = msbt.read(_make_msbt([("Enemy_Foo_Name", [msbt.Tag(201, 1, b"\x01\x00"), "Das  Foo\t"])]))
        names = enemy_forms.game_names({"USen": en, "EUde": de}, ["Enemy_Foo", "Enemy_Bar", "Enemy_None"])
        self.assertEqual(names, {"Enemy_Foo": {"USen": "Foo Bar", "EUde": "Das Foo"}})

    def test_names_text_one_line_per_form_and_language(self):
        text = enemy_forms.names_text([("Enemy_Foo", "CoopForm_Foo"), ("Enemy_Bar", "CoopForm_Bar")],
                                      {"Enemy_Foo": {"USen": "Foo", "EUde": "Föö"}})
        self.assertEqual(text, "CoopForm_Foo\tEUde\tFöö\nCoopForm_Foo\tUSen\tFoo\n")

    def test_mals_archives_newest_product_per_language(self):
        with tempfile.TemporaryDirectory() as d:
            for n in ("USen.Product.100.sarc.zs", "USen.Product.110.sarc.zs", "EUde.Product.99.sarc.zs",
                      "USen.Product.x.sarc.zs", "readme.txt"):
                open(os.path.join(d, n), "wb").close()
            got = enemy_forms.mals_archives(d)
            self.assertEqual(sorted(got), ["EUde", "USen"])
            self.assertTrue(got["USen"].endswith("USen.Product.110.sarc.zs"))
            self.assertEqual(enemy_forms.mals_archives(os.path.join(d, "missing")), {})

    def test_write_form_names_beside_the_manifest(self):
        from puppet_pack import sarc
        with tempfile.TemporaryDirectory() as d:
            romfs, mod = os.path.join(d, "romfs"), os.path.join(d, "mod")
            os.makedirs(os.path.join(romfs, "Mals"))
            os.makedirs(mod)
            arc = sarc.write({enemy_forms.NAMES_MSBT: _make_msbt([("Enemy_Stalchild_Name", ["Bone Kid"])])})
            with open(os.path.join(romfs, "Mals", "USen.Product.110.sarc.zs"), "wb") as f:
                f.write(arc)
            with open(os.path.join(romfs, "Mals", "EUde.Product.110.sarc.zs"), "wb") as f:
                f.write(b"not an archive")
            forms = [{"actor": "CoopForm_Stalchild", "from": "Enemy_Stalchild"},
                     {"actor": "CoopFormCopy_Stalchild", "from": "Enemy_Stalchild", "copy_of": "CoopForm_Stalchild"}]
            logs = []
            build.write_form_names(romfs, mod, _Plain, forms, logs.append)
            path = os.path.join(mod, enemy_forms.NAMES_FILE)
            with open(path, encoding="utf-8") as f:
                self.assertEqual(f.read(), "CoopForm_Stalchild\tUSen\tBone Kid\n")
            self.assertTrue(any("EUde not read" in line for line in logs))
            build.write_form_names(romfs, mod, _Plain, [], logs.append)  # no form made: the old file goes
            self.assertFalse(os.path.exists(path))


if __name__ == "__main__":
    unittest.main()
