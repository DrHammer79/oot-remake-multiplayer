"""Tests for the pack's parts and their store (parts.py, design-pack-parts-0144 phase 1). Synthetic data only.

    python tools/puppet_pack/tests/test_parts.py
"""
import ast
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from puppet_pack import build, hud, parts, sarc  # noqa: E402

try:
    import zstandard
except ImportError:  # pragma: no cover
    zstandard = None


def _insert_in(path, func, line):
    """Puts a line as the first statement of a top-level function of a file (a real code change)."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    node = next(n for n in ast.parse(text).body if isinstance(n, ast.FunctionDef) and n.name == func)
    first = node.body[0]
    lines = text.splitlines(keepends=True)
    lines.insert(first.lineno - 1, " " * first.col_offset + line + "\n")
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(lines))


class CodeKeyTest(unittest.TestCase):
    """A part's code key follows the names its make can reach: an edit elsewhere leaves it."""

    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="parts_key_")
        for n in os.listdir(parts.FOLDER):
            if n.endswith(".py"):
                shutil.copyfile(os.path.join(parts.FOLDER, n), os.path.join(self.dir, n))
        self.addCleanup(shutil.rmtree, self.dir, True)

    def keys(self):
        return {p.name: parts.code_key(p, self.dir) for p in parts.PARTS}

    def path(self, name):
        return os.path.join(self.dir, name)

    def test_same_code_same_keys(self):
        self.assertEqual(self.keys(), self.keys())
        self.assertEqual(self.keys(), {p.name: parts.code_key(p) for p in parts.PARTS})   # the copy is the package

    def test_comments_and_blank_lines_do_not_count(self):
        before = self.keys()
        with open(self.path("hud.py"), "a", encoding="utf-8") as f:
            f.write("\n\n# a comment\n\n")
        _insert_in(self.path("build.py"), "write_maps", "# a comment in the part's own function")
        self.assertEqual(self.keys(), before)

    def test_unrelated_function_leaves_both_keys(self):
        before = self.keys()
        _insert_in(self.path("build.py"), "write_tunics", "_edited = 1")
        _insert_in(self.path("build.py"), "build_pack", "_edited = 1")
        self.assertEqual(self.keys(), before)

    def test_hud_edit_changes_hud_only(self):
        before = self.keys()
        _insert_in(self.path("hud.py"), "compose_hearts", "_edited = 1")
        after = self.keys()
        self.assertNotEqual(after["hud"], before["hud"])
        self.assertEqual(after["maps"], before["maps"])

    def test_maps_edit_changes_maps_only(self):
        before = self.keys()
        _insert_in(self.path("dungeon_rooms.py"), "write_table", "_edited = 1")
        after = self.keys()
        self.assertNotEqual(after["maps"], before["maps"])
        self.assertEqual(after["hud"], before["hud"])

    def test_constant_reached_through_a_function(self):
        before = self.keys()
        with open(self.path("hud.py"), encoding="utf-8") as f:
            text = f.read()
        with open(self.path("hud.py"), "w", encoding="utf-8") as f:
            f.write(text.replace('EMPTY_ALPHA = 0.85', 'EMPTY_ALPHA = 0.8'))
        self.assertNotEqual(self.keys()["hud"], before["hud"])

    def test_codec_counts_whole(self):
        before = self.keys()
        with open(self.path("zs.py"), "a", encoding="utf-8") as f:
            f.write("\n\ndef _never_called():\n    return 1\n")
        after = self.keys()
        self.assertNotEqual(after["hud"], before["hud"])     # both read through zs
        self.assertNotEqual(after["maps"], before["maps"])

    def test_name_by_string_counts_every_reached_file(self):
        _insert_in(self.path("build.py"), "write_maps", "_g = globals()")
        before = self.keys()
        _insert_in(self.path("build.py"), "write_tunics", "_edited = 1")
        self.assertNotEqual(self.keys()["maps"], before["maps"])

    def test_hud_folder_name_is_in_the_hud_key(self):
        before = self.keys()
        with open(self.path("hud.py"), encoding="utf-8") as f:
            text = f.read()
        self.assertIn('HUD_DIR = "', text)
        with open(self.path("hud.py"), "w", encoding="utf-8") as f:
            f.write(text.replace('HUD_DIR = "', 'HUD_DIR = "x', 1))
        self.assertNotEqual(self.keys()["hud"], before["hud"])

    def test_import_inside_a_function_is_followed(self):
        with open(self.path("helper_x.py"), "w", encoding="utf-8") as f:
            f.write("def helped():\n    return 1\n")
        _insert_in(self.path("build.py"), "write_maps", "from . import helper_x as _hx; _hx.helped()")
        _insert_in(self.path("hud.py"), "compose_hearts", "from .helper_x import helped; helped()")
        before = self.keys()
        with open(self.path("helper_x.py"), "w", encoding="utf-8") as f:
            f.write("def helped():\n    return 2\n")
        after = self.keys()
        self.assertNotEqual(after["maps"], before["maps"])
        self.assertNotEqual(after["hud"], before["hud"])

    def test_part_key_takes_game_flags_and_reads(self):
        k = parts.part_key("hud", "g1", {"lang": "USen"})
        self.assertEqual(k, parts.part_key("hud", "g1", {"lang": "USen"}))
        self.assertNotEqual(k, parts.part_key("hud", "g2", {"lang": "USen"}))
        self.assertNotEqual(k, parts.part_key("hud", "g1", {"lang": "EUfr"}))
        self.assertNotEqual(k, parts.part_key("hud", "g1", {"lang": "USen"}, reads=("x",)))


class GameKeyTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="parts_game_")
        self.addCleanup(shutil.rmtree, self.dir, True)

    def test_folder(self):
        os.makedirs(os.path.join(self.dir, "a"))
        with open(os.path.join(self.dir, "a", "f.bin"), "wb") as f:
            f.write(b"1")
        k = parts.game_key(self.dir)
        self.assertEqual(k, parts.game_key(self.dir))
        with open(os.path.join(self.dir, "a", "f.bin"), "wb") as f:
            f.write(b"22")
        self.assertNotEqual(parts.game_key(self.dir), k)

    def test_nup(self):
        from puppet_pack import dumpcheck, nup
        tid = int(dumpcheck.TITLE_ID, 16)
        game = os.path.join(self.dir, "game.nup")
        nup.write_nup(game, [(tid | 0x800, 0x20000, nup.KIND_UPDATE, {"a/f.bin": (b"1", nup.CODEC_RAW)})])
        k = parts.game_key(game)
        self.assertEqual(k, parts.game_key(game))
        nup.write_nup(game, [(tid | 0x800, 0x20000, nup.KIND_UPDATE, {"a/f.bin": (b"2", nup.CODEC_RAW)})])
        self.assertNotEqual(parts.game_key(game), k)


class StoreTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="parts_store_")
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.store = parts.Store(os.path.join(self.dir, "store"), log=lambda *_: None)
        self.made = 0

    def make(self, text=b"hello"):
        def make(out, say):
            self.made += 1
            p = os.path.join(out, "coop_hud", "a.bin")
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.write(text)
            say(f"wrote {p}")
            return {"n": 1}
        return make

    def run_part(self, part="hud", game="g", mod=None, make=None, lines=None):
        mod = mod or os.path.join(self.dir, "mod")
        os.makedirs(mod, exist_ok=True)
        return parts.run(part, make or self.make(), mod, store=self.store, game=game,
                         log=(lines.append if lines is not None else (lambda *_: None)))

    def test_second_run_reuses(self):
        self.assertEqual(self.run_part(), {"n": 1})
        lines = []
        self.assertEqual(self.run_part(mod=os.path.join(self.dir, "mod2"), lines=lines), {"n": 1})
        self.assertEqual(self.made, 1)
        self.assertTrue(any(line.startswith("part hud: reused") for line in lines))
        # The replayed line names the pack's folder, not the temp folder it was made in.
        self.assertIn(os.path.join(self.dir, "mod2", "coop_hud", "a.bin"), lines[0])
        with open(os.path.join(self.dir, "mod2", "coop_hud", "a.bin"), "rb") as f:
            self.assertEqual(f.read(), b"hello")

    def test_link_part_links_and_copy_part_copies(self):
        self.run_part("hud")
        self.assertEqual(os.stat(os.path.join(self.dir, "mod", "coop_hud", "a.bin")).st_nlink, 2)
        self.run_part("maps", mod=os.path.join(self.dir, "mod2"))
        self.assertEqual(os.stat(os.path.join(self.dir, "mod2", "coop_hud", "a.bin")).st_nlink, 1)

    def test_copy_part_write_leaves_store(self):
        self.run_part("maps")
        with open(os.path.join(self.dir, "mod", "coop_hud", "a.bin"), "wb") as f:
            f.write(b"HELLO")
        self.run_part("maps", mod=os.path.join(self.dir, "mod2"))
        self.assertEqual(self.made, 1)
        with open(os.path.join(self.dir, "mod2", "coop_hud", "a.bin"), "rb") as f:
            self.assertEqual(f.read(), b"hello")

    def test_damaged_entry_is_made_again(self):
        self.run_part()
        key = parts.part_key("hud", "g")
        p = os.path.join(self.store._dir("hud", key), parts.FILES, "coop_hud", "a.bin")
        with open(p, "wb") as f:
            f.write(b"cut")
        self.assertEqual(parts.plan(self.store, {"hud": key}), {"hud": "make"})
        self.run_part(mod=os.path.join(self.dir, "mod2"))
        self.assertEqual(self.made, 2)
        self.assertEqual(parts.plan(self.store, {"hud": key}), {"hud": "reuse"})

    def test_keeps_two_newest(self):
        for g in ("g1", "g2", "g3"):
            self.run_part(game=g)
        left = [n for n in os.listdir(os.path.join(self.store.root, "hud"))]
        self.assertEqual(len(left), parts.KEEP)
        keys = {g: parts.part_key("hud", g) for g in ("g1", "g2", "g3")}
        self.assertEqual([parts.plan(self.store, {"hud": keys[g]})["hud"] for g in ("g1", "g2", "g3")],
                         ["make", "reuse", "reuse"])

    def test_not_finished_is_placed_not_kept(self):
        def half(out, say):
            with open(os.path.join(out, "half.txt"), "wb") as f:
                f.write(b"x")
            return None
        self.assertIsNone(self.run_part(make=half))
        self.assertTrue(os.path.isfile(os.path.join(self.dir, "mod", "half.txt")))
        self.assertEqual(os.listdir(os.path.join(self.store.root, "hud")), [])

    def test_failure_keeps_nothing(self):
        def boom(out, say):
            with open(os.path.join(out, "x"), "wb") as f:
                f.write(b"x")
            raise ValueError("boom")
        with self.assertRaises(ValueError):
            self.run_part(make=boom)
        self.assertEqual(os.listdir(os.path.join(self.store.root, "hud")), [])

    def test_no_store_writes_into_the_pack(self):
        mod = os.path.join(self.dir, "plain")
        os.makedirs(mod)
        self.assertEqual(parts.run("hud", self.make(), mod), {"n": 1})
        self.assertTrue(os.path.isfile(os.path.join(mod, "coop_hud", "a.bin")))
        self.assertFalse(os.path.exists(self.store.root))


