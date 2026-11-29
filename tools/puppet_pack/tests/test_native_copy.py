"""Row 11 G2: native_copy.py makes CoopNative_<Age> from the player's own pack (a small fake pack here)."""

import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..")))

from puppet_pack import build, byml, native_copy  # noqa: E402

AP = "Actor/Player_Adult.engine__actor__ActorParam.bgyml"
BASE = "Actor/Player_Base.engine__actor__ActorParam.bgyml"
PHYS = "Component/Physics/Player.engine__component__PhysicsParam.bgyml"
CS = "Phive/ControllerSetParam/Player.phive__ControllerSetParam.bgyml"
FOR_AREA = "Phive/RigidBodySensorParam/Player_ForArea.phive__RigidBodySensorParam.bgyml"
TGT = "Phive/RigidBodySensorParam/Player_Tgt_Body.phive__RigidBodySensorParam.bgyml"
ATK = "Phive/RigidBodySensorParam/Player_Atk_Punch.phive__RigidBodySensorParam.bgyml"
RECEIPT = "Phive/ContactCollectionSensorParam/PlayerReceipt.phive__ContactCollectionSensorParam.bgyml"
ELASTIC = "Phive/RigidBodyEntityParam/Player_ElasticBody.phive__RigidBodyEntityParam.bgyml"
SWEEP = "Phive/RigidBodyEntityParam/Player_ObjectSweep_Liftable.phive__RigidBodyEntityParam.bgyml"
MATTER = "Phive/CharacterMatterRigidBodyParam/Player.phive__CharacterMatterRigidBodyParam.bgyml"
LIFE = "Component/LifeParam/Player.game__component__LifeParam.bgyml"
LIFE_P = "Life/LifeParameters/Player.game__life__LifeParameters.bgyml"
AFF = "Component/AffiliationParam/Player.game__component__AffiliationParam.bgyml"
EMIT = "Component/PerceptionEmitterParam/Player.game__component__PerceptionEmitterParam.bgyml"
MODEL = "Component/ModelInfo/Player_Adult.engine__component__ModelInfo.bgyml"


def work(member):
    return "Work/" + member[:-6] + ".gyml"


def fake_members():
    docs = {
        AP: {"$parent": work(BASE), "Components": {"ModelInfoRef": "?" + MODEL}},
        BASE: {"Components": {"PhysicsRef": "?" + PHYS, "LifeRef": "?" + LIFE, "PerceptionEmitterRef": "?" + EMIT,
                              "AffiliationRef": "?" + AFF,
                              "ModelInfoRef": "?nothing", "PlayerRef": "?Component/PlayerParam/Player.bgyml"}},
        MODEL: {"ModelProjectName": "Player_Adult"},
        AFF: {"DefaultAffiliation": byml.UInt(145979025), "TargetAffiliations": [byml.UInt(2194130537)]},
        PHYS: {"ControllerSetPath": work(CS)},
        CS: {"InitializerName": "Character",
             "RigidBodySensorNamePathAry": [{"FilePath": work(TGT), "Name": "Body_Tgt"},
                                            {"FilePath": work(FOR_AREA), "Name": "ForArea"},
                                            {"FilePath": work(ATK), "Name": "Punch_L"}],
             "CColSensorNamePathAry": [{"FilePath": work(RECEIPT), "Name": "Tgt"},
                                       {"FilePath": work(RECEIPT), "Name": "ForArea"}],
             "RigidBodyEntityNamePathAry": [{"FilePath": work(ELASTIC), "Name": "Body"},
                                            {"FilePath": work(SWEEP), "Name": "SweepLiftable"}],
             "MatterRigidBodyNamePathAry": [{"FilePath": work(MATTER), "Name": "MainMatterRigidBody"}]},
        FOR_AREA: {"EnableSubLayerHitMask": "HitToArea", "LayerSensor": "Player", "ShapeName": "Player_ForArea"},
        TGT: {"EnableSubLayerHitMask": "PlayerTgt", "LayerSensor": "Player", "ShapeName": "Player_Tgt_Body"},
        ATK: {"EnableSubLayerHitMask": "NoHitVolvagia", "LayerSensor": "PlayerAttack", "ShapeName": "Player_Atk_Punch"},
        RECEIPT: {"LayerHitMask": "PlayerReceipt", "SortTypePoint": "DistanceFromOtherLastPosition"},
        ELASTIC: {"EnableSubLayerHitMask": "HitOnlyElasticBody", "LayerEntity": "Player", "ShapeName": "E"},
        SWEEP: {"EnableLayerHitMask": "ObjectAndSmallObject", "LayerEntity": "Object", "ShapeName": "S"},
        MATTER: {"LayerEntity": "Player", "Mass": 10.0},
        LIFE: {"$parent": "Work/Component/LifeParam/Default.game__component__LifeParam.gyml",
               "LifeParameters": work(LIFE_P)},
        LIFE_P: {"LifeGameDataSyncParam": "Work/Life/LifeGameDataSyncParam/Player.gyml", "MaxLife": 12},
        EMIT: {"AdvancedEmitters": {"AimTerror": "x"}, "IsResidentEmitter": True, "NoEmitUntilConditionsMet": False,
               "SubLayerSensor": "PerceptionPlayer"},
    }
    return {k: byml.dumps(v) for k, v in docs.items()}


