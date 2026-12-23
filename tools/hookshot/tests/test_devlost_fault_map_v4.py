"""Tests for hookshot/patches-v4 0086 (build-devlost-fault-map-0144; reports/rca-devlost-one-game-0144.md Diagnostic P2, rows
1716, 1618 and 1542: 'device lost', the GPU's fault 'read invalid' at an address no record could place). With RX_VK_FAULT_MAP=1
only, VK_EXT_debug_utils + VK_EXT_device_address_binding_report feed a table of the GPU address ranges bound and the last 256
unbound (gpu/vk/fault_map.h), and device_fault_report names each faulting address by one of four forms.

Checked on the patch's text: renderer files only; with the switch unset the instance's and the device's lists and chain are
today's (every added push, optional() and chain link sits behind the switch's flags); the callback takes the table's own mutex
only, and the report reads it with try_lock (no pools_mu, no VMA lock, no wait); the messenger takes the address-binding
messages alone and nothing is added per draw or frame (the give-back sites set a thread-local tag, the recording value is one
relaxed store with the map on); a driver without the extensions, its feature or the messenger gets the start line 'vk: fault
map: not offered by this driver (...)' and the game goes on; the give-back sites the RCA names carry their tag. The range
table is compiled from the patch's header with a C++ compiler when there is one: a live hit with its offset, a hit in a range
unbound with its age, past the end, none, the ring's wrap, an overlapping rebinding.

FaultMapReachV4: patches-v4 0098 (fix-devlost-w5700-record-r3-0153; reports/rca-devlost-w5700-r3-0153.md section 3, rows 2147 and
2262), on 0086's and 0094's header: the ring of 16384 and its wrap, how far back it reaches, the nearest live range on either
side of an address in no known range, the live ranges by type, the unbinds no live range had, the binds inside a sparse mirror;
the raw-address buffers' tags; nothing the renderer does is changed.

    python tools/hookshot/tests/test_devlost_fault_map_v4.py
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest

from test_devlost_give_backs_v4 import hunks, patched

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATCH = os.path.join(REPO, "hookshot", "patches-v4", "0086-coop-v4-fault-map.patch")
GIVE_BACKS = os.path.join(REPO, "hookshot", "patches-v4", "0094-coop-v4-devlost-give-backs.patch")
REACH = os.path.join(REPO, "hookshot", "patches-v4", "0098-coop-v4-devlost-fault-map-reach.patch")


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read().replace("\r\n", "\n")


def body(text):
    return text[text.index("diff --git"):]


def files(text):
    return re.findall(r"^diff --git a/(\S+) b/", text, re.M)


def file_part(text, name):
    parts = re.split(r"^(?=diff --git )", body(text), flags=re.M)
    return next(p for p in parts if p.startswith(f"diff --git a/{name} "))


def lines(text, sign):
    return [line[1:] for line in text.split("\n") if line.startswith(sign) and not line.startswith(sign * 3)]


def code(line):
    """a C++ line without its // comment"""
    return line.split("//", 1)[0]


def added(text, name):
    return [code(l) for l in lines(file_part(text, name), "+")]


def function(src, head):
    """the body of the function whose definition starts with head, up to its closing brace at column 0"""
    at = src.index(head)
    return src[at:src.index("\n}\n", at) + 3]


