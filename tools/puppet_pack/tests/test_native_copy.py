"""Row 11 G2/G3: native_copy.py makes CoopNative_<Age> from the player's own pack (a small fake pack here)."""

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
CLIMB = "Phive/CharacterMatterRigidBodyParam/PlayerClimb.phive__CharacterMatterRigidBodyParam.bgyml"
WEIGHT = "Phive/CharacterMatterRigidBodyParam/PlayerWeight.phive__CharacterMatterRigidBodyParam.bgyml"
PROJECT_BASE = "Work/Phive/CharacterMatterRigidBodyParam/ProjectBase.phive__CharacterMatterRigidBodyParam.gyml"
DAMAGE = "Life/DamageParameters/Player.game__life__DamageParameters.bgyml"
DEATH = "Component/DeathParam/Player.game__component__DeathParam.bgyml"
LIFE = "Component/LifeParam/Player.game__component__LifeParam.bgyml"
LIFE_P = "Life/LifeParameters/Player.game__life__LifeParameters.bgyml"
AFF = "Component/AffiliationParam/Player.game__component__AffiliationParam.bgyml"
EMIT = "Component/PerceptionEmitterParam/Player.game__component__PerceptionEmitterParam.bgyml"
MODEL = "Component/ModelInfo/Player_Adult.engine__component__ModelInfo.bgyml"
ANIM = "Component/AnimationParam/Player_Adult.engine__component__AnimationParam.bgyml"


def work(member):
    return "Work/" + member[:-6] + ".gyml"