def make():
    m = fake_members()
    files, doc, report = native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param)
    return m, files, doc, report


def load(files, ref):
    return byml.loads(files[build.ref_to_member(ref)])


class NativeCopyTest(unittest.TestCase):
    def test_name(self):
        self.assertEqual(native_copy.native_name("Child"), "CoopNative_Child")

    def test_keeps_the_player(self):
        _, files, doc, _ = make()
        comps = doc["Components"]
        self.assertEqual(comps["ModelInfoRef"], "?" + MODEL)  # the child (Player_Adult) wins over Player_Base
        self.assertEqual(comps["PlayerRef"], "?Component/PlayerParam/Player.bgyml")
        self.assertIn(MODEL, files)

    def test_sensors_on_nohit(self):
        _, files, doc, report = make()
        cs = load(files, load(files, doc["Components"]["PhysicsRef"])["ControllerSetPath"])
        self.assertEqual(report["sensors"], ["Body_Tgt", "ForArea", "Punch_L"])
        for e in cs["RigidBodySensorNamePathAry"]:
            self.assertIn("CoopNative_Adult_", e["FilePath"])
            s = load(files, e["FilePath"])
            self.assertEqual(s["LayerSensor"], "NoHit")
            self.assertNotIn("EnableSubLayerHitMask", s)
            self.assertTrue(s["ShapeName"].startswith("Player_"))  # the player's own shape

    def test_collections_collect_nothing(self):
        _, files, doc, _ = make()
        cs = load(files, load(files, doc["Components"]["PhysicsRef"])["ControllerSetPath"])
        for e in cs["CColSensorNamePathAry"]:
            c = load(files, e["FilePath"])
            self.assertEqual(c["LayerHitMask"], "NoHit")
            self.assertEqual(c["SortTypePoint"], "DistanceFromOtherLastPosition")

    def test_only_player_entities_move(self):
        _, files, doc, report = make()
        cs = load(files, load(files, doc["Components"]["PhysicsRef"])["ControllerSetPath"])
        ent = {e["Name"]: e["FilePath"] for e in cs["RigidBodyEntityNamePathAry"]}
        self.assertEqual(load(files, ent["Body"])["LayerEntity"], "NoHit")
        self.assertEqual(ent["SweepLiftable"], work(SWEEP))  # Object layer: the player's own
        self.assertEqual(report["entities"], ["Body"])
        # the ground body stays the player's
        self.assertEqual(cs["MatterRigidBodyNamePathAry"], [{"FilePath": work(MATTER), "Name": "MainMatterRigidBody"}])

    def test_game_files_unchanged(self):
        m, files, _, _ = make()
        for path in (FOR_AREA, TGT, RECEIPT, CS, PHYS, LIFE_P):
            if path in files:
                self.assertEqual(files[path], m[path])

    def test_life_off_the_save(self):
        _, files, doc, _ = make()
        life = load(files, doc["Components"]["LifeRef"])
        self.assertEqual(life["$parent"], "Work/Component/LifeParam/Default.game__component__LifeParam.gyml")
        params = load(files, life["LifeParameters"])
        self.assertNotIn("LifeGameDataSyncParam", params)
        self.assertEqual(params["MaxLife"], 12)

    def test_emitter_as_the_puppet(self):
        m, files, doc, _ = make()
        em = load(files, doc["Components"]["PerceptionEmitterRef"])
        path, data, _ = build.puppet_emitter(m, EMIT, "CoopPuppet_Adult")  # the puppet's own emitter
        self.assertEqual(em, byml.loads(data))
        self.assertTrue(em["IsResidentEmitter"])
        self.assertEqual(em["SubLayerSensor"], "PerceptionPlayer")
        self.assertNotIn("AdvancedEmitters", em)
        self.assertEqual(native_copy.EMITTER_DROP, build.EMITTER_DROP)
        self.assertEqual(doc["Components"]["AffiliationRef"], "?" + AFF)  # the player's, as the puppet's

    def test_missing_piece_fails(self):
        m = fake_members()
        del m[LIFE]
        with self.assertRaises(native_copy.NativeCopyError):
            native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param)

    def test_info_row(self):
        row = native_copy.native_info_row({"__RowId": "Player_Adult", "ActorName": "x", "InstanceHeapSize": 5}, "Adult")
        self.assertEqual(row, {"__RowId": "CoopNative_Adult", "InstanceHeapSize": 5})


if __name__ == "__main__":
    unittest.main()
