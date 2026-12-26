"""Tests for hookshot/patches-v4 0108 (fix-crash-aeb108-0152, row 2627): a crash at an illegal instruction logs the bytes there,
in memory and in the program's file, and the problem report keeps that line with its crash.

    python tools/hookshot/tests/test_crash_code_v4.py
"""
import os
import sys
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCH = os.path.join(REPO, "hookshot", "patches-v4", "0108-coop-v4-crash-code.patch")
KIT = os.path.join(REPO, "tools", "release", "kit")
sys.path.insert(0, os.path.join(KIT, "linux-longshot", "scripts"))
import problem_report as pr  # noqa: E402

WORDS = "0x90909090 0x90909090 0x90909090 0x90909090 | 0x0f0b9090 0x8d0449ff 0xc0c3660f 0x1f440000 0x10203040 0x00000000"
LINES = ["CRASH: host code: file the same; memory %s; cpu AMD Ryzen 9 9950X 16-Core Processor" % WORDS,
         "CRASH: host code: file %s; memory %s; cpu 13th Gen Intel(R) Core(TM) i9-13900K" % (WORDS, WORDS)]


class CrashCodeV4(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(PATCH, encoding="utf-8") as f:
            parts = f.read().split("\ndiff --git a/")
        cls.files = {p.split(" ", 1)[0]: p for p in parts[1:]}

    def test_windows_only_and_after_the_exception_line(self):
        glue = self.files["host/mkw_glue.c"]
        self.assertLess(glue.index("#ifdef _WIN32"), glue.index("+        if (hos_crash_code_line("))
        self.assertLess(glue.index("+        if (hos_crash_code_line("), glue.index("the host stack from the faulting frame"))
        self.assertIn("+    if (!abort_what) {", glue)   # (abort() has no faulting instruction)

    def test_other_crashes_only_when_the_bytes_differ(self):
        head = self.files["host/hos_crash_code.h"]
        self.assertIn("0xC000001Du", head)
        self.assertIn("if (!illegal && !differ) return 0;", head)
        for heap in ("malloc(", "fopen(", "printf(stderr"):
            self.assertNotIn(heap, head)

    def test_problem_report_keeps_the_line_whole(self):
        for text in LINES:
            line = "[hos BaseProcExecutor0] " + text
            self.assertLess(len(line), 1000)   # (hos_log's line)
            self.assertEqual(pr.line_kind(line), "problem")
            masked = pr.protect(line, pr.Mask(), "someone", "some-pc")
            self.assertEqual(masked, line)
            self.assertFalse(pr.has_address(masked))

    def test_the_line_belongs_to_the_crash_before_it(self):
        head = "[hos a] CRASH: exception 0xc000001d (read 0, guest 0xfffff00000000000) at longshot-game.exe+0xaeb108"
        trace = "[hos a] CRASH: host backtrace: longshot-game.exe+0xaeb108 longshot-game.exe+0xaeea1a"
        for text in LINES:
            group = [head, "[hos a] " + text, trace]
            self.assertEqual(pr.crash_groups(group), [group])
            self.assertEqual(pr.crash_key(group), pr.crash_key([head, trace]))
        with open(os.path.join(KIT, "scripts", "problem-report.ps1"), encoding="utf-8-sig") as f:
            self.assertIn("'" + pr.CRASH_PART.pattern + "'", f.read())   # (Windows' report has the same rule)


if __name__ == "__main__":
    unittest.main()
