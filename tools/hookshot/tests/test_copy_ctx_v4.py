"""Tests for hookshot/patches-v4 0077-0079 (build-native-copies-default-0144-p2, design-native-copies-default-0144 P2):
v3 patches 0089 (copy context), 0092 + 0096 (copy feel, refused) and 0098 (item read) on Longshot v4.

Checked on the patches' text against the v3 patches they port: every v3 row (wrap id, main offset) is exactly one v4
wrap site on f_<0x80020000 + offset> under hos_coop_wrap_<id>, each id has its COOP_WRAPPER and its bit in
hos_coop_wrap_mask, each site has one owner line, each signature is three words near the function's head, the headers
are the module's own files, host/coop_world.c sends the ids to the filter before the module, and the filter takes the
module's answer for the feel ids only. The signatures' uniqueness on the game's main is tools/hookshot/
check_site_signatures.py (it needs a builder work dir); the module's side is tests/hookshot copy_ctx_test.cpp,
copy_feel_test.cpp and module_test.cpp.

    python tools/hookshot/tests/test_copy_ctx_v4.py
"""
import os
import re
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
V4 = os.path.join(REPO, "hookshot", "patches-v4")
V3 = os.path.join(REPO, "hookshot", "patches")
MAIN = 0x80020000
PORTS = (   # (v4 patch, v3 patches, wrap ids)
    ("0077-coop-v4-copy-context.patch", ("0089-coop-copy-context.patch",), (49, 50, 51, 52)),
    ("0078-coop-v4-copy-feel.patch", ("0092-coop-copy-feel-count.patch",), (53, 54, 55)),
    ("0079-coop-v4-item-read.patch", ("0098-coop-item-read.patch",), (59,)),
)


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def file_part(text, path):
    at = text.find("diff --git a/%s b/%s" % (path, path))
    if at < 0:
        return ""
    part = text[at:]
    end = part.find("\ndiff --git", 1)
    return part if end < 0 else part[:end]


def added(part):
    return "\n".join(line[1:] for line in part.split("\n") if line.startswith("+") and not line.startswith("+++"))


def new_file(text, path):
    return added(file_part(text, path)) + "\n"


def sites(text):
    """[{name, wrapper, signature_offset, signature, fn}] of the [[site]] blocks a patch adds to sites.toml."""
    out = []
    for block in added(file_part(text, "game/sites/sites.toml")).split("[[site]]")[1:]:
        s = {}
        for key in ("name", "wrapper", "signature", "at"):
            m = re.search(r'^%s = "([^"]*)"' % key, block, re.M)
            s[key] = m.group(1) if m else None
        m = re.search(r"^signature_offset = (0x[0-9a-f]+|\d+)", block, re.M)
        s["signature_offset"] = int(m.group(1), 0) if m else None
        m = re.search(r'^builds\.e0f3ccfa = \{ fn = "f_([0-9a-f]{8})" \}', block, re.M)
        s["fn"] = int(m.group(1), 16) if m else None
        out.append(s)
    return out


def v3_rows(text):
    """{(id, main offset)} of the v3 patch's nx2 ROWS (names resolved through its NAME = id lines)."""
    py = "\n".join(added(file_part(text, p)) for p in re.findall(r"^diff --git a/(nx2/\S+\.py) ", text, re.M))
    ids = {k: int(v) for k, v in re.findall(r"^(\w+) = (\d+)\b", py, re.M)}
    rows = set()
    for name, off in re.findall(r"^\s*\((\w+), (0x[0-9a-f]+), (?:\(|STRUCT_HEAD)", py, re.M):
        rows.add((int(name) if name.isdigit() else ids[name], int(off, 16)))
    return rows