def fake_members():
    docs = {
        AP: {"$parent": work(BASE), "Components": {"ModelInfoRef": "?" + MODEL}},
        BASE: {"Components": {"PhysicsRef": "?" + PHYS, "LifeRef": "?" + LIFE, "PerceptionEmitterRef": "?" + EMIT,
                              "AffiliationRef": "?" + AFF, "DeathRef": "?" + DEATH,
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
             "MatterRigidBodyNamePathAry": [{"FilePath": work(MATTER), "Name": "MainMatterRigidBody"},
                                            {"FilePath": work(CLIMB), "Name": "ClimbMatterRigidBody"},
                                            {"FilePath": work(WEIGHT), "Name": "WeightBody"}]},
        FOR_AREA: {"EnableSubLayerHitMask": "HitToArea", "LayerSensor": "Player", "ShapeName": "Player_ForArea"},
        TGT: {"EnableSubLayerHitMask": "PlayerTgt", "LayerSensor": "Player", "ShapeName": "Player_Tgt_Body"},
        ATK: {"EnableSubLayerHitMask": "NoHitVolvagia", "LayerSensor": "PlayerAttack", "ShapeName": "Player_Atk_Punch"},
        RECEIPT: {"LayerHitMask": "PlayerReceipt", "SortTypePoint": "DistanceFromOtherLastPosition"},
        ELASTIC: {"EnableSubLayerHitMask": "HitOnlyElasticBody", "LayerEntity": "Player", "ShapeName": "E"},
        SWEEP: {"EnableLayerHitMask": "ObjectAndSmallObject", "LayerEntity": "Object", "ShapeName": "S"},
        # the romfs's own values (Player_Adult pack): ProjectBase is outside the pack
        MATTER: {"$parent": PROJECT_BASE, "LayerEntity": "Player", "Mass": 10.0, "Shapes": ["Player_Body"],
                 "MassForWater": 7.0, "WaterEffectiveHeight": 1.2},
        CLIMB: {"$parent": PROJECT_BASE, "LayerEntity": "Player", "SubLayerEntity": "ClimbingPlayer", "Mass": 10.0},
        WEIGHT: {"$parent": PROJECT_BASE, "LayerEntity": "Player", "Mass": 90.0},
        DAMAGE: {"DamageCalculatorExtensionType": byml.UInt(145979025),
                 "ExternalDamageParameters": {"DamageRates": {"85358548": 1.0, "388620384": 1.0},
                                              "GuardableAngleMaxDeg": 120.0, "IsForbidInstaKill": False,
                                              "HammerShockwaveDamageParameters": {"Damage": 1, "IsEnable": False},
                                              "ImpulseDamageParameters": {"IntensitySmashDamage": 12}},
                 "InternalDamageParameters": {
                     "BurnDamageParameters": {"BurnContinuousDamage": 1, "IgnitionDamage": 0},
                     "FallDamageParameters": {"FallDamageHighPerMeter": 0.2, "FallDamageHighStart": 20.0,
                                              "FallDamageInstaKillHeight": -1.0, "FallDamageMin": 2,
                                              "FallDamagePerMeter": 0.2, "FallDamageStartHeight": 10.0},
                     "LavaDamageParameters": {"ContinuousDamage": 0, "Damage": 1},
                     "UnderwaterDamageParameters": {"ContinuousDamage": 0, "Damage": 1}}},
        DEATH: {"$parent": "Work/Component/DeathParam/Default.game__component__DeathParam.gyml",
                "DeathProcedures": "Work/System/CombinationDataTableData/Player_game__death__DeathReasonProcedures"
                                   ".pp__CombinationDataTableData.gyml"},
        LIFE: {"$parent": "Work/Component/LifeParam/Default.game__component__LifeParam.gyml",
               "LifeParameters": work(LIFE_P), "DamageParameters": work(DAMAGE)},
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

    def test_ground_body_is_the_puppets(self):
        m, files, doc, report = make()
        cs = load(files, load(files, doc["Components"]["PhysicsRef"])["ControllerSetPath"])
        matter = {e["Name"]: e["FilePath"] for e in cs["MatterRigidBodyNamePathAry"]}
        self.assertEqual(report["matter"], ["MainMatterRigidBody", "ClimbMatterRigidBody", "WeightBody"])
        main = load(files, matter["MainMatterRigidBody"])
        self.assertEqual(main, build.npc_matter_body(native_copy._merged(m, MATTER)))  # as the puppet's body
        self.assertEqual(main["$parent"], build.MATTER_NPC_PARENT)
        self.assertNotIn("LayerEntity", main)  # Npc_Default's Character / NPC
        self.assertEqual(main["Shapes"], ["Player_Body"])
        for name in ("ClimbMatterRigidBody", "WeightBody"):
            self.assertIn("CoopNative_Adult_", matter[name])
            body = load(files, matter[name])
            self.assertEqual(body["LayerEntity"], "NoHit")
            self.assertEqual(body["$parent"], PROJECT_BASE)
        self.assertEqual(load(files, matter["WeightBody"])["Mass"], 90.0)
        # the character controller still names the same three bodies
        self.assertEqual([e["Name"] for e in cs["MatterRigidBodyNamePathAry"]],
                         [e["Name"] for e in byml.loads(m[CS])["MatterRigidBodyNamePathAry"]])

    def test_no_ground_body_fails(self):
        m = fake_members()
        cs = byml.loads(m[CS])
        cs["MatterRigidBodyNamePathAry"] = cs["MatterRigidBodyNamePathAry"][1:]
        m[CS] = byml.dumps(cs)
        with self.assertRaises(native_copy.NativeCopyError):
            native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param)

    def test_takes_no_damage(self):
        _, files, doc, _ = make()
        life = load(files, doc["Components"]["LifeRef"])
        self.assertIn("CoopNative_Adult_", life["DamageParameters"])
        d = load(files, life["DamageParameters"])
        ext, internal = d["ExternalDamageParameters"], d["InternalDamageParameters"]
        self.assertEqual(set(ext["DamageRates"].values()), {0.0})
        self.assertTrue(ext["IsForbidInstaKill"])
        self.assertEqual(ext["GuardableAngleMaxDeg"], 120.0)  # an angle, not an amount
        self.assertEqual(ext["HammerShockwaveDamageParameters"], {"Damage": 0, "IsEnable": False})
        self.assertEqual(ext["ImpulseDamageParameters"]["IntensitySmashDamage"], 0)
        fall = internal["FallDamageParameters"]
        self.assertEqual((fall["FallDamageMin"], fall["FallDamagePerMeter"], fall["FallDamageHighPerMeter"]),
                         (0, 0.0, 0.0))
        self.assertEqual((fall["FallDamageStartHeight"], fall["FallDamageHighStart"], fall["FallDamageInstaKillHeight"]),
                         (10.0, 20.0, -1.0))
        self.assertIsInstance(fall["FallDamageMin"], int)
        for key in ("BurnDamageParameters", "LavaDamageParameters", "UnderwaterDamageParameters"):
            self.assertEqual(set(internal[key].values()), {0}, key)
        self.assertEqual(d["DamageCalculatorExtensionType"], byml.UInt(145979025))

    def test_never_dies_on_its_own(self):
        _, files, doc, report = make()
        death = load(files, doc["Components"]["DeathRef"])
        self.assertIn("DeathRef", report["components"])
        self.assertEqual(death["$parent"], "Work/Component/DeathParam/Default.game__component__DeathParam.gyml")
        self.assertEqual(build.ref_to_member(death["DeathProcedures"]), native_copy.NATIVE_DEATH_TABLE)
        # the romfs's own Player table (System/CombinationDataTableData), three of its rows
        table = {"CellList": {
            "LifeDepleted___Data": {"$type": "game__death__DeathReasonProceduresCell", "ColumnKey": "Data",
                                    "DeathProcedure": byml.UInt(1645062411), "IsDropItem": False,
                                    "IsIgnoreThisDeathReason": False, "RowKey": "LifeDepleted"},
            "SideCrushed___Data": {"$type": "game__death__DeathReasonProceduresCell", "ColumnKey": "Data",
                                   "DeathProcedure": byml.UInt(1645062411), "RowKey": "SideCrushed"},
            "AI___Data": {"$type": "game__death__DeathReasonProceduresCell", "ColumnKey": "Data",
                          "IsIgnoreThisDeathReason": True, "RowKey": "AI"}},
            "TableType": "Work/System/CombinationDataTable/game__death__DeathReasonProcedures.pp__CombinationDataTable.gyml"}
        out = native_copy.native_death_table(table)
        self.assertEqual(out["TableType"], table["TableType"])
        self.assertEqual(set(out["CellList"]), set(table["CellList"]))
        for key, cell in out["CellList"].items():
            self.assertTrue(cell["IsIgnoreThisDeathReason"], key)
            self.assertNotIn("DeathProcedure", cell)
            self.assertEqual(cell["RowKey"], table["CellList"][key]["RowKey"])
        self.assertFalse(out["CellList"]["LifeDepleted___Data"]["IsDropItem"])

    def test_other_death_table_fails(self):
        m = fake_members()
        m[DEATH] = byml.dumps({"DeathProcedures": "Work/System/CombinationDataTableData/Default_game__death__"
                                                  "DeathReasonProcedures.pp__CombinationDataTableData.gyml"})
        with self.assertRaises(native_copy.NativeCopyError):
            native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param)

    def test_game_files_unchanged(self):
        m, files, _, _ = make()
        for path in (FOR_AREA, TGT, RECEIPT, CS, PHYS, LIFE_P, MATTER, CLIMB, WEIGHT, DAMAGE, DEATH):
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
        self.assertFalse(hasattr(native_copy, "EMITTER_DROP"))  # one source: build.EMITTER_DROP
        self.assertEqual(doc["Components"]["AffiliationRef"], "?" + AFF)  # the player's, as the puppet's

    def test_missing_piece_fails(self):
        m = fake_members()
        del m[LIFE]
        with self.assertRaises(native_copy.NativeCopyError):
            native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param)

    def test_grown_files_get_room(self):
        # rc17 (crash-age-0130): an own file longer than the game's one it is made from (the ControllerSet with
        # the copy's longer sensor and body paths) gets room above the game's entry, the way add_native_copies
        # sizes it; on the game's entry alone the first adult copy crashed GeneralFormatAsync_.
        from puppet_pack import rstb
        m, files, _, _ = make()
        name = native_copy.native_name("Adult")
        table = rstb.Rstb(by_name={p: 5000 + 2 * len(d) for p, d in m.items()})
        grown = 0
        for path, data in files.items():
            if not path.split("/")[-1].startswith(name + "_"):
                continue
            game = path.replace(name + "_", "", 1)
            chain = build.chain_paths(m, game)
            entry = native_copy._entry(table, m, chain, data, build.PACK_SIZE_MARGIN)
            held = sum(len(m[p]) for p in chain if p in m)
            base = sum(table.get(p) or 0 for p in chain)
            if len(data) > held:
                grown += 1
                self.assertEqual(entry, base + 2 * (len(data) - held) + build.PACK_SIZE_MARGIN, path)
            else:
                self.assertEqual(entry, max(base, len(data) + build.PACK_SIZE_MARGIN), path)
        self.assertGreater(grown, 0)  # the fake pack's ControllerSet grows, as the real one does
        # The loose death table (no pack members): its game entry, or its bytes and the margin.
        self.assertEqual(native_copy._entry(rstb.Rstb(by_name={"a": 9000}), None, ["a"], b"x" * 10, 0x1000), 9000)

    def test_info_row(self):
        row = native_copy.native_info_row({"__RowId": "Player_Adult", "ActorName": "x", "InstanceHeapSize": 5}, "Adult")
        self.assertEqual(row, {"__RowId": "CoopNative_Adult", "InstanceHeapSize": 5})
        # R1: a pack made with the Character Select mod names the copy's own Link project in the row too.
        row = native_copy.native_info_row({"__RowId": "Player_Adult", "ModelProjectName": "Player_Adult"}, "Adult",
                                          project="CoopLink_Adult")
        self.assertEqual(row, {"__RowId": "CoopNative_Adult", "ModelProjectName": "CoopLink_Adult"})

    def _add(self, projects, characters=None, members=None, made_names=("CoopNative_Adult",)):
        # add_native_copies over a made-up romfs (one age, no compression): its pack, rows and size table.
        import tempfile

        class Dicts:
            def decompress(self, data):
                return data

            def compress(self, data, _name=None):
                return data

        class Table:
            def __init__(self):
                self.rows = {}

            def get(self, path):
                return self.rows.get(path)

            def add_new(self, path, size):
                self.rows[path] = size
        romfs = tempfile.mkdtemp()
        out = tempfile.mkdtemp()
        os.makedirs(os.path.join(romfs, "Pack", "Actor"))
        with open(os.path.join(romfs, "Pack", "Actor", "Player_Adult.pack.zs"), "wb") as f:
            f.write(build.sarc.write(members or fake_members()))
        death = os.path.join(romfs, *native_copy.PLAYER_DEATH_TABLE.split("/"))
        os.makedirs(os.path.dirname(death))
        with open(death, "wb") as f:
            f.write(byml.dumps({"CellList": {"AI___Data": {"RowKey": "AI"}}, "TableType": "x"}))
        new_ai, new_gai, table = [], [], Table()
        made = native_copy.add_native_copies(
            romfs, out, Dicts(), table, {"Player_Adult": {"__RowId": "Player_Adult", "ModelProjectName": "Player_Adult"}},
            new_ai, new_gai, log=lambda *_: None, projects=projects, characters=characters)
        self.assertEqual([c["actor"] for c in made], list(made_names))
        self.assertEqual([r["__RowId"] for r in new_ai], list(made_names))
        self.assertEqual([r["__RowId"] for r in new_gai], list(made_names))
        name = made_names[-1]
        with open(os.path.join(out, "Pack", "Actor", f"{name}.pack.zs"), "rb") as f:
            files = build.sarc.read(f.read())
        doc = byml.loads(files[build.actor_param_path(name)])
        return files, doc, new_ai[-1], table

    def test_link_project_r1(self):
        # R1 (g4-charsel-native): the Character Select hook gives the project Player_<Age> the VIEWER's pick, so in a
        # pack made with the mod the copy names the game's Link model under its own project.
        files, doc, row, table = self._add({"Adult": "CoopLink_Adult"})
        info = load(files, doc["Components"]["ModelInfoRef"])
        self.assertEqual(info, {"FmdbName": "Player_Adult", "ModelProjectName": "CoopLink_Adult"})
        self.assertEqual(row["ModelProjectName"], "CoopLink_Adult")
        self.assertIsNotNone(table.get(build.ref_to_member(doc["Components"]["ModelInfoRef"])))

    def test_no_mod_keeps_the_players_project(self):
        files, doc, row, _ = self._add(None)
        self.assertEqual(doc["Components"]["ModelInfoRef"], "?" + MODEL)
        self.assertEqual(row["ModelProjectName"], "Player_Adult")

    # G4 (g4-charsel-step2): a Character Select character's real Player, CoopNative_<Age>_C<nnn>.
    def test_character_name(self):
        self.assertEqual(native_copy.native_name("Adult", 5), "CoopNative_Adult_C005")
        self.assertEqual(native_copy.native_name("Child", 120), "CoopNative_Child_C120")

    def _character_members(self):
        m = fake_members()
        base = byml.loads(m[BASE])
        base["Components"]["AnimationRef"] = "?" + ANIM
        m[BASE] = byml.dumps(base)
        m[ANIM] = byml.dumps({"AnimationResources": [{"ModelProjectName": "Player_Adult_04_Animation"}]})
        cs = byml.loads(m[CS])
        cs["Cloth"] = "Work/Phive/Cloth/Player.phcl"
        cs["ClothList"] = [{"Name": "Hat", "Path": "Work/Phive/Cloth/Player_Adult.phcl"}, "x"]
        m[CS] = byml.dumps(cs)
        return m

    def test_character_copy(self):
        # Its model project (the mod's model, never redirected), its own AnimationParam, its cloth, its heaps; the
        # Link copy is made first and keeps Link's.
        mine = byml.dumps({"AnimationResources": [{"ModelProjectName": "Player_Adult_04_Animation_C005"}]})
        chars = {"Adult": [{"file": 5, "project": "Player_Adult_C005", "params": {ANIM: mine},
                            "cloth_path": "Work/Phive/Cloth/Player_Adult_CAF.phcl",
                            "heaps": {"InstanceHeapSize": 9000000, "PreActorRenderInfoHeapSize": 3}}]}
        files, doc, row, table = self._add({"Adult": "CoopLink_Adult"}, chars, self._character_members(),
                                           ("CoopNative_Adult", "CoopNative_Adult_C005"))
        info = load(files, doc["Components"]["ModelInfoRef"])
        self.assertEqual(info, {"FmdbName": "Player_Adult", "ModelProjectName": "Player_Adult_C005"})
        self.assertEqual(row["ModelProjectName"], "Player_Adult_C005")
        self.assertEqual(row["InstanceHeapSize"], 9000000)
        self.assertEqual(row["PreActorRenderInfoHeapSize"], 3)
        self.assertEqual(files[ANIM], mine)
        phys = load(files, doc["Components"]["PhysicsRef"])
        cs = byml.loads(files[build.ref_to_member(phys["ControllerSetPath"])])
        self.assertEqual(cs["ClothList"], [{"Name": "Hat", "Path": "Work/Phive/Cloth/Player_Adult_CAF.phcl"}, "x"])
        # its own params are its own files, each with a size-table entry; the Link copy's are not touched
        own = [p for p in files if p.split("/")[-1].startswith("CoopNative_Adult_C005_")]
        self.assertTrue(own)
        for p in own:
            self.assertIsNotNone(table.get(p), p)
        self.assertFalse([p for p in files if p.split("/")[-1].startswith("CoopNative_Adult_Player")])

    def test_character_copy_keeps_the_heap_when_bigger(self):
        row = native_copy.native_info_row({"__RowId": "Player_Adult", "InstanceHeapSize": 50}, "Adult",
                                          project="Player_Adult_C001", file=1, heaps={"InstanceHeapSize": 7})
        self.assertEqual(row, {"__RowId": "CoopNative_Adult_C001", "InstanceHeapSize": 50,
                               "ModelProjectName": "Player_Adult_C001"})

    def test_character_without_a_cloth_list_is_left_out(self):
        # No ClothList path to put the character's cloth on: that character is left out (its puppet), Link's stays.
        chars = {"Adult": [{"file": 5, "project": "Player_Adult_C005", "params": {},
                            "cloth_path": "Work/Phive/Cloth/Player_Adult_CAF.phcl", "heaps": {}}]}
        self._add(None, chars)

    def test_character_cloth_left_as_links_without_a_cloth_file(self):
        m = self._character_members()
        files, doc, _ = native_copy.build_native_copy(m, "Adult", build.collect_members, build.flatten_actor_param,
                                                      file=7)[0:3]
        phys = load(files, doc["Components"]["PhysicsRef"])
        cs = byml.loads(files[build.ref_to_member(phys["ControllerSetPath"])])
        self.assertEqual(cs["ClothList"][0]["Path"], "Work/Phive/Cloth/Player_Adult.phcl")
        self.assertTrue(build.ref_to_member(phys["ControllerSetPath"]).split("/")[-1].startswith("CoopNative_Adult_C007_"))


if __name__ == "__main__":
    unittest.main()
