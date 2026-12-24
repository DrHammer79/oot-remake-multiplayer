"""Tests for banner_wide.py: the banner's strip stored wide."""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))

from puppet_pack import banner_wide as bw, coop_menu as cm, sarc, ui_pack  # noqa: E402
from test_ui_pack import make_layout  # noqa: E402

TREE = [("RootPane", -1), ("C_Capture_00", 0), ("T_Text_00", 1), ("N_Pos_00", 0), ("N_In_00", 3), ("W_Bg_00", 4),
        ("P_Capture_00", 4)]
SIZES = {"C_Capture_00": 1700.0, "T_Text_00": 2100.0, "W_Bg_00": 1880.0, "P_Capture_00": 1700.0}


def banner(sizes=SIZES, tree=TREE):
    out = bytearray(cm.rename(make_layout(tree, {}), bw.LAYOUT))
    for p in ui_pack.read_layout(bytes(out))[0]:
        if p.name in sizes:
            struct.pack_into("<f", out, p.record + bw.SIZE_AT, sizes[p.name])
    return bytes(out)


class _Reader:
    def __init__(self, data):
        self.data = data

    def read(self, rel):
        assert rel == bw.COMMON_ARCHIVE
        return self.data


class _Dicts:
    def decompress(self, raw):
        return raw


class BannerWideTest(unittest.TestCase):
    def test_only_the_two_widths(self):
        d = banner()
        out = bw.widen(d)
        self.assertEqual({n: bw.width(out, n) for n in SIZES},
                         dict(SIZES, C_Capture_00=bw.WIDTH, P_Capture_00=bw.WIDTH))
        self.assertEqual(len(out), len(d))
        self.assertLessEqual(sum(a != b for a, b in zip(d, out)), 8)
        # The module's wide line fits between the mask's faded ends, on the 3840 picture.
        self.assertGreaterEqual(bw.WIDTH * (1 - 2 * bw.FADE), bw.TEXT_WIDTH)
        self.assertLess(bw.WIDTH, 3840)

    def test_refused(self):
        for d in (banner(dict(SIZES, P_Capture_00=1600.0)), banner(tree=TREE[:-1]), cm.rename(banner(), "Other_00")):
            with self.assertRaises(bw.BannerWideError):
                bw.widen(d)

    def test_every_copy_in_the_archive(self):
        name = bw.LAYOUT + ".buil"
        plain = sarc.write([("Other_00.buil", b"x" * 16)] + [(name, banner())] * 4, data_align=16)
        files, growth = bw.make(_Reader(plain), _Dicts(), lambda dicts, raw, made: made)
        entries = sarc.read_entries(files[bw.COMMON_ARCHIVE])
        self.assertEqual([bw.width(d, "C_Capture_00") for n, d in entries if n == name], [bw.WIDTH] * 4)
        self.assertEqual([d for n, d in entries if n != name], [b"x" * 16])
        self.assertEqual(growth[0][1], growth[0][2])


if __name__ == "__main__":
    unittest.main()
