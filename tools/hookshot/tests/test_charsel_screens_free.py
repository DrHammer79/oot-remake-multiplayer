"""Tests for hookshot/patches 0087 (nx2/coop_charsel_screens_free.py): the guard that frees Character Select's closed
menu screens (CharacterMenu_00, CharacterCustomize_00) before the game makes another screen, so a screen made on demand
(the in-game Load's SystemLoadList_00, Save, Options, the map) finds StaticScreenHeap's room again (crash-0140-13: the
in-game Load made SystemLoadList_00 in a 10.7 KB block and wrote to guest 0x98).

The test takes the new file out of the patch and runs it alone (no Longshot source, no game): the install rules with a
made-up image and lifter, the checked words, the name hashes, and, where a C compiler is found, the guard's C in a
small harness with a fake screens table: his closed screens unloaded through the game's unload (w2 0), none while
either is up, another screen's make only, the registers put back and the replaced mov done.

    python tools/hookshot/tests/test_charsel_screens_free.py
"""
import os
import shutil
import subprocess
import tempfile
import types
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCHES = os.path.join(REPO, "hookshot", "patches")
FILE = "nx2/coop_charsel_screens_free.py"


def patch_text():
    name = next(n for n in sorted(os.listdir(PATCHES)) if n.startswith("0087-"))
    with open(os.path.join(PATCHES, name), encoding="utf-8") as f:
        return name, f.read()


def new_file(text, path):
    part = text[text.index("diff --git a/%s b/%s" % (path, path)):]
    end = part.find("\ndiff --git", 1)
    part = part if end < 0 else part[:end]
    body = part[part.index("\n@@ ") + 1:]
    lines = body.split("\n")[1:]
    return "\n".join(line[1:] for line in lines if line.startswith("+")) + "\n"


def load():
    name, text = patch_text()
    mod = types.ModuleType("coop_charsel_screens_free")
    exec(compile(new_file(text, FILE), name, "exec"), mod.__dict__)
    return mod


class Img:
    def __init__(self, words):
        self.words = dict(words)

    def word(self, pc):
        return self.words[pc]


class Lifter:
    def __init__(self):
        self.unless = {}


def image_of(g):
    return Img({g.MAIN + off: w for off, w in g.WORDS})