HARNESS = r"""
#include "fault_map.h"
#include <cstdio>
#include <string>
#include <thread>
using namespace fault_map;
static void say(uint64_t a, const Found& f) {
    char s[512];
    line(s, sizeof s, a, f);
    puts(s);
}
int main() {
    Table t;
    // (a live hit, with its offset; the smallest range holding it: a buffer inside its memory block)
    t.bind(0x400000000ull, 0x10000000ull, "memory", nullptr);
    t.bind(0x400100000ull, 0x200000ull, "image", "compaction");
    say(0x400100080ull, t.find(0x400100080ull, 900, 5000));
    // (unbound: the newest unbound range holding it, its age in ms and recordings, who let it go)
    t.bind(0x42d000000ull, 0x400000ull, "image", "textures");
    t.unbind(0x42d000000ull, 0x400000ull, "image", "compaction", 880, 4000);
    say(0x42d2ce000ull, t.find(0x42d2ce000ull, 900, 5000));
    // (past the end of a live range, within 1 MB; far past it: no known range)
    t.bind(0x500000000ull, 0x1000ull, "buffer", "staging arenas");
    say(0x500001100ull, t.find(0x500001100ull, 900, 5000));
    say(0x900000000ull, t.find(0x900000000ull, 900, 5000));
    // (the ring keeps the last 256: the first of 300 unbinds is gone, the last is there)
    for (uint64_t i = 0; i < 300; i++) {
        t.bind(0x600000000ull + i * 0x10000ull, 0x10000ull, "buffer", nullptr);
        t.unbind(0x600000000ull + i * 0x10000ull, 0x10000ull, "buffer", "target pool", 100 + i, 1000 + (int64_t)i);
    }
    say(0x600000010ull, t.find(0x600000010ull, 900, 5000));
    say(0x600000000ull + 299 * 0x10000ull + 8, t.find(0x600000000ull + 299 * 0x10000ull + 8, 900, 5000));
    // (an overlapping rebinding: the same base bound again with another size, the first unbound: the second is live, and the
    // address also lay in the range unbound before)
    t.bind(0x700000000ull, 0x1000ull, "image", "mirrors");
    t.bind(0x700000000ull, 0x2000ull, "image", "shadows");
    t.unbind(0x700000000ull, 0x1000ull, "image", "mirrors", 890, 4900);
    say(0x700000800ull, t.find(0x700000800ull, 900, 5000));
    say(0x700001800ull, t.find(0x700001800ull, 900, 5000));
    size_t live = 0;
    uint64_t binds = 0, unbinds = 0, full = 0;
    if (!t.counts(&live, &binds, &unbinds, &full)) return 3;
    printf("%zu %llu %llu %llu\n", live, (unsigned long long)binds, (unsigned long long)unbinds, (unsigned long long)full);
    // (the live ranges are capped: past kLive a bind is counted, not kept)
    {
        static Table big;
        for (uint64_t i = 0; i < kLive + 3; i++) big.bind(0x800000000ull + i * 0x1000ull, 0x1000ull, "buffer", nullptr);
        size_t l2 = 0;
        uint64_t b2 = 0, u2 = 0, f2 = 0;
        if (!big.counts(&l2, &b2, &u2, &f2) || l2 != kLive || b2 != kLive + 3 || f2 != 3) return 9;
    }
    // (the tag: a Scope sets it for its block and puts the one before back; another thread's is its own)
    if (tag()) return 4;
    {
        Scope a("compaction");
        {
            Scope b("BC scratch");
            if (std::string(tag()) != "BC scratch") return 5;
            const char* other = "x";
            std::thread([&] { other = tag(); }).join();
            if (other) return 6;
        }
        if (std::string(tag()) != "compaction") return 7;
    }
    if (tag()) return 8;
    return 0;
}
"""

EXPECTED = [
    "vk: device fault: map: 0x400100080 in live image compaction +0x80 of 2097152 bytes (at 0x400100000)",
    "vk: device fault: map: 0x42d2ce000 in a range unbound 1000 ms / 20 recordings ago by compaction (image textures +0x2ce000 of 4194304 bytes at 0x42d000000)",
    "vk: device fault: map: 0x500001100 256 bytes past the end of live buffer staging arenas (4096 bytes at 0x500000000)",
    "vk: device fault: map: 0x900000000 in no known range",
    "vk: device fault: map: 0x600000010 in no known range",
    f"vk: device fault: map: {0x600000000 + 299 * 0x10000 + 8:#x} in a range unbound 3701 ms / 501 recordings ago by target pool "
    f"(buffer (untagged) +0x8 of 65536 bytes at {0x600000000 + 299 * 0x10000:#x})",
    "vk: device fault: map: 0x700000800 in live image shadows +0x800 of 8192 bytes (at 0x700000000); also in a range unbound before, by mirrors",
    "vk: device fault: map: 0x700001800 in live image shadows +0x1800 of 8192 bytes (at 0x700000000)",
    "4 306 302 0",
]


