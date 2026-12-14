"""Tests for rogue_ui.py: Trial of Courage's pick screen CoopRoguePick_00 (design-rogue-levelup P0), the item choice's
layout with 3 slots and 2 lines on the banner's class, a row with no LifetimeGroup."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))

from puppet_pack import byml, coop_menu as cm, form_swap_ui as fs, msbt, rogue_ui as ru, sarc, ui_pack  # noqa: E402
from test_ui_pack import make_msbt  # noqa: E402
from test_pause_menu import _Plain, _Table  # noqa: E402
from test_form_swap_ui import HOLDER, LANGS, build, files, hidden, rows  # noqa: E402

LINE = [("RootPane", -1, 0, 0, 0, 0), ("T_Text_00", 0, 0, 0, 1000, 76), ("T_Text_01", 0, 0, 0, 1000, 76)]


def line(change=None):
    return build(LINE, {}, ru.LINE, change)


def layouts(screen_change=None, line_change=None):
    return files(screen_change) + (line(line_change),)


class LayoutTest(unittest.TestCase):
    def test_places(self):
        screen, slide, slot, _, ln = layouts()
        self.assertEqual(ru.slot_places(screen, slide, slot), [(-440.0, 66.0), (0.0, 66.0), (440.0, 66.0)])
        # the heading in the hidden Sort guide's place; the timer between the name (-436) and the Select guide (-562)
        self.assertEqual(ru.line_places(screen, slide, ln), [(0.0, 474.0), (0.0, -499.0)])

    def test_layout(self):
        d = ru.make_layout(*layouts())
        self.assertEqual(cm.layout_name(d), ru.SCREEN)
        panes, _ = ui_pack.read_layout(d)
        names = [p.name for p in panes]
        before = [p.name for p in ui_pack.read_layout(files()[0])[0]]
        self.assertEqual(names[:len(before)], before)   # (nothing moved)
        slots = [ru.SLOT_NAME % i for i in range(ru.SLOTS)]
        lines = [ru.LINE_NAME % i for i in range(2)]
        self.assertEqual(names[len(before):], slots + lines)
        parts = dict(ui_pack.part_layouts(d))
        self.assertEqual(parts[slots[0]], fs.SLOT)
        self.assertEqual(parts[lines[0]], ru.LINE)
        for i, n in enumerate(slots):
            self.assertEqual(fs.origin(d, n), ((i - 1) * 440.0, 66.0))
            self.assertEqual(fs.pane(d, n)[2:], (380.0, 492.0))
            self.assertFalse(hidden(d, n), n)
        self.assertEqual(fs.origin(d, lines[0]), (0.0, 474.0))
        self.assertEqual(fs.origin(d, lines[1]), (0.0, -499.0))
        self.assertEqual(fs.pane(d, lines[1])[2:], (1000.0, 76.0))
        for n in fs.HIDE:
            self.assertTrue(hidden(d, n), n)
        for n in ("Pa_SlideListB_00", "A_Guide_01", "Pa_Guide_00", "Pa_Guide_02"):
            self.assertFalse(hidden(d, n), n)

    def test_refused(self):
        with self.assertRaises(ru.RogueUiError):   # (another layout)
            ru.make_layout(cm.rename(files()[0], "SimpleInfo_00"), *layouts()[1:])
        with self.assertRaises(ru.RogueUiError):   # (a line taller than the gap under the name)
            ru.make_layout(*layouts(line_change={"T_Text_00": (0, 0, 1000, 130)}))
        with self.assertRaises(ru.RogueUiError):   # (the Select guide right under the name)
            ru.make_layout(*layouts(screen_change={"A_Guide_01": (0, -460, 1372, 80)}))
        screen, slide, slot, _, ln = layouts()
        with self.assertRaises(ru.RogueUiError):   # (no stored slot to take the size from)
            ru.make_layout(screen, slide, slot, build(HOLDER, {}, fs.SLOT_HOLDER), ln)
        with self.assertRaises(ru.RogueUiError):   # (a line layout without its text)
            ru.make_layout(screen, slide, slot, files()[3], build(LINE[:1], {}, ru.LINE))


class TablesTest(unittest.TestCase):
    def test_row_keys(self):
        out = ru.add_row(rows())
        ours = next(r for r in out if r["Name"] == ru.SCREEN)
        self.assertEqual(ours, {"ArchiveCategory": ["Common"], "BodyLayoutFile": ru.SCREEN, "Class": fs.CLASS,
                                "Name": ru.SCREEN, "SortKey": 6698, "DrawUnitId": 1})
        for k in ru.NEVER_KEYS:
            self.assertNotIn(k, ours)   # (no LifetimeGroup: the game never makes it; the module does, per pick)
        self.assertEqual([r["Name"] for r in out], sorted(r["Name"] for r in out))
        self.assertEqual(len(ru.add_row(out)), len(out))   # (once)

    def test_with_form_swap(self):
        out = ru.add_row(fs.add_row(rows()))
        keys = {r["Name"]: r["SortKey"] for r in out}
        self.assertEqual((keys[fs.BACKDROP_ROW], keys[ru.SCREEN], keys[fs.SCREEN], keys[fs.SOURCE_ROW]),
                         (6500, 6698, 6699, 6700))

    def test_row_refused(self):
        for gone in (fs.SOURCE_ROW, fs.BANNER, fs.BACKDROP_ROW):
            with self.assertRaises(ru.RogueUiError):
                ru.add_row([r for r in rows() if r["Name"] != gone])
        tight = rows()
        tight[1]["SortKey"] = 6698
        with self.assertRaises(ru.RogueUiError):
            ru.add_row(tight)

    def test_category(self):
        cat = ru.add_category({"Common": ["ActionGuide_00", fs.SCREEN, fs.SOURCE, "Title_00"]})
        self.assertEqual(cat["Common"], ["ActionGuide_00", fs.SCREEN, ru.SCREEN, fs.SOURCE, "Title_00"])
        with self.assertRaises(ru.RogueUiError):
            ru.add_category({"Common": ["Title_00"]})


class BuildTest(unittest.TestCase):
    """The boot proof the layout-insert rule asks for, on files shaped as the game's: the built Common archive passes
    ui_pack.check_own_parts and every file it had (ShortCut_01, PlayerStatus_00, every strip layout) is byte for byte
    what it was: we add files, edit none."""

    def romfs(self, root, lays):
        screen, slide, slot, holder, ln = lays
        self.common = [(fs.SOURCE + ".buil", screen), (fs.LIST + ".buil", slide), (fs.SLOT + ".buil", slot),
                       (fs.SLOT_HOLDER + ".buil", holder), (ru.LINE + ".buil", ln)]
        files_ = {
            fs.COMMON_ARCHIVE: sarc.write(self.common * 4, data_align=16),
            fs.CATEGORY: byml.dumps({"Common": ["ActionGuide_00", fs.SOURCE, "SimpleInfo_00"]}),
            fs.SCREENS: byml.dumps(rows()),
        }
        for lang in LANGS:
            files_["Mals/%s.Product.110.sarc.zs" % lang] = sarc.write(
                {fs.MSG % fs.SOURCE: make_msbt([(fs.SELECT_ICON, "")]), "Other.msbt": b"x"})
        for rel, data in files_.items():
            path = os.path.join(root, *rel.split("/"))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)

    def run_build(self, lays, with_form_swap=False):
        logs = []
        with tempfile.TemporaryDirectory() as root:
            self.romfs(root, lays)
            table = _Table({fs.COMMON_ARCHIVE[:-3]: 200000, fs.CATEGORY[:-3]: 900, fs.SCREENS[:-3]: 900})
            for lang in LANGS:
                table.set("Mals/%s.Product.110.sarc" % lang, 2000)
            written = {}
            put = lambda out, rel, data: written.__setitem__(rel, data)   # noqa: E731
            run = ui_pack.PackRun(root, table)
            try:
                if with_form_swap:
                    fs.build(root, "out", _Plain(), table, put, lambda d, raw, data: data, log=logs.append, run=run)
                ru.build(root, "out", _Plain(), table, put, lambda d, raw, data: data, log=logs.append, run=run)
            except (ru.RogueUiError, ui_pack.UiPackError) as e:
                return written, e, logs
            return written, None, logs

    def test_build_adds_and_edits_nothing(self):
        written, err, logs = self.run_build(layouts())
        self.assertIsNone(err)
        entries = sarc.read_entries(written[fs.COMMON_ARCHIVE])
        ours = [d for n, d in entries if n == ru.SCREEN + ".buil"]
        self.assertEqual(len(ours), fs.COPIES)
        self.assertEqual(cm.layout_name(ours[0]), ru.SCREEN)
        ui_pack.check_own_parts(self.common, entries, fs.COMMON_ARCHIVE)
        before = {}
        for n, d in self.common:
            before.setdefault(n, d)
        for n, d in entries:
            if n != ru.SCREEN + ".buil":
                self.assertEqual(d, before[n], n)   # (byte for byte)
        self.assertEqual(len(entries), len(self.common) * 4 + fs.COPIES)
        self.assertIn(ru.SCREEN, byml.loads(written[fs.CATEGORY])["Common"])
        row = next(r for r in byml.loads(written[fs.SCREENS]) if r["Name"] == ru.SCREEN)
        self.assertNotIn("LifetimeGroup", row)
        for lang in LANGS:
            msgs = dict(sarc.read_entries(written["Mals/%s.Product.110.sarc.zs" % lang]))
            self.assertEqual(msbt.read(msgs[fs.MSG % ru.SCREEN]).text(fs.SELECT_ICON), [fs.A_LETTER])
        self.assertIn("Common archive", logs[-1])   # (its plain size before and after, for the report)

    def test_after_form_swap_in_one_run(self):
        written, err, _ = self.run_build(layouts(), with_form_swap=True)
        self.assertIsNone(err)
        names = [n for n, _ in sarc.read_entries(written[fs.COMMON_ARCHIVE])]
        self.assertEqual(names.count(fs.SCREEN + ".buil"), fs.COPIES)
        self.assertEqual(names.count(ru.SCREEN + ".buil"), fs.COPIES)
        got = {r["Name"] for r in byml.loads(written[fs.SCREENS])}
        self.assertTrue({fs.SCREEN, ru.SCREEN} <= got)

    def test_all_or_nothing(self):
        screen, slide, slot, holder, _ = layouts()
        written, err, _ = self.run_build((screen, slide, slot, holder, build(LINE[:1], {}, ru.LINE)))
        self.assertIsInstance(err, ru.RogueUiError)
        self.assertEqual(written, {})


@unittest.skipUnless(os.environ.get("COOP_GAME_ROMFS"), "COOP_GAME_ROMFS not set (the game's own romfs folder)")
class GameFilesTest(unittest.TestCase):
    """On the game's own files (read only): the screen is made, its places, and Common's size before/after."""

    def test_game_files(self):
        from puppet_pack import zs
        romfs = os.environ["COOP_GAME_ROMFS"]
        dicts = zs.Dicts.from_romfs(romfs)
        files_, _, (before, after) = ru.make(ui_pack.PackRun(romfs, None), dicts, lambda d, raw, data: data)
        entries = sarc.read_entries(files_[fs.COMMON_ARCHIVE])
        d = next(x for n, x in entries if n == ru.SCREEN + ".buil")
        print("\nCoopRoguePick_00: Common archive %d -> %d bytes plain (+%d); slots %s; lines %s" % (
            before, after, after - before, [fs.origin(d, ru.SLOT_NAME % i) for i in range(ru.SLOTS)],
            [fs.origin(d, ru.LINE_NAME % i) for i in range(2)]))
        with open(os.path.join(romfs, *fs.COMMON_ARCHIVE.split("/")), "rb") as f:
            old = dict(sarc.read_entries(dicts.decompress(f.read())))
        for n, x in entries:
            if n != ru.SCREEN + ".buil":
                self.assertEqual(x, old[n], n)


if __name__ == "__main__":
    unittest.main()