class InstallTest(unittest.TestCase):
    def setUp(self):
        self.g = load()

    def test_goes_in_after_the_prologue(self):
        lifter = Lifter()
        self.assertEqual(self.g.install(lifter, image_of(self.g), self.g.BUILD_ID), 1)
        self.assertEqual(list(lifter.unless), [self.g.MAIN + 0x9c1688])
        cond, text = lifter.unless[self.g.MAIN + 0x9c1688]
        self.assertEqual(cond, "(uint32_t)c->x[1] != 0x0b98b9e5u && (uint32_t)c->x[1] != 0xccdebfeau")
        self.assertIn("a64_icall(c, 0x80e64720ULL);", text)          # the game's own unload
        self.assertTrue(text.rstrip().endswith("c->x[19] = c->x[0]; }   /* mov x19, x0 (nx2/coop_charsel_screens_free.py) */"))

    def test_the_replaced_word_is_the_mov(self):
        self.assertIn((0x9c1688, 0xAA0003F3), self.g.WORDS)   # mov x19, x0
        self.assertIn((0x9c1698, 0x94CA0372), self.g.WORDS)   # bl lock: after the site

    def test_another_guard_there_is_kept(self):
        lifter = Lifter()
        lifter.unless[self.g.MAIN + self.g.SITE] = ("0", "/* other */")
        self.assertEqual(self.g.install(lifter, image_of(self.g), self.g.BUILD_ID), 0)
        self.assertEqual(lifter.unless[self.g.MAIN + self.g.SITE], ("0", "/* other */"))

    def test_other_build_left_out(self):
        lifter = Lifter()
        self.assertEqual(self.g.install(lifter, image_of(self.g), "0" * 40), 0)
        self.assertEqual(lifter.unless, {})

    def test_any_word_differing_leaves_it_out(self):
        for off, w in self.g.WORDS:
            img = image_of(self.g)
            img.words[self.g.MAIN + off] = w ^ 1
            lifter = Lifter()
            self.assertEqual(self.g.install(lifter, img, self.g.BUILD_ID), 0, hex(off))
            self.assertEqual(lifter.unless, {})

    def test_unreadable_word_leaves_it_out(self):
        img = image_of(self.g)
        del img.words[self.g.MAIN + self.g.SITE]
        self.assertEqual(self.g.install(Lifter(), img, self.g.BUILD_ID), 0)

    def test_hashes(self):
        h = self.g.murmur3_32
        self.assertEqual(h(b"LoadingFade_00"), 0x012EA343)   # (0079's, the game's)
        self.assertEqual(h(b"SystemWindow_00"), 0x6D47DEAB)  # (docs/game-ui.md)
        self.assertEqual([h(n.encode()) for n in self.g.SCREENS], list(self.g.SCREEN_HASHES))


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
static uint8_t mem[0x2000];
static uint64_t recomp_load8(Ctx *c, uint64_t a) { (void)c; return mem[a]; }
static uint64_t recomp_load32(Ctx *c, uint64_t a) { uint32_t v; (void)c; memcpy(&v, mem + a, 4); return v; }
static uint64_t recomp_load64(Ctx *c, uint64_t a) { uint64_t v; (void)c; memcpy(&v, mem + a, 8); return v; }
static void put64(uint64_t a, uint64_t v) { memcpy(mem + a, &v, 8); }
static void put32(uint64_t a, uint32_t v) { memcpy(mem + a, &v, 4); }
static int unloads, logs, bad;
static uint32_t unloaded[8];
void hos_log(const char *fmt, ...) { (void)fmt; logs++; }
#define MAKER 0x100
#define TABLE 0x200
#define ARRAY 0x300
#define LOOK 0x400
#define VT 0x480
#define LOOKUP_FN 0x9000
#define MENU 0x600
#define CUST 0x900
static void a64_icall(Ctx *c, uint64_t t) {
    uint32_t h = (uint32_t)c->x[1];
    for (int i = 3; i < 19; i++) c->x[i] = 0xdead;   /* a call may change any caller-saved register */
    if (t == LOOKUP_FN) {
        if (c->x[0] != LOOK) bad++;
        c->x[0] = h == 0x0b98b9e5u ? 1 : h == 0xccdebfeau ? 2 : h == 0x11111111u ? 3 : 0xffffffffu;
    } else if (t == 0x80e64720ULL) {
        if (c->x[0] != MAKER || c->x[2] != 0) bad++;
        unloaded[unloads++ & 7] = h;
        put64(ARRAY + 8 * (h == 0x0b98b9e5u ? 1 : 2), 0);
        c->x[0] = 0;
    } else bad++;
    c->x[1] = c->x[2] = 0xbeef;
    c->x[30] = 0xdead;
}
static void run(Ctx *c) {
    if (%s) { %s } else { c->x[19] = c->x[0]; }
}
static void world(int menu, int menu_state, int menu_pending, int cust, int cust_state) {
    memset(mem, 0, sizeof mem);
    put64(MAKER + 8, TABLE); put32(TABLE + 8, 4); put64(TABLE + 0x10, ARRAY); put64(TABLE + 0x48, LOOK);
    put64(LOOK, VT); put64(VT + 0x50, LOOKUP_FN);
    put64(ARRAY + 8, menu ? MENU : 0); put64(ARRAY + 16, cust ? CUST : 0); put64(ARRAY + 24, 0x700);
    mem[MENU + 0x1a6] = (uint8_t)menu_state; mem[MENU + 0x1a5] = (uint8_t)(int8_t)menu_pending;
    mem[CUST + 0x1a6] = (uint8_t)cust_state;
    unloads = 0;
}
static int make(uint32_t hash) {   /* the registers back as given, x19 = the maker: 1 */
    Ctx c; memset(&c, 0, sizeof c);
    for (int i = 0; i < 19; i++) c.x[i] = 0x5000 + i;
    c.x[0] = MAKER; c.x[1] = hash; c.x[2] = 0; c.x[30] = 0x809e16a0ULL; c.x[31] = 0x7000;
    run(&c);
    int ok = c.x[0] == MAKER && c.x[1] == hash && c.x[2] == 0 && c.x[30] == 0x809e16a0ULL && c.x[19] == MAKER
             && c.x[31] == 0x7000;
    for (int i = 3; i < 19; i++) ok = ok && c.x[i] == 0x5000ULL + (uint64_t)i;
    return ok;
}
int main(void) {
    int r[16], n = 0;
    world(1, 0, 0, 0, 0); r[n++] = make(0x6d47deabu); r[n++] = unloads; r[n++] = unloaded[0] == 0x0b98b9e5u;
    world(1, 0, 0, 1, 0); r[n++] = make(0x6d47deabu); r[n++] = unloads;                 /* both closed: both */
    world(1, 2, 0, 0, 0); make(0x6d47deabu); r[n++] = unloads;                         /* menu opened: none */
    world(1, 0, 1, 0, 0); make(0x6d47deabu); r[n++] = unloads;                         /* menu pending open: none */
    world(1, 0, 0, 1, 3); make(0x6d47deabu); r[n++] = unloads;                         /* customize closing: none */
    world(1, 0, 0, 0, 0); make(0x0b98b9e5u); r[n++] = unloads;                         /* his own make: none */
    world(0, 0, 0, 0, 0); r[n++] = make(0x11111111u); r[n++] = unloads;               /* none made: none */
    for (int i = 0; i < n; i++) printf("%%d ", r[i]);
    printf("%%d %%d\n", logs, bad);
    return 0;
}
"""


def compiler():
    for cc in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if cc and shutil.which(cc):
            return shutil.which(cc)
    return None


@unittest.skipUnless(compiler(), "no C compiler")
class GuardCTest(unittest.TestCase):
    def test_frees_his_closed_screens_only(self):
        g = load()
        lifter = Lifter()
        g.install(lifter, image_of(g), g.BUILD_ID)
        cond, text = lifter.unless[g.MAIN + g.SITE]
        d = tempfile.mkdtemp(prefix="charsel_free_")
        try:
            src = os.path.join(d, "t.c")
            exe = os.path.join(d, "t.exe" if os.name == "nt" else "t")
            with open(src, "w", encoding="utf-8") as f:
                f.write(HARNESS % (cond, text))
            subprocess.run([compiler(), "-std=c11", "-Wall", "-Wextra", "-Werror", "-o", exe, src], check=True)
            out = subprocess.run([exe], check=True, capture_output=True, text=True).stdout.split()
        finally:
            shutil.rmtree(d, ignore_errors=True)
        # menu closed -> unloaded (registers back); both closed -> both; opened, pending, closing, his own make, none
        # made -> nothing; 3 screens freed -> 1 log line (the first); no wrong call
        self.assertEqual(out, ["1", "1", "1", "1", "2", "0", "0", "0", "0", "1", "0", "1", "0"])


if __name__ == "__main__":
    unittest.main()
