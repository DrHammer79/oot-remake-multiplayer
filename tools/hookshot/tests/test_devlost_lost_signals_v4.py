"""Tests for hookshot/patches-v4 0107 (fix-devlost-890m-end-0152, row 2624): the device-lost report says whether the GPU ran
every submission it was sent while the signals were never seen.

Checked on the patch's text: the new marker kind is named, new, and a recording's last command; nothing but log lines and that
marker is added. The lines' format (lost_signals.h) is compiled and printed, row 2624's numbers first.

    python tools/hookshot/tests/test_devlost_lost_signals_v4.py
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCHES = os.path.join(REPO, "hookshot", "patches-v4")
NAME = "0107-coop-v4-devlost-lost-signals.patch"

HARNESS = r'''
#include "lost_signals.h"
static void say(const LostSignals& m) {
    char s[512];
    for (int w = 0; w < 2; w++) puts(lost_signals_line(s, sizeof s, m, w) ? s : "-");
}
int main() {
    LostSignals m;
    m.read = m.markers = m.rec_read = true;
    m.done = 639913, m.sent = m.ran = 639924, m.moved_ms = 30012, m.rec_done = 967380, m.rec_sent = 967395;
    say(m);
    m.ran = 639915, m.stood = 639916, m.gate = true, m.gate_done = 7, m.gate_upto = 8, m.gate_handed = 9;
    say(m);
    m.ran = 639924, m.stood = 0, m.left = true;   // (batched submits: a later part without a value hangs)
    say(m);
    m.ran = 639915, m.stood = 639916, m.read = false;   // (a lost device's timeline)
    say(m);
    m.read = true;
    m.ran = 639913, m.stood = 639914, m.moved_ms = -1;
    say(m);
    m.ran = m.stood = 0;
    say(m);
    say(LostSignals{});
}
'''


def file_part(text, path):
    part = text[text.index("diff --git a/%s b/%s" % (path, path)):]
    end = part.find("\ndiff --git", 1)
    return part if end < 0 else part[:end + 1]


def lines(part, sign):
    return [line[1:] for line in part.split("\n") if line.startswith(sign) and not line.startswith(sign * 3)]


class LostSignals(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(os.path.join(PATCHES, NAME), encoding="utf-8") as f:
            text = f.read()
        cls.whole = text.endswith("\n") and not text.endswith("\n\n")   # (git apply refuses a last line cut short)
        cls.diff = text[text.index("diff --git"):]
        cls.added = "\n".join(lines(cls.diff, "+"))

    def test_kind_named_and_new(self):
        self.assertIn("c == 'S' ? \"submission's last command, timeline value\"", self.added)
        for other in sorted(os.listdir(PATCHES)):
            if other.endswith(".patch") and other != NAME:
                with open(os.path.join(PATCHES, other), encoding="utf-8") as f:
                    self.assertIsNone(re.search(r"^[+ ].*\bc == 'S' \?", f.read(), re.M), other)

    def test_last_command_of_the_recording(self):
        """After the host's barrier, before the command buffer's end, with the value the submit signals"""
        self.assertRegex(file_part(self.diff, "gpu/vk/vk_replay.cpp"),
                         r" +host_read_barrier\(r\.cmd\);\n"
                         r"\+    checkpoint_mark\(r\.cmd, signal_value \? \(signal_at \? signal_at : r\.value\) : 0, 'S'\);[^\n]*\n"
                         r" +if \(!rec::parts_wanted\(\)\) \{")

    def test_no_behaviour_change(self):
        self.assertTrue(self.whole)
        self.assertEqual(lines(self.diff, "-"), [])
        # (every recording's marker counts, also those with no value: "nothing left to run" is only said when all finished)
        self.assertIn("if (c.kind == 'S' && c.seq == s) f(c.prog, ", self.added)
        self.assertIn("else m.left = true;", self.added)
        for word in ("vkCmd", "vkWait", "vkQueue", "vkSignal", "barrier(cmd", "lock_guard", "getenv", "env_on"):
            self.assertNotIn(word, self.added)
        self.assertEqual(re.findall(r"unique_lock[^;]*;", self.added), ["unique_lock g(present_gate_mu, std::try_to_lock);"])

    def test_lines(self):
        cxx = next((c for c in ("c++", "g++", "clang++") if shutil.which(c)), None)
        if not cxx:
            self.skipTest("no C++ compiler")
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "lost_signals.h"), "w", encoding="utf-8") as f:
                f.write("\n".join(lines(file_part(self.diff, "gpu/vk/lost_signals.h"), "+")) + "\n")
            src, exe = os.path.join(d, "t.cpp"), os.path.join(d, "t.exe")
            with open(src, "w", encoding="utf-8") as f:
                f.write(HARNESS)
            subprocess.run([cxx, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", d, "-o", exe, src], check=True)
            r = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        sig, sem = "vk: device lost: signals: ", "vk: device lost: semaphores: "
        tl = "timeline 639913 of 639924 sent; recordings' timeline 967380 of 967395 sent; present gate "
        gate = "7, signals queued to 8, handed over to 9"
        self.assertEqual(r.stdout.splitlines(), [
            sig + "the GPU ran submission 639924 to its last command, but the timeline is at 639913 of 639924 sent: 11 submissions done "
            "whose signal was not seen; nothing sent was left to run, so no draw or dispatch hung; the last marker finished 30012 ms ago",
            sem + tl + "not in use",
            sig + "the GPU ran submission 639915 to its last command, but the timeline is at 639913 of 639924 sent: 2 submissions done "
            "whose signal was not seen; it stopped inside submission 639916 or before it (its last command not reached); the last marker "
            "finished 30012 ms ago",
            sem + tl + gate,
            sig + "the GPU ran submission 639924 to its last command, but the timeline is at 639913 of 639924 sent: 11 submissions done "
            "whose signal was not seen; a later recording's last command was not reached (it hangs there, or was not sent yet); the last "
            "marker finished 30012 ms ago",
            sem + tl + gate,
            sig + "the GPU ran submission 639915 of 639924 sent to its last command; the timeline is not readable; it stopped inside "
            "submission 639916 or before it (its last command not reached); the last marker finished 30012 ms ago",
            sem + tl.replace("timeline 639913 of 639924 sent", "timeline not readable", 1) + gate,
            sig + "the GPU stopped inside submission 639914 or before it (its last command not reached); the timeline is at 639913 of 639924 sent",
            sem + tl + gate,
            sig + "no submission past the timeline's 639913 has its last command's marker (639924 sent)",
            sem + tl + gate,
            "-",
            sem + "timeline not readable; recordings' timeline not readable; present gate not in use",
        ])


if __name__ == "__main__":
    unittest.main()
