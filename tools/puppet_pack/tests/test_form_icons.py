"""form_icons (row 342 P-ICONS) and the bfres reads it adds: synthetic data only (nothing from the game)."""
import math
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", ".."))

from puppet_pack import bfres, byml, form_icons, texture, tunic  # noqa: E402

try:
    import numpy  # noqa: F401
    HAVE_NUMPY = True
except ImportError:
    HAVE_NUMPY = False


def _str(s):
    return struct.pack("<H", len(s)) + s.encode() + b"\0"


def anim_file(bones):
    """A version-10 BFRES with one FSKA 'Pose' whose bone animations hold base values: bones [(name, flags, floats)]."""
    out = bytearray(0x100)
    out[0:8] = bfres.MAGIC
    struct.pack_into("<I", out, 8, 0x000A0000)
    arr = len(out)
    out += bytes(0x50)
    dic = len(out)
    out += struct.pack("<Ii", 0, 1) + bytes(8)
    struct.pack_into("<QQ", out, 0x58, arr, dic)
    banims = len(out)
    out += bytes(0x38 * len(bones))
    name_at = len(out)
    out += _str("Pose") + b"\0"
    out[arr:arr + 4] = b"FSKA"
    struct.pack_into("<Q", out, arr + 8, name_at)
    struct.pack_into("<Q", out, arr + 0x28, banims)
    struct.pack_into("<iiH", out, arr + 0x44, 0, 0, len(bones))
    for j, (name, flags, floats) in enumerate(bones):
        n = len(out)
        out += _str(name) + b"\0"
        base = len(out)
        out += struct.pack(f"<{len(floats)}f", *floats)
        b = banims + 0x38 * j
        struct.pack_into("<Q", out, b, n)
        struct.pack_into("<Q", out, b + 0x10, base)
        struct.pack_into("<I", out, b + 0x28, flags)
    return bytes(out)


def one_texture_bntx(name, room=8):
    """Just the parts _renamed touches: BNTX magic, _STR (16-byte header, count, the empty name, the texture's name,
    `room` spare bytes) then _DIC with one name."""
    head = b"BNTX" + bytes(12)
    strs = b"_STR" + bytes(12) + struct.pack("<I", 1) + b"\0\0\0\0" + _str(name)
    strs += bytes(room + (-len(strs) - room) % 8)
    dic = b"_DIC" + struct.pack("<i", 1) + struct.pack("<iHHQ", -1, 1, 0, 0) \
        + struct.pack("<IHHQ", tunic._dict_bit(name), 0, 1, 0)
    return head + strs + dic


class SkeletalAnims(unittest.TestCase):
    def test_base_values(self):
        data = anim_file([("Root", bfres.ANIM_BASE_SCALE | bfres.ANIM_BASE_ROTATE | bfres.ANIM_BASE_TRANSLATE,
                           (1, 1, 1, 0.5, 0, 0, 1, 0, 2, 0)),
                          ("Arm", bfres.ANIM_BASE_ROTATE, (0, 0.25, 0, 1))])
        a = bfres.skeletal_anims(data)["Pose"]
        self.assertEqual((a.frame_count, a.curve_count), (0, 0))
        self.assertEqual(a.bones["Root"][2], (0.0, 2.0, 0.0))
        self.assertEqual(a.bones["Arm"], (None, (0.0, 0.25, 0.0, 1.0), None))

    def test_not_a_model_file(self):
        with self.assertRaises(bfres.BfresError):
            bfres.skeletal_anims(b"BNTX" + bytes(0x100))


class CompendiumEntry(unittest.TestCase):
    def members(self, anims):
        d = "Enemy_Foo_Dictionary"
        mi = f"Component/ModelInfo/{d}.engine__component__ModelInfo.bgyml"
        base = "Component/ModelInfo/Enemy_Foo.engine__component__ModelInfo.bgyml"
        table = f"GameParameter/GameParameterTable/{d}.engine__actor__GameParameterTable.bgyml"
        param = f"GameParameter/EnemyDictionaryParam/{d}.game__enemy__EnemyDictionaryParam.bgyml"
        return {
            f"Actor/{d}.engine__actor__ActorParam.bgyml": byml.dumps(
                {"Components": {"ModelInfoRef": "?" + mi, "GameParameterTableRef": "?" + table}}),
            mi: byml.dumps({"$parent": "Work/" + base[:-len(".bgyml")] + ".gyml", "ModelVariationAnims": anims}),
            base: byml.dumps({"FmdbName": "Enemy_Foo", "ModelProjectName": "Enemy_Foo"}),
            table: byml.dumps({"Components": {"EnemyDictionaryParam": "?" + param}}),
            param: byml.dumps({"CameraResetLatOfs": 10.0, "CameraResetFrontLngOfs": 0.0,
                               "CharacterBoundingRadius": 2.0, "EventCameraAnimeName": "View05",
                               "CharacterBoundingSphereOfs": {"X": 0.5, "Y": 0.0, "Z": -0.5}}),
        }

    def test_follows_the_actor(self):
        e = form_icons.compendium_entry("Enemy_Foo", self.members(
            [{"Fmab": "Work/Model/Enemy/Enemy_Foo/output/Enemy_Foo_Color.fmab"},
             {"Fmab": "Work/Model/Enemy/EnemyDictionary/output/Enemy_Foo_EnemyDictionary.fskb"}]))
        self.assertEqual(e.model_path, "Model/Enemy_Foo.Enemy_Foo.bfres.zs")
        self.assertEqual(e.pose, "Enemy_Foo_EnemyDictionary")   # the .fskb, never the .fmab
        self.assertEqual((e.lat, e.lng, e.radius, e.camera_anim), (10.0, 0.0, 2.0, "View05"))

    def test_no_actor(self):
        with self.assertRaises(form_icons.IconError):
            form_icons.compendium_entry("Enemy_Bar", self.members([]))


