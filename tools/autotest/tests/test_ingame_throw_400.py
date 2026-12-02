"""Selftests of ingame/test_carry_throw_400.py (row 400) against the fake games (ingame/fakes/carry_throw_400.py), run by
test_ingame.py's load_tests: a working throw ends NO-REF (a look test with no stored shots), rc6's bug (the thrown
Link not moved) and a copy stuck in 'Slide' each FAIL with the reason in the result."""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_ingame as T   # noqa: E402

A2B = "test_throw_a_to_b_400"


class Throw400(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def run_fake(self, name, bug=None):
        out = os.path.join(self.tmp, name)
        env = {"BT_FAKE_REFS": os.path.join(self.tmp, "no-refs"), "BT_FAKE_THROW400_BUG": bug or ""}
        p = T.pytest_run(["test_carry_throw_400.py", "--fake", "--out", out] + (["--no-rerun"] if bug else []) +
                         ["-q", "-p", "no:cacheprovider", "--no-smoke-gate", "-k", A2B], env=env)
        r = [t for t in T.summary(out)["tests"] if t["test"].endswith(A2B)]
        self.assertEqual(len(r), 1, p.stdout[-3000:])
        return r[0], p

    def test_thrown_no_ref(self):
        r, p = self.run_fake("ok")
        self.assertEqual(r["result"], "NO-REF", (r, p.stdout[-3000:]))
        self.assertIn("moved_m", " | ".join(r.get("notes", [])))

    def test_not_thrown_fails(self):
        r, p = self.run_fake("nofly", "nofly")
        self.assertEqual(r["result"], "FAIL", (r, p.stdout[-3000:]))
        self.assertIn("not thrown", r["why"])

    def test_stuck_pose_fails(self):
        r, p = self.run_fake("stuck", "stuck")
        self.assertEqual(r["result"], "FAIL", (r, p.stdout[-3000:]))
        self.assertIn("stayed in a carry pose", r["why"])

    def test_no_stays_line_fails(self):
        r, p = self.run_fake("nostays", "nostays")
        self.assertEqual(r["result"], "FAIL", (r, p.stdout[-3000:]))
        self.assertIn("its AS stays on' line", r["why"])
