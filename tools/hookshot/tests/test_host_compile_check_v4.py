"""Tests for tools/hookshot/host_compile_check_v4.py (fix-v420-game-build-nvn-native-0144): the syntax-only compile of a
patched Longshot tree's host C (and the renderer's own gpu/vk C++) that the Squadala builder workflow runs before a
player's first start would.

A tiny fake tree (host/good.c, host/bad.c, ...) and a fake compiler (this Python, failing a file that holds "#error"):
exit 1 naming the bad file, exit 0 without it; the platform lists of Longshot's host_sources(); the gpu/vk files taken
from the patches. Where a real C compiler is found, the same with it.

    python tools/hookshot/tests/test_host_compile_check_v4.py
"""
import io
import os
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import host_compile_check_v4 as hc  # noqa: E402

FAKE_CC = r'''
import sys
src = sys.argv[-1]
with open(src, encoding="utf-8") as f:
    if "#error" in f.read():
        print(src + ":1:2: error: this file does not compile")
        sys.exit(1)
'''


class HostCompileCheckV4(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.tree = os.path.join(self.d, "tree")
        for sub in ("host/posix", "builder/rt", "gpu/vk/settings", "gpu/vk/tests", "patches"):
            os.makedirs(os.path.join(self.tree, sub))
        self.put("host/good.c", "int good(void) { return 1; }\n")
        self.put("host/bad.c", "#error broken\nint bad(void) { return 0; }\n")
        cc = os.path.join(self.d, "fakecc.py")
        with open(cc, "w", encoding="utf-8") as f:
            f.write(FAKE_CC)
        self.cc = '"%s" "%s"' % (sys.executable.replace("\\", "/"), cc.replace("\\", "/"))

    def tearDown(self):
        shutil.rmtree(self.d, ignore_errors=True)

    def put(self, rel, text):
        p = os.path.join(self.tree, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)

    def run_main(self, *args):
        out = io.StringIO()
        with redirect_stdout(out):
            rc = hc.main([self.tree, *args])
        return rc, out.getvalue()

    def test_bad_file_fails_and_is_named(self):
        rc, out = self.run_main("--target", "windows", "--cc", self.cc, "--patches", os.path.join(self.tree, "patches"))
        self.assertEqual(rc, 1, out)
        self.assertIn("FAIL host/bad.c", out)
        self.assertIn("error: this file does not compile", out)
        self.assertNotIn("FAIL host/good.c", out)
        self.assertIn("2 files (2 host, 0 gpu/vk: skipped, no --headers), 1 failed", out)

    def test_all_good_passes(self):
        os.remove(os.path.join(self.tree, "host", "bad.c"))
        rc, out = self.run_main("--target", "linux", "--cc", self.cc, "--patches", os.path.join(self.tree, "patches"))
        self.assertEqual(rc, 0, out)
        self.assertIn("0 failed", out)

    def test_platform_lists_follow_host_sources(self):
        for f in ("pgo_rt.c", "dav1d_av1.c", "display.c", "mf_av1.c", "rx_nowgpu.c"):
            self.put("host/" + f, "\n")
        for f in ("win32_posix.c", "display_sdl.c", "linux_stubs.c", "prof.c", "darwin_mem.c"):
            self.put("host/posix/" + f, "\n")
        self.put("game/g.c", "\n")
        self.put("game/h.cpp", "\n")
        win = hc.host_sources(self.tree, "windows")
        lin = hc.host_sources(self.tree, "linux")
        self.assertEqual(win, ["host/bad.c", "host/display.c", "host/good.c", "host/mf_av1.c", "host/rx_nowgpu.c",
                               "game/g.c", "game/h.cpp"])
        self.assertEqual(lin, ["host/bad.c", "host/good.c", "game/g.c", "game/h.cpp", "host/posix/win32_posix.c",
                               "host/posix/display_sdl.c", "host/posix/linux_stubs.c", "host/posix/prof.c"])

    def test_vk_files_from_patches(self):
        for rel in ("gpu/vk/vk_draw.cpp", "gpu/vk/settings/caps.cpp", "gpu/vk/tests/t.cpp", "gpu/vk/vk_ngx_msvc_rt.cpp"):
            self.put(rel, "\n")
        body = "".join("diff --git a/gpu/vk/%s b/gpu/vk/%s\n--- a/gpu/vk/%s\n+++ b/gpu/vk/%s\n" % (r, r, r, r)
                       for r in ("vk_draw.cpp", "settings/caps.cpp", "tests/t.cpp", "vk_ngx_msvc_rt.cpp", "vk_gone.cpp",
                                 "vk_internal.h"))
        self.put("patches/0001-x.patch", body)
        self.assertEqual(hc.touched_vk(self.tree, os.path.join(self.tree, "patches")),
                         ["gpu/vk/settings/caps.cpp", "gpu/vk/vk_draw.cpp"])

    def test_vk_own_files_all(self):
        for rel in ("gpu/vk/vk_draw.cpp", "gpu/vk/vk_shader.cpp", "gpu/vk/settings/caps.cpp", "gpu/vk/texdecode/astc.cpp",
                    "gpu/vk/tests/t.cpp", "gpu/vk/vk_ngx_msvc_rt.cpp", "gpu/vk/eden/e.cpp", "gpu/vk/vk_internal.h"):
            self.put(rel, "\n")
        self.assertEqual(hc.vk_own(self.tree), ["gpu/vk/vk_draw.cpp", "gpu/vk/vk_shader.cpp", "gpu/vk/settings/caps.cpp",
                                                "gpu/vk/texdecode/astc.cpp"])

    def test_untouched_vk_file_compiled(self):
        # (a patch changes only a shared header: a file no patch names still breaks, and is still compiled)
        self.put("gpu/vk/vk_other.cpp", "#error broken by a patched header\n")
        self.put("gpu/vk/vk_shader.cpp", "\n")
        self.put("patches/0001-x.patch", "+++ b/gpu/vk/vk_internal.h\n")
        hd = os.path.join(self.d, "headers")
        for n in ("vulkanheaders/v1", "spirv-headers/v2", "vulkanmemoryallocator/v3"):
            os.makedirs(os.path.join(hd, n))
        os.remove(os.path.join(self.tree, "host", "bad.c"))
        a = type("A", (), {"tree": self.tree, "target": "windows", "sysroot": None, "include": [], "cc": self.cc,
                           "cxx": None, "headers": hd, "patches": os.path.join(self.tree, "patches")})
        cmds = dict(hc.jobs(a))
        self.assertIn("-DLONGSHOT_SHADER_STAMP=0x0ull", cmds["gpu/vk/vk_shader.cpp"])
        self.assertNotIn("-DLONGSHOT_SHADER_STAMP=0x0ull", cmds["gpu/vk/vk_other.cpp"])
        rc, out = self.run_main("--target", "windows", "--cc", self.cc, "--headers", hd,
                                "--patches", os.path.join(self.tree, "patches"))
        self.assertEqual(rc, 1, out)
        self.assertIn("FAIL gpu/vk/vk_other.cpp", out)
        self.assertIn("3 files (1 host, 2 gpu/vk), 1 failed", out)

    def test_vk_compiled_with_headers(self):
        self.put("gpu/vk/vk_draw.cpp", "#error broken\n")
        self.put("patches/0001-x.patch", "+++ b/gpu/vk/vk_draw.cpp\n")
        hd = os.path.join(self.d, "headers")
        for n in ("vulkanheaders/v1", "spirv-headers/v2", "vulkanmemoryallocator/v3"):
            os.makedirs(os.path.join(hd, n))
        os.remove(os.path.join(self.tree, "host", "bad.c"))
        rc, out = self.run_main("--target", "windows", "--cc", self.cc, "--headers", hd,
                                "--patches", os.path.join(self.tree, "patches"))
        self.assertEqual(rc, 1, out)
        self.assertIn("FAIL gpu/vk/vk_draw.cpp", out)
        self.assertIn("2 files (1 host, 1 gpu/vk), 1 failed", out)

    def test_missing_folder_is_a_bad_call(self):
        rc, _ = self.run_main("--target", "windows", "--cc", self.cc, "--include", os.path.join(self.d, "nope"))
        self.assertEqual(rc, 2)

    def test_real_compiler(self):
        cc = shutil.which("clang") or shutil.which("gcc")
        if not cc:
            self.skipTest("no C compiler on PATH")
        rc, out = self.run_main("--target", "linux" if os.name != "nt" else "windows", "--cc", cc,
                                "--patches", os.path.join(self.tree, "patches"))
        self.assertEqual(rc, 1, out)
        self.assertIn("FAIL host/bad.c", out)
        self.assertNotIn("FAIL host/good.c", out)


if __name__ == "__main__":
    unittest.main()
