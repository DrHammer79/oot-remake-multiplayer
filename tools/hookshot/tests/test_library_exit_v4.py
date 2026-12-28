"""Tests for hookshot/patches-v4 0110 (fix-linux-overlay-crash-0152, rows 2722 and 2587): on Linux a library's exit() ends the
game through its close work, with no library's exit handler run under the game's other threads.

Checked on the patch's text: where it is armed and that the executable exports it. The function itself is compiled into a
program that loads a library which calls exit() and has an exit handler (Linux with a C compiler).

    python tools/hookshot/tests/test_library_exit_v4.py
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCH = os.path.join(REPO, "hookshot", "patches-v4", "0110-coop-v4-library-exit.patch")

LIBRARY = r'''
#include <stdlib.h>
#include <unistd.h>
static void destroyed(void) { if (write(1, "destroyed\n", 10) < 0) _exit(99); }
__attribute__((constructor)) static void made(void) { atexit(destroyed); }
void library_ends(void) { exit(7); }
'''

HARNESS = r'''
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
typedef unsigned UINT;
static void (*library_ends)(void);
static const char *mode;
static void say(const char *s) { if (write(1, s, strlen(s)) < 0) _exit(98); }
static void Sleep(unsigned ms) { usleep(ms * 1000 / (ms > 1000 ? 20 : 1)); }   /* (the 20 s limit: 1 s here) */
static void hos_log(const char *f, ...) { (void)f; }
static void *other(void *p) { library_ends(); return p; }
void hos_close_turn(void);
__attribute__((noreturn)) static void ExitProcess(UINT code);
static void hos_close_finish(void);
static void *window(void *p) { hos_close_finish(); ExitProcess(0); return p; }
static void hos_close_finish(void) {
    hos_close_turn();
    say("close\n");
    if (!strcmp(mode, "again")) library_ends();
    if (!strcmp(mode, "stuck")) for (;;) pause();
    if (!strcmp(mode, "thread") || !strcmp(mode, "window")) {
        pthread_t t;
        if (pthread_create(&t, NULL, strcmp(mode, "window") ? other : window, NULL)) _exit(97);
        Sleep(200);
        say("close done\n");
    }
}
__attribute__((noreturn)) static void ExitProcess(UINT code) { _exit((int)code); }
#include "library_exit.inc"
int main(int argc, char **argv) {
    if (argc < 3) return 96;
    mode = argv[2];
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    library_ends = lib ? (void (*)(void))dlsym(lib, "library_ends") : NULL;
    if (!library_ends) return 95;
    if (strcmp(mode, "unarmed")) hos_library_exit_arm();
    if (!strcmp(mode, "child")) {
        const pid_t child = fork();
        if (child) {
            int status = 0;
            waitpid(child, &status, 0);
            _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 94);
        }
    }
    if (!strcmp(mode, "thread")) window(NULL);   /* (the window's close first, a library's exit() during it) */
    library_ends();
}
'''


class LibraryExit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(PATCH, encoding="utf-8") as f:
            parts = f.read().split("\ndiff --git a/")
        cls.files = {p.split(" ", 1)[0]: p for p in parts[1:]}

    def test_armed_after_coop_starts_and_exported(self):
        part = self.files["host/hos_main.c"]
        self.assertLess(part.index("     hos_coop_boot();"), part.index("+    hos_library_exit_arm();"))
        self.assertIn('+                "-Wl,--export-dynamic-symbol=exit".into(),',
                      self.files["builder/crates/build-compile/src/lib.rs"])

    def test_the_close_work_runs_and_no_exit_handler(self):
        cc = next((c for c in ("cc", "gcc", "clang") if shutil.which(c)), None)
        if not sys.platform.startswith("linux") or not cc:
            self.skipTest("Linux with a C compiler only")
        added = "\n".join(line[1:] for line in self.files["host/hos_close.c"].split("\n")
                          if line.startswith("+") and not line.startswith("+++"))
        turn = added.index("    hos_close_turn();\n#endif\n")   # (hos_close_finish's own first lines, then the functions)
        added = added[added.index("#ifdef __linux__\n#include <dlfcn.h>", turn):]
        with tempfile.TemporaryDirectory() as d:
            for name, text in (("library_exit.inc", added + "\n"), ("lib.c", LIBRARY), ("t.c", HARNESS)):
                with open(os.path.join(d, name), "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
            lib, exe = os.path.join(d, "lib.so"), os.path.join(d, "t")
            flags = ["-std=gnu11", "-Wall", "-Wextra", "-Werror"]
            for cmd in ([cc, *flags, "-shared", "-fPIC", "-o", lib, os.path.join(d, "lib.c")],
                        [cc, *flags, "-pthread", "-Wl,--export-dynamic-symbol=exit", "-o", exe, os.path.join(d, "t.c"), "-ldl"]):
                built = subprocess.run(cmd, capture_output=True, text=True)
                self.assertEqual(built.returncode, 0, built.stderr)
            for mode, code, said in (
                    ("plain", 7, "close\n"),
                    ("again", 7, "close\n"),                  # (the close work itself reaches exit(): ended at once)
                    ("stuck", 7, "close\n"),                  # (a close work that hangs: ended at the limit)
                    ("thread", 0, "close\nclose done\n"),    # (a library's exit() during the window's close waits for it)
                    ("window", 7, "close\nclose done\n"),    # (the window closed during a library's exit() waits for it)
                    ("unarmed", 7, "destroyed\n"),           # (before the game is up: the C library's)
                    ("child", 7, "destroyed\n")):            # (a forked child: the C library's)
                with self.subTest(mode=mode):
                    ran = subprocess.run([exe, lib, mode], capture_output=True, text=True, timeout=60)
                    self.assertEqual((ran.returncode, ran.stdout), (code, said), ran.stderr)


if __name__ == "__main__":
    unittest.main()