class FaultMapV4(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = read(PATCH)

    def test_renderer_files_only(self):
        self.assertEqual(sorted(files(self.text)), sorted([
            "gpu/vk/fault_map.h", "gpu/vk/vk_draw.cpp", "gpu/vk/vk_main.cpp", "gpu/vk/vk_memory.cpp", "gpu/vk/vk_texture.cpp",
            "gpu/vk/vk_vma.cpp"]))
        self.assertIn("Base: Longshot v4.3.0 (19d540587) + patches-v4 0001-0085.", self.text)

    def test_switch_unset_lists_as_today(self):
        main = added(self.text, "gpu/vk/vk_main.cpp")
        joined = "\n".join(main)
        # (the instance's extension: only in the switch's branch, before without_layer, so a retry without the layer keeps it)
        push = [l for l in main if "ext_list.push_back" in l]
        self.assertEqual(len(push), 1, push)
        self.assertIn("fault_map_instance = true", push[0])
        ctx = file_part(self.text, "gpu/vk/vk_main.cpp")
        guard = 'if (env_on("RX_VK_FAULT_MAP") && has_extension(all, VK_EXT_DEBUG_UTILS_EXTENSION_NAME))'
        self.assertIn(guard, joined)
        self.assertLess(ctx.index(guard), ctx.index(" without_layer = ext_list.size();"))
        self.assertEqual(len(re.findall(r"fault_map_instance = true", joined)), 1)
        # (the device's extension and its feature in the chain: behind fault_map_instance / fault_map_ext, false unset)
        for l in main:
            if re.search(r"\boptional\(|\*tail = |want\.push_back", l):
                self.assertRegex(l, r"^\s*if \((fault_map_instance|fault_map_ext)\) ", l)
        self.assertIn("bool fault_map_ext = false;", joined)
        self.assertIn("if (fault_map_instance) optional(VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME, fault_map_ext);", joined)
        self.assertIn("if (fault_map_ext) *tail = &binding_report, tail = &binding_report.pNext;", joined)
        # (the messenger: made after the device, only with the switch)
        self.assertIn('if (env_on("RX_VK_FAULT_MAP")) fault_map_start(fault_map_ext, binding_report.reportAddressBinding);', joined)
        # (nothing else the create infos read: no ci., layers or queues line added)
        for l in main:
            self.assertNotRegex(l, r"\bci\.(pNext|enabled|pp)|layers\.|qs\.|\bq\.", l)

    def test_callback_own_mutex_report_try_lock(self):
        header = "\n".join(added(self.text, "gpu/vk/fault_map.h"))
        self.assertEqual(re.findall(r"std::mutex \w+;", header), ["std::mutex mu_;"])
        self.assertEqual(len(re.findall(r"std::unique_lock lk\(mu_, std::try_to_lock\);", header)), 2)   # (find, counts)
        self.assertEqual(len(re.findall(r"std::lock_guard lk\(mu_\);", header)), 2)                       # (bind, unbind)
        src = "\n".join(lines(file_part(self.text, "gpu/vk/vk_main.cpp"), "+"))
        cb = function(src, "VKAPI_ATTR VkBool32 VKAPI_CALL fault_map_message(")
        for bad in ("pools_mu", "vma", "lock_guard", "unique_lock", "logf", "wait", "sleep"):
            self.assertNotIn(bad, cb.lower() if bad == "vma" else cb, bad)
        self.assertIn("return VK_FALSE;", cb)   # (never aborts the call)
        draw = "\n".join(added(self.text, "gpu/vk/vk_draw.cpp"))
        self.assertNotRegex(draw, r"lock_guard|unique_lock|pools_mu|\.lock\(|wait")
        self.assertIn("fault_map::table().find(a.reportedAddress, value, ms)", draw)
        self.assertIn("fault_map::table().counts(&live, &binds, &unbinds, &full)", draw)

    def test_cost(self):
        src = "\n".join(added(self.text, "gpu/vk/vk_main.cpp"))
        self.assertIn("ci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT;", src)
        self.assertEqual(src.count("ci.messageType"), 1)
        # (the give-back sites: a tag and nothing else; the recording value one relaxed store with the map on)
        for name in ("gpu/vk/vk_texture.cpp", "gpu/vk/vk_vma.cpp", "gpu/vk/vk_memory.cpp"):
            for l in added(self.text, name):
                if not l.strip():
                    continue
                self.assertRegex(l, r'^\s*(#include "fault_map.h"|const fault_map::Scope \w+\(.*\);|const char\* site = fault_map::tag\(\);|'
                                    r"if \(fault_map::on\.load\(std::memory_order_relaxed\)\) fault_map::recording\.store\(value, std::memory_order_relaxed\);)\s*$",
                                 f"{name}: {l}")

    def test_not_offered_and_start_line(self):
        src = "\n".join(lines(file_part(self.text, "gpu/vk/vk_main.cpp"), "+"))
        start = function(src, "void fault_map_start(")
        self.assertIn('logf("vk: fault map: not offered by this driver (%s)", lacks);', start)
        for lack in ("!fault_map_instance ? VK_EXT_DEBUG_UTILS_EXTENSION_NAME", "!device_ext ? VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME",
                     "!feature  ? VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME \"'s reportAddressBinding\""):
            self.assertIn(lack, start)
        self.assertIn('logf("vk: fault map: not offered by this driver (vkCreateDebugUtilsMessengerEXT: VkResult %d)", (int)r);', start)
        # (on only once the messenger is made; the game goes on either way: no return false, no abort)
        self.assertLess(start.index("if (r != VK_SUCCESS)"), start.index("fault_map::on.store(true"))
        self.assertIn('logf("vk: fault map: on (', start)
        self.assertNotIn("return false", start)
        self.assertNotRegex(start, r"abort|fatal|throw")
        self.assertIn("if (fault_map::on.load(std::memory_order_relaxed)) return;", start)   # (a device made again: one messenger)

    def test_sites_tagged(self):
        tags = set()
        for name in ("gpu/vk/vk_texture.cpp", "gpu/vk/vk_vma.cpp", "gpu/vk/vk_memory.cpp"):
            tags |= set(re.findall(r'fault_map::Scope \w+\("([^"]+)"\)', "\n".join(added(self.text, name))))
        tags |= set(re.findall(r'fault_map::Scope \w+\("([^"]+)"\)', "\n".join(added(self.text, "gpu/vk/vk_draw.cpp"))))
        for want in ("shading rate images", "compaction", "target pool", "shadows", "mirrors", "dead imports", "BC scratch", "staging arenas"):
            self.assertIn(want, tags)
        tex = file_part(self.text, "gpu/vk/vk_texture.cpp")
        self.assertRegex(tex, r'void compact_step\(uint64_t completed\) \{\n     if \(!compact_on\(\)\) return;\n\+    const fault_map::Scope site\("compaction"\);')
        # (what goes through the dead list and the reaper's queue keeps the tag it was handed over in)
        self.assertIn("const char* site = fault_map::tag();", "\n".join(added(self.text, "gpu/vk/vk_texture.cpp")))
        self.assertIn("const char* site = fault_map::tag();", "\n".join(added(self.text, "gpu/vk/vk_vma.cpp")))
        self.assertIn('const fault_map::Scope site(it->site ? it->site : "textures");', "\n".join(added(self.text, "gpu/vk/vk_texture.cpp")))
        self.assertIn("const fault_map::Scope site(r.site ? r.site : \"the reaper's queue\");", "\n".join(added(self.text, "gpu/vk/vk_vma.cpp")))

    def test_lines_start_device_fault(self):
        header = "\n".join(added(self.text, "gpu/vk/fault_map.h"))   # (code only: a comment may quote a line's start)
        fmts = re.findall(r'"(vk: [^"]*)"', header)
        self.assertTrue(fmts)
        for f in fmts:
            self.assertTrue(f.startswith("vk: device fault: map: "), f)
        draw = "\n".join(lines(file_part(self.text, "gpu/vk/vk_draw.cpp"), "+"))
        self.assertIn('"vk: device fault: map: %zu ranges live', draw)

    def test_table(self):
        cxx = next((c for c in ("c++", "g++", "clang++") if shutil.which(c)), None)
        if not cxx:
            self.skipTest("no C++ compiler")
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "fault_map.h"), "w", encoding="utf-8") as f:
                f.write("\n".join(lines(file_part(self.text, "gpu/vk/fault_map.h"), "+")) + "\n")
            src, exe = os.path.join(d, "t.cpp"), os.path.join(d, "t.exe")
            with open(src, "w", encoding="utf-8") as f:
                f.write(HARNESS)
            subprocess.run([cxx, "-std=c++17", "-Wall", "-Wextra", "-Wformat", "-Werror", "-pthread", "-I", d, "-o", exe, src], check=True)
            r = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines(), EXPECTED)


