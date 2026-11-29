"""Tests for the enemy forms' actors (row 342, enemy_forms.py). Synthetic data only: no game files.

    python tools/puppet_pack/tests/test_enemy_forms.py
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

from puppet_pack import build, byml, enemy_forms, rstb  # noqa: E402

LAND = 860217336     # Enemy_Stalchild_LandBattle's brain verb (romfs SchedulerParam)
EVENT = 1811304898   # EnemyBase_EventAIAndHidden's
OTHER = 12345        # (a brain verb of another container: left out)

AP = "Actor/Enemy_Stalchild.engine__actor__ActorParam.bgyml"
BASE = "Actor/EnemyBase.engine__actor__ActorParam.bgyml"
BSA = "Component/BSAParam/Enemy_Stalchild.game__component__BSAParam.bgyml"
SCHED = "BSA/SchedulerParam/Enemy_Stalchild.game__bsa__SchedulerParam.bgyml"
AI = "AI/Enemy_Stalchild.action.root.ainb"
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
            "ModelInfoRef": "?Component/ModelInfo/Enemy_Stalchild.engine__component__ModelInfo.bgyml"}}),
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
        self.assertEqual(enemy_forms.FORMS, (("Enemy_Stalchild", "CoopForm_Stalchild"),))

    def test_the_hook_holds_the_form_in_a_kept_brain_verb(self):
        # 0.12.1 rc2's "back to Link after ~7 s": the hook set a brain verb whose container asks no move (no node).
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


if __name__ == "__main__":
    unittest.main()
