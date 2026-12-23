// SPDX-License-Identifier: GPL-3.0-or-later
// The scene heap reader (hookshot/src/coop_scene_heap_log.h) against a made-up game memory.
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "coop_scene_heap_log.h"

namespace {
namespace S = CoopSceneHeapLog;
constexpr std::uint64_t kBase = 0x80020000, kGlobal = 0x84eb7648, kManager = 0x1000000000;
constexpr std::uint64_t kParent = 0x1010000000, kScene = 0x1020000000, kKb = 1024;

struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <class T>
    void Put(std::uint64_t a, T v) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        for (std::size_t i = 0; i < sizeof v; ++i) bytes[a + i] = p[i];
    }
    S::ReadFn Reader() {
        return [this](std::uint64_t a, void* out, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i) {
                const auto it = bytes.find(a + i);
                if (it == bytes.end()) return false;
                static_cast<std::uint8_t*>(out)[i] = it->second;
            }
            return true;
        };
    }
    void Manager(std::uint64_t scene) {
        Put(kBase + S::kManagerSlot, kGlobal);
        Put(kGlobal, kManager);
        Put(kManager, kBase + S::kManagerVtable);
        Put(kManager + S::kParentOffset, kParent);
        Put(kManager + S::kSceneOffset, scene);
    }
    // A heap of the list class with these free blocks.
    void List(std::uint64_t heap, std::uint64_t size, const std::vector<std::uint64_t>& free, std::uint32_t inside) {
        Put(heap, kBase + S::kListVtable);
        Put(heap + S::kStart, heap);
        Put(heap + S::kSize, size);
        Put(heap + S::kInside, inside);
        Put(heap + S::kFreeLinkOffset, std::int32_t{0});
        const std::uint64_t sentinel = heap + S::kFreeList;
        std::uint64_t link = sentinel;
        for (std::size_t i = 0; i < free.size(); ++i) {
            const std::uint64_t block = heap + 0x200 + 0x100 * i;
            Put(link + S::kNodeNext, block);
            Put(block + S::kBlockSize, free[i]);
            link = block;
        }
        Put(link + S::kNodeNext, sentinel);
    }
};
}  // namespace

TEST_CASE("scene heap log: the scene's heap and its parent") {
    Memory m;
    m.Manager(kScene);
    m.List(kParent, 6000 * kKb, {}, 1);
    m.List(kScene, 5000 * kKb, {100 * kKb, 700 * kKb, 40 * kKb}, 12);
    CHECK(S::Line(S::Read(m.Reader(), kBase)) ==
          "scene heap free 840 KB, largest block 700 KB of 5000 KB, 12 heaps in it; "
          "its parent free 0 KB, largest block 0 KB of 6000 KB, 1 heaps in it");
    // The parent's other class: one free block between two pointers.
    m.Put(kParent, kBase + S::kFrameVtable);
    m.Put(kParent + S::kFreeList, kParent + 0x1000);
    m.Put(kParent + S::kFreeList + 8, kParent + 0x1000 + 64 * kKb);
    CHECK(S::Read(m.Reader(), kBase).parent.largest == 64 * kKb);
    CHECK_FALSE(S::Read(m.Reader(), kBase).gone);
    m.Manager(0);   // between two scenes
    CHECK(S::Read(m.Reader(), kBase).gone);
    CHECK(S::Line(S::Read(m.Reader(), kBase)) ==
          "scene heap's parent free 64 KB, largest block 64 KB of 6000 KB, 1 heaps in it");
}

TEST_CASE("scene heap log: a failed read, another object or a broken list gives no line") {
    Memory m;
    CHECK(S::Line(S::Read(m.Reader(), kBase)).empty());   // nothing mapped
    m.Manager(kScene);
    m.List(kScene, 5000 * kKb, {100 * kKb, 700 * kKb}, 0);
    CHECK(S::Read(m.Reader(), kBase).scene.ok);
    CHECK_FALSE(S::Read(m.Reader(), 0).scene.ok);         // no main
    m.Put(kScene + 0x300 + S::kNodeNext, kScene + 0x200); // the list runs in a circle
    CHECK_FALSE(S::Read(m.Reader(), kBase).scene.ok);
    m.Put(kScene + 0x300 + S::kNodeNext, std::uint64_t{0x10});   // out of the heap
    CHECK_FALSE(S::Read(m.Reader(), kBase).scene.ok);
    m.List(kScene, 5000 * kKb, {6000 * kKb}, 0);          // a block larger than the heap
    CHECK_FALSE(S::Read(m.Reader(), kBase).scene.ok);
    m.List(kScene, 5000 * kKb, {100 * kKb}, 0);
    m.Put(kScene, kBase + 0x1234);                        // another heap class
    CHECK_FALSE(S::Read(m.Reader(), kBase).scene.ok);
    m.Put(kScene, kBase + S::kListVtable);
    m.Put(kManager, kBase + 0x1234);                      // not the scene manager
    CHECK_FALSE(S::Read(m.Reader(), kBase).scene.ok);
}

TEST_CASE("scene heap log: a load says each scene heap once and once when it runs low, and the note keeps the last two reads") {
    S::Watch w;
    CHECK(w.NoteLine().empty());
    S::Reading r;
    CHECK(w.Sample(r).empty());
    CHECK(w.NoteLine().empty());
    r.scene = {true, kScene, 9000 * kKb, 8000 * kKb, 8000 * kKb, 1};
    CHECK_FALSE(w.Sample(r).empty());
    CHECK(w.NoteLine() == "scene heap free 8000 KB, largest block 8000 KB of 9000 KB, 1 heaps in it\n");
    r.scene.free = r.scene.largest = 2000 * kKb;
    CHECK(w.Sample(r).empty());
    r.scene.free = r.scene.largest = 90 * kKb;
    CHECK_FALSE(w.Sample(r).empty());
    CHECK(w.Sample(r).empty());                           // low is said once
    r.scene.largest = 80 * kKb;
    CHECK(w.Sample(r).empty());
    const std::string note = w.NoteLine();
    CHECK(note == "scene heap free 90 KB, largest block 80 KB of 9000 KB, 1 heaps in it, the read before largest 90 KB\n");
    CHECK(note.find_first_of(":/\\@") == std::string::npos);
    r.scene.heap += 0x1000;                               // the next scene
    CHECK_FALSE(w.Sample(r).empty());
    CHECK(w.Sample(r).empty());
    S::Reading none;                                      // no scene heap, then one with the same address and size
    none.gone = true;
    CHECK(w.Sample(none).empty());
    CHECK_FALSE(w.Sample(r).empty());
    CHECK(w.NoteLine().find("the read before") == std::string::npos);   // (that was the last scene's)
    CHECK(w.Sample(r).empty());
    w.NewLoad();                                          // a load that never showed the moment without one
    CHECK_FALSE(w.NoteLine().empty());
    CHECK_FALSE(w.Sample(r).empty());
}

TEST_CASE("scene heap log: the longest note line fits the crash record's 240 bytes") {
    S::Watch w;
    S::Reading r;
    const S::Heap most{true, kScene, 9999999 * kKb, 9999999 * kKb, 9999999 * kKb, 9999};
    r.scene = r.parent = most;
    w.Sample(r);
    w.Sample(r);
    CHECK(w.NoteLine().size() <= 240);
}