HARNESS_REACH = r"""
#include "fault_map.h"
#include <cstdio>
#include <cstring>
using namespace fault_map;
static char s[512];
static void say(Table& t, uint64_t a, int64_t now = 400000) {
    line(s, sizeof s, a, t.find(a, 90000, now));
    puts(s);
}
static bool counts(Table& t, int64_t now) {
    Counts c;
    if (!t.counts(&c, now)) return false;
    counts_line(s, sizeof s, c), puts(s);
    kinds_line(s, sizeof s, c), puts(s);
    return true;
}
int main() {
    // (nothing bound yet; a ring that was not made: the unbinds are counted, none is kept)
    static Table bare;
    say(bare, 0x1000);
    bare.unbind(0x1000, 0x1000, "buffer", "compaction", 1, 1);
    if (!counts(bare, 5000)) return 2;
    say(bare, 0x1800);

    static Table t;
    if (t.start() != kRing || t.start() != kRing) return 3;   // (made once)
    if (!counts(t, 5000)) return 2;
    // (neighbours: below only, above only, both; the one ending nearest, not the one that starts nearest)
    t.bind(0x400000000ull, 0x10000000ull, "memory", nullptr);
    t.bind(0x400100000ull, 0x1000ull, "buffer", "mesh args");
    say(t, 0x500000000ull);
    say(t, 0x300000000ull);
    t.bind(0x600000000ull, 0x8000000ull, "buffer", "mesh records", false);
    say(t, 0x500000000ull);
    say(t, 0x410000010ull);   // (past the end within 1 MB: as before)
    // (by type; a type of its own is with the objects; binds inside a mirror; an unbind of no live range: base or size not known)
    t.bind(0x700000000ull, 0x400000ull, "image", "textures");
    t.bind(0x710000000ull, 0x200000ull, "driver object", nullptr);
    t.bind(0x720000000ull, 0x100000ull, "acceleration structure", nullptr);
    t.bind(0x730000000ull, 0x100000ull, "object", nullptr, true);
    t.unbind(0x730000000ull, 0x200000ull, "object", nullptr, 5, 1000);
    t.unbind(0x740000000ull, 0x100000ull, "object", nullptr, 5, 1100);
    if (!counts(t, 5000)) return 2;
    // (the deep ring: 300 unbinds after it the first is still there, which 256 lost; the wrap: with the two above, 16384 later)
    for (uint64_t i = 0; i < kRing; i++) {
        t.bind(0x800000000ull + i * 0x10000ull, 0x10000ull, "buffer", "staging arenas");
        t.unbind(0x800000000ull + i * 0x10000ull, 0x10000ull, "buffer", "compaction", 100 + i, 2000 + (int64_t)i * 17);
        if (i == 300) say(t, 0x800000010ull, 10000);
    }
    say(t, 0x800000010ull);
    say(t, 0x740000010ull);
    if (!counts(t, 400000)) return 2;
    t.bind(0x900000000ull + 0x100000000ull, 0x10000ull, "buffer", nullptr);
    t.unbind(0x900000000ull + 0x100000000ull, 0x10000ull, "buffer", "target pool", 90000, 399000);
    say(t, 0x800000010ull);
    say(t, 0x800010010ull);
    if (!counts(t, 400000)) return 2;
    // (a mirror holds the addresses from its base up to its end, while it lives)
    Mirrors m;
    const uint8_t has[2] = {1, 0};
    m.made(7, 0x100000, 0x20000, 0x10000, has, 2);
    printf("%d%d%d%d", m.holds(0xfffff), m.holds(0x100000), m.holds(0x11ffff), m.holds(0x120000));
    m.gone(7);
    printf("%d\n", m.holds(0x100000));
    // (a short buffer is cut, never overrun, and the length told is the whole one's)
    Found f = t.find(0x500000000ull, 0, 0);
    const int whole = line(s, sizeof s, 0x500000000ull, f);
    for (size_t n = 0; n < 200; n++) {
        char cut[201];
        memset(cut, '#', sizeof cut);
        if (line(cut, n, 0x500000000ull, f) != whole || cut[n] != '#' || (n && strlen(cut) != (n - 1 < (size_t)whole ? n - 1 : (size_t)whole))) return 4;
    }
    return 0;
}
"""