def _files(root):
    out = {}
    for d, _dirs, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n)
            with open(p, "rb") as f:
                out[os.path.relpath(p, root).replace(os.sep, "/")] = f.read()
    return out


@unittest.skipIf(zstandard is None, "zstandard is not installed")
class PartsBuildTest(unittest.TestCase):
    """The whole tool on the made-up romfs of test_puppet_pack.FullBuildTest, with the HUD's files of test_hud: a make
    with a store gives the same pack as one without, and a second make reuses both parts."""

    def setUp(self):
        import test_hud
        import test_puppet_pack
        test_puppet_pack.FullBuildTest.setUp(self)
        self.addCleanup(shutil.rmtree, self.dir, True)
        for font in hud.FONTS.values():
            self.write(f"{hud.FONT_DIR}/{font}.Nin_Ounce_NVN2.bfotf.zs", test_hud.obfuscate_font(b"OTTO" + font.encode()))
        full = test_hud.swizzle(b"".join(test_hud.bc4(255, 255, [0] * 16) for _ in range(4)), 16, 2, 0)
        tex = [(n, 0x1D01, 8, 8, 0, full, (2, 2, 2, 2)) for n in hud.TEXTURES]
        self.write("UI/Layout2Archive/Common.Product.100.Nin_Ounce_NVN2.bntx.zs", test_hud.make_bntx(tex))
        self.write("Mals/USen.Product.110.sarc.zs", sarc.write({hud.LOCATIONS: test_hud.make_msbt({"FieldA": "Field A"})}))

    def write(self, rel, data):
        p = os.path.join(self.romfs, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as f:
            f.write(data)

    def make(self, name, *more):
        out = io.StringIO()
        mod = os.path.join(self.dir, name)
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = build.main(["--romfs", self.romfs, "--mod-dir", mod, "--any-version", *more])
        self.assertEqual(code, 0, out.getvalue()[-3000:])
        return mod, out.getvalue()

    def test_store_make_equals_plain_make_and_second_reuses(self):
        store = os.path.join(self.dir, "store")
        plain, _ = self.make("plain")
        first, said1 = self.make("first", "--parts-store", store)
        second, said2 = self.make("second", "--parts-store", store)
        self.assertIn("part maps: made", said1)
        self.assertIn("part hud: made", said1)
        self.assertIn("part maps: reused", said2)
        self.assertIn("part hud: reused", said2)
        self.assertNotIn("part maps: made", said2)
        self.assertIn("coop_rooms.txt:", said2)       # the part's own lines, said again
        files = _files(plain)
        self.assertIn("coop_hud/hud.json", files)     # the HUD really was made
        self.assertIn("coop_maps.txt", files)
        self.assertEqual(_files(first), files)
        self.assertEqual(_files(second), files)
        m = json.loads(files["coop_puppet.json"])
        self.assertIn("rooms", m)
        self.assertEqual(list(m)[-1], "tool_sha256")   # the manifest's order as before
        self.assertEqual(os.stat(os.path.join(second, "coop_hud", "hud.json")).st_nlink, 3)   # store + 2 packs
        self.assertEqual(os.stat(os.path.join(second, "coop_maps.txt")).st_nlink, 1)          # a copy part
        # The HUD's language is in the hud part's key only.
        _, said3 = self.make("third", "--parts-store", store, "--hud-lang", "EUen")
        self.assertIn("part maps: reused", said3)
        self.assertNotIn("part hud: reused", said3)


if __name__ == "__main__":
    unittest.main()
