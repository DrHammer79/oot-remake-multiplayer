"""tools/ci/longshot_crate_tests.py: which crates it tests (made-up tree and patches; no Rust, no network)."""
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "ci"))
import longshot_crate_tests as t  # noqa: E402

PATCH = """diff --git a/builder/crates/sites/src/a.rs b/builder/crates/sites/src/a.rs
--- a/builder/crates/sites/src/a.rs
+++ b/builder/crates/sites/src/a.rs
diff --git a/crates/host-sys/src/x.rs b/game/crates/host-sys/src/x.rs
--- /dev/null
+++ b/game/crates/host-sys/src/x.rs
diff --git a/host/coop_bridge.c b/host/coop_bridge.c
--- a/host/coop_bridge.c
+++ b/host/coop_bridge.c
diff --git a/crates/gone/src/y.rs b/game/crates/gone/src/y.rs
--- a/crates/gone/src/y.rs
+++ b/game/crates/gone/src/y.rs
"""


def crate(root, folder, name):
    os.makedirs(os.path.join(root, folder))
    with open(os.path.join(root, folder, "Cargo.toml"), "w") as f:
        f.write('[package]\nname = "%s"\nversion = "0.1.0"\n\n[dependencies]\nname = "no"\n' % name)


class CrateList(unittest.TestCase):
    def test_crash_plus_touched_crates(self):
        with tempfile.TemporaryDirectory() as d:
            src, pat = os.path.join(d, "src"), os.path.join(d, "patches")
            os.makedirs(pat)
            with open(os.path.join(pat, "0001-x.patch"), "w") as f:
                f.write(PATCH)
            crate(src, "builder/crates/crash", "crash")
            crate(src, "builder/crates/sites", "longshot-sites")
            crate(src, "game/crates/host-sys", "host-sys")
            self.assertEqual(t.touched_dirs(pat), ["builder/crates/sites", "game/crates/gone", "game/crates/host-sys"])
            names, missing = t.crates(src, pat)
            self.assertEqual(names, ["crash", "longshot-sites", "host-sys"])
            self.assertEqual(missing, ["game/crates/gone"])

    def test_skips_are_exact_names_with_reasons(self):
        cmd = t.cargo_cmd("cargo", "modtool", "x86_64-unknown-linux-gnu", 4)
        self.assertEqual(cmd[:9], ["cargo", "test", "--locked", "--offline", "-p", "modtool", "--target",
                                   "x86_64-unknown-linux-gnu", "--jobs"])
        tail = cmd[cmd.index("--"):]
        self.assertEqual(tail[:2], ["--", "--exact"])
        self.assertEqual(tail[2::2], ["--skip"] * len(t.SKIP["modtool"]))
        self.assertEqual(tail[3::2], [n for n, _ in t.SKIP["modtool"]])
        self.assertNotIn("--", t.cargo_cmd("cargo", "crash", "x"), "a crate with no skips: no test arguments")
        for crate, tests in t.SKIP.items():
            for name, why in tests:
                self.assertIn("::tests::", name, crate)
                self.assertGreater(len(why), 40, "%s: %s has its reason" % (crate, name))

    @unittest.skipIf(os.name == "nt", "symlinks and executable bits: POSIX (the job's runner)")
    def test_llvm_path_puts_the_bundle_first_with_an_lld_link(self):
        with tempfile.TemporaryDirectory() as d:
            llvm, work = os.path.join(d, "llvm", "bin"), os.path.join(d, "work")
            os.makedirs(llvm)
            for name in ("clang", "lld"):
                with open(os.path.join(llvm, name), "w") as f:
                    f.write("#!/bin/sh\n")
                os.chmod(os.path.join(llvm, name), 0o755)
            path, no = t.llvm_path(llvm, work, "/usr/bin")
            self.assertEqual((path, no), ("/usr/bin", True), "no ld.lld: the switch, the PATH as it was")
            os.symlink("lld", os.path.join(llvm, "ld.lld"))
            path, no = t.llvm_path(llvm, work, "/usr/bin")
            alias = os.path.join(work, "lld-link-bin")
            self.assertEqual((path, no), (os.pathsep.join([llvm, alias, "/usr/bin"]), False))
            self.assertEqual(os.path.realpath(os.path.join(alias, "lld-link")), os.path.realpath(os.path.join(llvm, "lld")))
            self.assertEqual(t.llvm_path(llvm, work, "/usr/bin"), (path, False), "again: the alias kept")

    def test_no_crash_crate(self):
        with tempfile.TemporaryDirectory() as d:
            names, missing = t.crates(d, d)
            self.assertEqual((names, missing), ([], ["builder/crates/crash"]))


if __name__ == "__main__":
    unittest.main()