MAP = "vk: device fault: map: "
NO_KINDS = "live by type: buffer 0 (0 MB), image 0 (0 MB), memory 0 (0 MB), driver object 0 (0 MB), object 0 (0 MB); "
KINDS = "live by type: buffer 2 (128 MB), image 1 (4 MB), memory 1 (256 MB), driver object 1 (2 MB), object 2 (2 MB); "
EXPECTED_REACH = [MAP + l for l in (
    "0x1000 in no known range; nearest live below: none; above: none",
    "0 ranges live, 0 bound and 1 unbound so far (the last 0 kept, the ring reaches back 0 ms; 0 bound past a full table)",
    NO_KINDS + "1 unbinds of no live range; 0 binds inside a sparse mirror",
    "0x1800 in no known range; nearest live below: none; above: none",
    "0 ranges live, 0 bound and 0 unbound so far (the last 16384 kept, the ring reaches back 0 ms, every one so far; 0 bound past a full table)",
    NO_KINDS + "0 unbinds of no live range; 0 binds inside a sparse mirror",
    "0x500000000 in no known range; nearest live below: memory (untagged) 268435456 bytes, ends 4026531840 bytes under; above: none",
    "0x300000000 in no known range; nearest live below: none; above: memory (untagged), starts 4294967296 bytes over",
    "0x500000000 in no known range; nearest live below: memory (untagged) 268435456 bytes, ends 4026531840 bytes under; above: "
    "buffer mesh records, starts 4294967296 bytes over",
    "0x410000010 16 bytes past the end of live memory (untagged) (268435456 bytes at 0x400000000)",
    "7 ranges live, 7 bound and 2 unbound so far (the last 16384 kept, the ring reaches back 4000 ms, every one so far; 0 bound past a full table)",
    KINDS + "2 unbinds of no live range; 1 binds inside a sparse mirror",
    "0x800000010 in a range unbound 8000 ms / 89900 recordings ago by compaction (buffer staging arenas +0x10 of 65536 bytes at 0x800000000)",
    "0x800000010 in a range unbound 398000 ms / 89900 recordings ago by compaction (buffer staging arenas +0x10 of 65536 bytes at 0x800000000)",
    "0x740000010 in no known range; nearest live below: object (untagged) 1048576 bytes, ends 267386896 bytes under; above: none",
    "7 ranges live, 16391 bound and 16386 unbound so far (the last 16384 kept, the ring reaches back 398000 ms; 0 bound past a full table)",
    KINDS + "2 unbinds of no live range; 1 binds inside a sparse mirror",
    "0x800000010 in no known range; nearest live below: object (untagged) 1048576 bytes, ends 3488612368 bytes under; above: none",
    "0x800010010 in a range unbound 397983 ms / 89899 recordings ago by compaction (buffer staging arenas +0x10 of 65536 bytes at 0x800010000)",
    "7 ranges live, 16392 bound and 16387 unbound so far (the last 16384 kept, the ring reaches back 397983 ms; 0 bound past a full table)",
    KINDS + "2 unbinds of no live range; 1 binds inside a sparse mirror",
)] + ["01100"]


