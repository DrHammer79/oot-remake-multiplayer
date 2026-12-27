"""Tests for hookshot/patches-v4 0109 (fix-system-region-exhausted-0152, row 2579): an ended guest thread's two blocks of the
system region go to the next new thread.

Checked on the patch's text: where hos_thread.c takes them and gives them back. host/hos_thread_blocks.h itself is compiled
over an array and run: 20000 threads, two at once, a second give-back, one never set up.

    python tools/hookshot/tests/test_thread_blocks_v4.py
"""
import os
import shutil
import subprocess
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCH = os.path.join(REPO, "hookshot", "patches-v4", "0109-coop-v4-thread-blocks.patch")

HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int SRWLOCK;
#define SRWLOCK_INIT 0
static int held;
static void AcquireSRWLockExclusive(SRWLOCK *l) { (void)l; held++; }
static void ReleaseSRWLockExclusive(SRWLOCK *l) { (void)l; held--; }
static unsigned char region[0x20000];
static uint64_t next_free = 0x1000;
#define GP(a) ((void *)(region + (a)))
#define HOS_WRITTEN(p, n) ((void)(p), (void)(n))
static uint64_t hos_sys_xalloc(uint64_t size, uint64_t align) {
    const uint64_t a = (next_free + align - 1) & ~(align - 1);
    next_free = a + size;
    return a;
}
#include "hos_thread_blocks.h"
#define NEED(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    uint64_t p[2] = {0}, t[2] = {0};
    for (int i = 0; i < 20000; i++) {
        hos_thread_blocks_take(&p[0], &t[0]);
        NEED(p[0] && t[0] && next_free <= 0x3000);
        for (int k = 0; k < 0x1000; k++) NEED(!region[p[0] + k]);
        for (int k = 0; k < 0x200; k++) NEED(!region[t[0] + k]);
        memset(GP(p[0]), 0xA5, 0x1000);
        memset(GP(t[0]), 0xA5, 0x200);
        hos_thread_blocks_give_back(&p[0], &t[0]);
        NEED(!p[0] && !t[0] && nthread_blocks == 1);
        hos_thread_blocks_give_back(&p[0], &t[0]);
        NEED(nthread_blocks == 1);
    }
    for (int i = 0; i < 2; i++) hos_thread_blocks_take(&p[i], &t[i]);
    NEED(p[0] != p[1] && t[0] != t[1] && !held);
    puts("ok");
    return 0;
}
'''


class ThreadBlocks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(PATCH, encoding="utf-8") as f:
            parts = f.read().split("\ndiff --git a/")
        cls.files = {p.split(" ", 1)[0]: p for p in parts[1:]}

    def test_taken_at_setup_given_back_at_destroy(self):
        part = self.files["host/hos_thread.c"]
        self.assertIn("+    hos_thread_blocks_take(&t->tls_block, &t->tlr);", part)
        self.assertIn("-    t->tls_block = hos_sys_xalloc(0x1000, 0x1000);", part)
        self.assertIn("-    t->tlr = hos_sys_xalloc(0x200, 0x200);", part)
        give = part.index("+    if (t != cur) hos_thread_blocks_give_back(&t->tls_block, &t->tlr);")
        self.assertLess(part.index("     hos_setjmp_forget(&t->ctx);"), give)
        self.assertLess(give, part.index("     free(t);"))

    def test_the_blocks_are_used_again(self):
        cc = next((c for c in ("cc", "gcc", "clang") if shutil.which(c)), None)
        if not cc:
            self.skipTest("no C compiler")
        header = "".join(line[1:] + "\n" for line in self.files["host/hos_thread_blocks.h"].split("\n")
                         if line.startswith("+") and not line.startswith("+++"))
        with tempfile.TemporaryDirectory() as d:
            for name, text in (("hos_thread_blocks.h", header), ("t.c", HARNESS)):
                with open(os.path.join(d, name), "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
            exe = os.path.join(d, "t.exe")
            built = subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-o", exe, os.path.join(d, "t.c")],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            ran = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            self.assertEqual((ran.returncode, ran.stdout.strip()), (0, "ok"))


if __name__ == "__main__":
    unittest.main()
