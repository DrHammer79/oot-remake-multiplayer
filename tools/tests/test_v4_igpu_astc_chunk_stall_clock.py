"""hookshot/patches-v4/0088: integrated GPUs upload GPU ASTC in 4 M-texel submissions (16 on a dedicated card, the setting
still decides when set), and with the AMD buffer markers a lost device's report says how long the GPU had finished no marked
work (fix-devlost-amd-760m-0144, rows 1777 and 1782: a Radeon 760M, 'device lost' in an upload and in a mesh draw)."""
import os
import re
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
PATCH = os.path.join(ROOT, "hookshot", "patches-v4", "0088-coop-v4-igpu-astc-chunk-stall-clock.patch")
README = os.path.join(ROOT, "hookshot", "README.md")


def file_hunks(text, path):
    m = re.search(r"^diff --git a/%s b/%s\n(.*?)(?=^diff --git |\Z)" % (re.escape(path), re.escape(path)), text, re.S | re.M)
    return m.group(1).splitlines() if m else None


def added(lines):
    return [l[1:] for l in lines if l.startswith("+") and not l.startswith("+++")]


def removed(lines):
    return [l[1:] for l in lines if l.startswith("-") and not l.startswith("---")]


def code(lines):
    """Added lines with // comments and string literals taken out."""
    out = []
    for l in added(lines):
        l = re.sub(r'"(?:[^"\\]|\\.)*"', '""', l)
        out.append(l.split("//", 1)[0])
    return "\n".join(out)


class IgpuAstcChunkStallClock(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(PATCH, encoding="utf-8") as f:
            cls.text = f.read()
        cls.tex = file_hunks(cls.text, "gpu/vk/vk_texture.cpp")
        cls.draw = file_hunks(cls.text, "gpu/vk/vk_draw.cpp")

    def test_only_these_files_and_base(self):
        self.assertEqual(sorted(re.findall(r"^diff --git a/(\S+)", self.text, re.M)),
                         ["gpu/vk/tests/replay/async_upload_chunks.cpp", "gpu/vk/tests/texture/astc_upload_chunking.cpp",
                          "gpu/vk/vk_draw.cpp", "gpu/vk/vk_replay.cpp", "gpu/vk/vk_texture.cpp"])
        self.assertIn("patches-v4 0001-0087", self.text.split("diff --git", 1)[0])

    def test_chunk_default_by_integrated(self):
        add = code(self.tex)
        self.assertRegex(add, r"dev\.props\.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU \? 4ull : 16ull\) \* 1000000ull")
        self.assertEqual([l.strip() for l in removed(self.tex) if l.strip() and not l.strip().startswith("///")],
                         ["constexpr uint64_t kDefault = 16ull * 1000000ull;"], "only the default changes")
        ctx = "\n".join(l for l in self.tex if not l.startswith("-"))
        self.assertIn("if (set <= 0) return kDefault;", ctx, "Auto takes the default; a set value still decides")
        self.assertIn("return (uint64_t)(set - 1) * 1000000ull;", ctx)

    def test_clock_reads_only(self):
        add = code(self.draw)
        for bad in ("mutex", "lock_guard", "vkWait", "vkQueue", "vkDeviceWaitIdle", "device_lost(", "condition_variable"):
            self.assertNotIn(bad, add, bad)
        self.assertIn("Sleep(100);", add)
        self.assertIn("marker_words[2 * ((s - 1) & 0xFFFF) + 1] == s", add, "the done word of a marker, as buffer_markers_report reads it")
        self.assertIn("vkGetSemaphoreCounterValue(dev.device, tl, &v)", add)
        self.assertIn("if (got == VK_ERROR_DEVICE_LOST) {", add)
        # (the CPU's own recording is not a GPU stall: since when submissions waited with none finishing, from the timeline)
        self.assertIn("if (v != seen || v >= vk_timeline_sent()) waiting = 0;", add)
        self.assertIn("marker_waiting_ns.store(waiting, std::memory_order_relaxed);", add)
        self.assertIn("if (!marker_words || started.exchange(true)) return;", add, "only with the AMD buffer markers, once")

    def test_started_and_reported(self):
        add = added(self.draw)
        self.assertTrue(any(l.strip().startswith("marker_clock_start();") for l in add))
        rep = [l for l in add if "marker_clock_line();" in l and "if (marker_words)" in l]
        self.assertEqual(len(rep), 1)
        # (after the 'reading' line the host's records key on, before the memory side)
        m = re.search(r"\+    if \(marker_words\) marker_clock_line\(\);.*\n     memory_lost_report\(\);", self.text)
        self.assertIsNotNone(m)
        self.assertIn("vk: device lost: the GPU had finished no marked work for %lld ms", self.text)
        self.assertIn("and no submission for %lld ms \"\n+         \"with submissions waiting", self.text)

    def test_async_chunks_keep_their_texels(self):
        # (4 M chunks on an integrated GPU: four times the async chunks, so the bounded-sync wait comes at the same 1024 M texels;
        # the mutant's anchor line in tests/replay/cuts.toml stays as it is)
        rep = file_hunks(self.text, "gpu/vk/vk_replay.cpp")
        add = code(rep)
        self.assertIn("const size_t max_async = kMaxAsyncUploadChunks * (dev.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 4 : 1);", add)
        self.assertIn("if (r->upload_idx + 1 < max_async) {", add)
        self.assertEqual([l.strip() for l in removed(rep)], ["if (r->upload_idx + 1 < kMaxAsyncUploadChunks) {"])
        self.assertIn(" constexpr size_t kMaxAsyncUploadChunks = 64;", "\n".join(rep))
        t = code(file_hunks(self.text, "gpu/vk/tests/replay/async_upload_chunks.cpp"))
        self.assertIn("VkPhysicalDeviceProperties props{};", t)
        self.assertIn("for (int i = 0; i < 255; i++) REQUIRE(replay_flush_upload(cmd));", t)

    def test_upstream_cut_blocks_untouched(self):
        # (Longshot's own tests cut these blocks out of the file: the patch leaves their bodies as they are)
        for name in ("void buffer_markers_report() {", "void checkpoint_mark(", "void gpu_hang_watch_start() {"):
            self.assertFalse(any(name in l for l in added(self.draw) + removed(self.draw)), name)

    def test_readme_row(self):
        with open(README, encoding="utf-8") as f:
            self.assertIn("patches-v4/0088-coop-v4-igpu-astc-chunk-stall-clock.patch", f.read())


if __name__ == "__main__":
    unittest.main()