class FaultMapReachV4(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = read(REACH)
        old = patched("\n".join(lines(file_part(read(PATCH), "gpu/vk/fault_map.h"), "+")) + "\n",
                      file_part(read(GIVE_BACKS), "gpu/vk/fault_map.h"))
        cls.header = patched(old, file_part(cls.text, "gpu/vk/fault_map.h"))

    def test_renderer_files_only(self):
        self.assertEqual(sorted(files(self.text)), ["gpu/vk/fault_map.h", "gpu/vk/vk_draw.cpp", "gpu/vk/vk_main.cpp"])
        self.assertIn("Base: Longshot v4.3.0 (19d540587) + patches-v4 0001-0097.", self.text)

    def test_record_only(self):
        # (outside the map's header: tags, the report's two lines, the ring's start and the bind's look over the mirrors)
        for l in added(self.text, "gpu/vk/vk_draw.cpp"):
            if l.strip():
                self.assertRegex(l, r'^\s*(const fault_map::Scope map_site\("[a-z ]+"\);'
                                    r"|if \(fault_map::Counts c; fault_map::table\(\)\.counts\(&c, ms\)\) \{|char s\[512\];|\}"
                                    r'|fault_map::(counts|kinds)_line\(s, sizeof s, c\), logf\("%s", s\);)\s*$', l)
        self.assertEqual([l.strip() for l in added(self.text, "gpu/vk/vk_main.cpp") if l.strip()], [
            "fault_map::table().bind(b->baseAddress, b->size, what, fault_map::tag(), fault_map::mirrors().holds(b->baseAddress));",
            "const uint32_t ring = fault_map::table().start();", "ring);"])
        # (the ring is made before the messenger, whose callback writes it)
        main = file_part(self.text, "gpu/vk/vk_main.cpp")
        self.assertLess(main.index("table().start()"), main.index("VkDebugUtilsMessengerEXT messenger"))

    def test_locks(self):
        h = "\n".join(code(l) for l in self.header.split("\n"))
        self.assertEqual(len(re.findall(r"std::mutex \w+;", h)), 2)                                # (the table's, the mirrors')
        self.assertEqual(len(re.findall(r"std::unique_lock lk\(mu_, std::try_to_lock\);", h)), 3)   # (find, counts, say)
        self.assertEqual(len(re.findall(r"std::unique_lock", h)), 3)

    def test_raw_address_buffers_tagged(self):
        got = []
        for head, rest in hunks(self.text, "gpu/vk/vk_draw.cpp"):
            for tag in re.findall(r'^\+ *const fault_map::Scope map_site\("([^"]+)"\)', rest, re.M):
                after = rest[rest.index(f'map_site("{tag}")'):]
                self.assertRegex(after, r"create_(device_)?buffer(_cached)?\(|^.*\n.*(MeshCensus|RecordingRes::Arena|BatchRecords)", tag)
                got.append(tag)
        self.assertEqual(sorted(got), ["mesh args", "mesh census", "mesh payload", "mesh payload", "mesh records", "mesh records",
                                       "recording arena"])

    def test_lines_start_device_fault(self):
        for f in re.findall(r'"(vk: [^"]*)"', "\n".join(code(l) for l in self.header.split("\n"))):
            self.assertTrue(f.startswith("vk: device fault: map: "), f)   # (the crash record's tail takes them)

    def test_table(self):
        cxx = next((c for c in ("c++", "g++", "clang++") if shutil.which(c)), None)
        if not cxx:
            self.skipTest("no C++ compiler")
        with tempfile.TemporaryDirectory() as d:
            src, exe = os.path.join(d, "t.cpp"), os.path.join(d, "t.exe")
            for path, text in ((os.path.join(d, "fault_map.h"), self.header), (src, HARNESS_REACH)):
                with open(path, "w", encoding="utf-8") as f:
                    f.write(text)
            subprocess.run([cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-format-truncation", "-pthread", "-I", d, "-o", exe, src],
                           check=True)
            r = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.maxDiff = None
        self.assertEqual(r.stdout.splitlines(), EXPECTED_REACH)


if __name__ == "__main__":
    unittest.main()