class CopyCtxV4(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.v4 = {p: read(os.path.join(V4, p)) for p, _, _ in PORTS}
        cls.v3 = {p: read(os.path.join(V3, p)) for _, ps, _ in PORTS for p in ps}

    def test_every_v3_row_is_one_v4_wrap_site_on_the_same_function(self):
        for patch, olds, ids in PORTS:
            want = set().union(*(v3_rows(self.v3[p]) for p in olds))
            self.assertTrue(want, patch)
            got = set()
            for s in sites(self.v4[patch]):
                self.assertEqual(s["at"], "wrap", s["name"])
                m = re.fullmatch(r"hos_coop_wrap_(\d+)", s["wrapper"] or "")
                self.assertTrue(m, s["name"])
                got.add((int(m.group(1)), s["fn"] - MAIN))
            self.assertEqual(got, want, patch)
            self.assertEqual({i for i, _ in got}, set(ids), patch)

    def test_each_site_has_a_short_signature_near_the_head_and_one_owner(self):
        names = []
        for patch, _, _ in PORTS:
            owners = added(file_part(self.v4[patch], "builder/crates/sites/tests/site_owners.txt")).split("\n")
            for s in sites(self.v4[patch]):
                self.assertEqual(len(s["signature"].split()), 3, s["name"])
                self.assertTrue(all(re.fullmatch(r"[0-9a-f]{8}", w) for w in s["signature"].split()), s["name"])
                self.assertLess(s["signature_offset"], 0x50, s["name"])
                self.assertIn(s["name"] + "\tcore", owners)
                names.append(s["name"])
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(len(names), 18 + 3 + 1)

    def test_each_id_has_its_wrapper_and_its_mask_bit(self):
        for patch, _, ids in PORTS:
            bridge = added(file_part(self.v4[patch], "host/coop_bridge.c"))
            world = added(file_part(self.v4[patch], "host/coop_world.c"))
            for i in ids:
                self.assertIn("COOP_WRAPPER(%d)" % i, bridge)
            lo, hi = min(ids), max(ids)
            self.assertTrue("COOP_BITS(%d, %d)" % (lo, hi) in world or "(1ull << %d)" % lo in world, patch)

    def test_the_headers_are_the_module_s_own(self):
        src = os.path.join(REPO, "hookshot", "src")
        for patch, header in (("0077-coop-v4-copy-context.patch", "hos_coop_copy_ctx.h"),
                              ("0078-coop-v4-copy-feel.patch", "hos_coop_copy_feel.h"),
                              ("0079-coop-v4-item-read.patch", "hos_coop_item_read.h")):
            self.assertEqual(new_file(self.v4[patch], "host/" + header), read(os.path.join(src, header)), header)

    def test_the_ids_go_to_the_filter_before_the_module(self):
        world = "\n".join(added(file_part(self.v4[p], "host/coop_world.c")) for p, _, _ in PORTS)
        self.assertIn("if (id >= HOS_COOP_WRAP_COPY_UPDATE && id <= HOS_COOP_WRAP_SAVE_SET_W1) return "
                      "hos_coop_copy_ctx_wrap(id, phase, c);", world)
        self.assertIn("if (id >= HOS_COOP_WRAP_FEEL_FIRST && id <= HOS_COOP_WRAP_FEEL_LAST) return "
                      "hos_coop_copy_ctx_wrap(id, phase, c);", world)
        self.assertIn("if (id == HOS_COOP_WRAP_ITEM_READ && !hos_coop_item_read_open()) return 0;", world)

    def test_the_filter_is_v3_s_and_takes_an_answer_for_the_feel_ids_only(self):
        ctx = added(file_part(self.v4["0077-coop-v4-copy-context.patch"], "host/coop_native_guard.c"))
        self.assertIn("unsigned hos_coop_other_kind(uint64_t actor) {", ctx)
        self.assertIn("if (k) m->enter(k, c->x[0], c, c->x[31]);", ctx)
        self.assertIn("m->leave(c, c->x[31]);", ctx)
        feel = self.v4["0078-coop-v4-copy-feel.patch"]
        self.assertIn("+        if (id >= HOS_COOP_WRAP_FEEL_FIRST && id <= HOS_COOP_WRAP_FEEL_LAST) return r == 1;", feel)
        self.assertIn("-    if (phase == 0 && __atomic_load_n(&m->open, __ATOMIC_RELAXED)) m->write(id, c->x, c);", feel)
        item = new_file(self.v4["0079-coop-v4-item-read.patch"], "host/coop_item_read.c")
        self.assertIn("int hos_coop_item_read_open(void) {", item)

    def test_refuse_is_on_by_default_and_the_kit_says_so(self):
        module = read(os.path.join(REPO, "hookshot", "src", "coop_hookshot.cpp"))
        self.assertIn('const bool refuse = CoopCopyCtx::Switch(Env("LICHII_COOP_COPY_CTX_REFUSE").c_str());', module)
        self.assertNotIn('Env("LICHII_COOP_COPY_CTX_REFUSE") == "1"', module)
        ini = read(os.path.join(REPO, "tools", "release", "kit", "coop-options.ini"))
        self.assertIn("\nLICHII_COOP_COPY_CTX_REFUSE=1\n", ini)


if __name__ == "__main__":
    unittest.main()
