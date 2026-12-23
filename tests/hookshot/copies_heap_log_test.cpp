// SPDX-License-Identifier: GPL-3.0-or-later
// The copies' heap reader (hookshot/src/coop_copies_heap_log.h) against a made-up game memory.
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_copies_heap_log.h"

namespace {
namespace C = CoopCopiesHeapLog;
namespace S = CoopSceneHeapLog;
constexpr std::uint64_t kBase = 0x80020000, kSlot = 0x84eb1888, kManager = 0x1000000000, kHeap = 0x1010000000;
constexpr std::uint64_t kText = 0x83de3b4a, kKb = 1024;

struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <class T>
    void Put(std::uint64_t a, T v) {
        std::uint8_t p[sizeof v];
        std::memcpy(p, &v, sizeof v);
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
    void Heap(std::uint64_t size, const std::vector<std::uint64_t>& free) {
        Put(kSlot, kManager);
        Put(kManager + C::kInstanceHeap, kHeap);
        Put(kHeap, kBase + S::kListVtable);
        Put(kHeap + C::kName, kText);
        const std::string name = "ActorInstanceHeap";
        for (std::size_t i = 0; i <= name.size(); ++i) Put(kText + i, i < name.size() ? name[i] : '\0');
        Put(kHeap + S::kStart, kHeap);
        Put(kHeap + S::kSize, size);
        Put(kHeap + S::kInside, std::uint32_t{0});
        Put(kHeap + S::kFreeLinkOffset, std::int32_t{0});
        Put(kHeap + C::kFreeCount, static_cast<std::int32_t>(free.size()));
        std::uint64_t link = kHeap + S::kFreeList;
        for (std::size_t i = 0; i < free.size(); ++i) {
            const std::uint64_t block = kHeap + 0x200 + 0x100 * i;
            Put(link + S::kNodeNext, block);
            Put(block + S::kBlockSize, free[i]);
            link = block;
        }
        Put(link + S::kNodeNext, kHeap + S::kFreeList);
    }
    C::Reading Read(const std::vector<std::uint64_t>& copies = {}) { return C::Read(Reader(), kBase, kSlot, copies); }
};
}  // namespace

TEST_CASE("copies' heap log: free, largest block and the copies that lie in it") {
    Memory m;
    m.Heap(50000 * kKb, {3000 * kKb, 9000 * kKb});
    C::Watch w;
    CHECK(w.Sample(m.Read({kHeap + 0x5000, kHeap + 0x9000, 0x2000000000}), false) ==
          "copies' heap \"ActorInstanceHeap\" free 12000 KB, largest block 9000 KB of 50000 KB, 3 live copies (2 in it); "
          "since the load: lowest free 12000 KB with 3 copies, lowest largest block 9000 KB, most copies 3");
}

TEST_CASE("copies' heap log: a walk the game changed under, or a failed read, gives no number") {
    Memory m;
    C::Watch w;
    CHECK(w.Sample(m.Read(), true).empty());   // nothing mapped
    m.Heap(50000 * kKb, {3000 * kKb, 9000 * kKb});
    m.Put(kHeap + C::kFreeCount, std::int32_t{3});   // one block was passed by
    CHECK_FALSE(m.Read().heap.ok);
    CHECK(w.Sample(m.Read(), true).empty());
    m.Put(kHeap, kBase + 0x1234);   // another class: said once
    CHECK(w.Sample(m.Read(), false) == "copies' heap \"ActorInstanceHeap\" not read (class main+0x1234)");
    CHECK(w.Sample(m.Read(), true).empty());
}

TEST_CASE("copies' heap log: a line only for a step lower, and the lowest stays until the next load") {
    Memory m;
    C::Watch w;
    const auto at = [&](std::uint64_t kb, std::size_t copies, bool always = false) {
        m.Heap(50000 * kKb, {kb * kKb});
        return w.Sample(m.Read(std::vector<std::uint64_t>(copies, kHeap + 0x5000)), always);
    };
    CHECK_FALSE(at(10000, 2).empty());
    CHECK(at(9600, 3).empty());            // under 5 %
    CHECK_FALSE(at(9400, 40).empty());
    CHECK(at(9900, 10).empty());
    const std::string line = at(9900, 10, true);
    CHECK(line.find("free 9900 KB") != std::string::npos);
    CHECK(line.find("lowest free 9400 KB with 40 copies") != std::string::npos);
    CHECK(line.find("most copies 40") != std::string::npos);
    CHECK_FALSE(at(1000, 41).empty());
    CHECK(at(800, 41).empty());            // under 256 KB
    CHECK_FALSE(at(700, 41).empty());
    w.NewLoad();
    CHECK(at(9900, 1).find("lowest free 9900 KB with 1 copies") != std::string::npos);
}