class IconFile(unittest.TestCase):
    def test_swizzle_round_trip(self):
        width_bytes, rows = 96 * 16 // 4, 40
        lin = bytes((i * 7 + i // 13) & 0xFF for i in range(width_bytes * rows))
        size = 6 * 512 * 16   # 384 bytes = 6 GOBs wide, 40 rows in one 16-GOB-tall block
        sw = form_icons.swizzle(lin, width_bytes, rows, 4, size)
        self.assertEqual(texture.deswizzle(sw, width_bytes, rows, 4), lin)

    def test_renamed(self):
        data = one_texture_bntx("Land_Gerudo_HorsebackArcheryTarget_A_01")
        out = form_icons._renamed(data, "Land_Gerudo_HorsebackArcheryTarget_A_01", "CoopForm_Stalchild")
        self.assertEqual(len(out), len(data))
        self.assertIn(_str("CoopForm_Stalchild"), out)
        e = out.find(b"_DIC")
        self.assertEqual(struct.unpack_from("<I", out, e + 0x18)[0], tunic._dict_bit("CoopForm_Stalchild"))

    def test_name_too_long(self):
        data = one_texture_bntx("Short", room=0)
        with self.assertRaises(form_icons.IconError):
            form_icons._renamed(data, "Short", "CoopForm_A_Much_Longer_Name_Than_Fits")

    def test_icon_path(self):
        self.assertEqual(form_icons.icon_path("CoopForm_Stalchild"), "UI/Tex/Icon/CoopForm_Stalchild.bntx.zs")

    def test_no_tools_no_icons(self):
        said = []
        orig = form_icons.have_tools
        form_icons.have_tools = lambda: "astc_encoder"
        try:
            self.assertEqual(form_icons.make_icons([("Enemy_Foo", "CoopForm_Foo")], lambda p: None, said.append), {})
        finally:
            form_icons.have_tools = orig
        self.assertIn("names only", said[0])


@unittest.skipUnless(HAVE_NUMPY, "numpy")
class Posing(unittest.TestCase):
    def test_world_matrices_pose_over_rest(self):
        import numpy as np
        root = bfres.Bone("Root", -1, bfres.BONE_VISIBLE | bfres.ROTATION_EULER_XYZ, (1, 1, 1), (0, 0, 0, 1), (0, 1, 0))
        arm = bfres.Bone("Arm", 0, bfres.BONE_VISIBLE | bfres.ROTATION_EULER_XYZ, (1, 1, 1), (0, 0, 0, 1), (1, 0, 0))
        rest = form_icons.world_matrices([root, arm])
        self.assertTrue(np.allclose(rest[1][:3, 3], (1, 1, 0)))
        posed = form_icons.world_matrices([root, arm], {"Root": (None, (0, 0, math.pi / 2, 1), None)})
        self.assertTrue(np.allclose(posed[1][:3, 3], (0, 2, 0)))   # the arm turned 90 degrees about Z with its root

    def test_quaternion_and_euler_agree(self):
        import numpy as np
        a = form_icons._rotation((0, 0, math.pi / 2, 1), True)
        s = math.sin(math.pi / 4)
        b = form_icons._rotation((0, 0, s, s), False)
        self.assertTrue(np.allclose(a, b))

    def test_render_fits_and_is_clear_around(self):
        import numpy as np
        p = np.array([[-1.0, -1.0, 0.0], [1.0, -1.0, 0.0], [0.0, 1.0, 0.0]])
        n = np.tile([0.0, 0.0, 1.0], (3, 1))
        out = form_icons.render([(p, n, None, [(0, 1, 2)], None)], 0.0, 0.0, size=32)
        self.assertEqual(out.shape, (32, 32, 4))
        self.assertEqual(out[0, 0, 3], 0)        # the corner stays clear
        self.assertEqual(out[20, 16, 3], 255)    # the middle is drawn


if __name__ == "__main__":
    unittest.main()
