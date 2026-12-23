// SPDX-License-Identifier: GPL-3.0-or-later
// The physics worlds' block memory reader (hookshot/src/coop_step_memory_log.h) against a made-up game memory.
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <string>

#include "coop_step_memory_log.h"

namespace {
namespace S = CoopStepMemoryLog;
namespace J = CoopJointLog;
constexpr std::uint64_t kBase = 0x80020000, kGlobal = 0x85000000, kSystem = 0x86000000, kWorlds = 0x86100000;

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
    static std::uint64_t Blocks(std::uint64_t i) { return 0x89000000 + i * 0x10000; }
    void World(std::uint64_t i, std::int32_t held, std::int32_t free_blocks, std::int32_t most, std::int32_t limit = 0xa00000) {
        const std::uint64_t wrapper = 0x87000000 + i * 0x10000;
        Put(kBase + J::kPhysicsSlot, kGlobal);
        Put(kGlobal, kSystem);
        Put(kSystem + J::kWorldsOffset, kWorlds);
        Put(kWorlds + J::kWrapperOffset + 8 * i, wrapper);
        Put(wrapper + S::kBlocksOffset, Blocks(i));
        Put(Blocks(i), kBase + S::kVtable);
        Put(Blocks(i) + S::kHeldOffset, held);
        Put(Blocks(i) + S::kFreeOffset, free_blocks);
        Put(Blocks(i) + S::kMostOffset, most);
        Put(Blocks(i) + S::kLimitOffset, limit);
    }
};
}  // namespace

TEST_CASE("step memory log: both worlds' blocks held, in use and most") {
    Memory m;
    m.World(0, 256, 128, 900 * 1024);
    m.World(1, 256, 256, 0);
    const S::Reading r = S::Read(m.Reader(), kBase);
    CHECK(S::Line(r) == "step memory 512 KB in use of 1024 KB held, most 900 KB, limit 10240 KB (world 0); "
                        "0 KB in use of 1024 KB held, most 0 KB, limit 10240 KB (world 1)");
}

TEST_CASE("step memory log: a failed read, another object or a value out of range leaves that world out") {
    Memory m;
    CHECK(S::Line(S::Read(m.Reader(), kBase)).empty());   // nothing mapped
    m.World(0, 256, 0, 0);
    CHECK(S::Line(S::Read(m.Reader(), 0)).empty());       // no main
    CHECK(S::Line(S::Read(m.Reader(), kBase)) ==
          "step memory 1024 KB in use of 1024 KB held, most 0 KB, limit 10240 KB (world 0)");   // no world 1 yet
    m.World(1, 256, 257, 0);                              // more free than held
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    m.World(1, -1, 0, 0);
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    m.World(1, S::kMostBlocks + 1, 0, 0);
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 256, 0, -4096);
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 256, 0, 0, 0);                             // no limit: not this object
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 256, 0, 0);
    CHECK(S::Read(m.Reader(), kBase)[1].ok);
    m.Put(Memory::Blocks(1), kBase + S::kVtable + 8);     // another class sits there
    CHECK_FALSE(S::Read(m.Reader(), kBase)[1].ok);
    CHECK(S::Read(m.Reader(), kBase)[0].ok);
    m.bytes.erase(Memory::Blocks(0) + S::kMostOffset);    // a read that fails half way
    CHECK_FALSE(S::Read(m.Reader(), kBase)[0].ok);
}

TEST_CASE("step memory log: the warnings come once a run, the highest mark passed only") {
    Memory m;
    S::Marks marks;
    m.World(0, 2560, 100, 0);                             // 10240 KB held: at the limit, not past it
    CHECK(marks.Passed(S::Read(m.Reader(), kBase)).empty());
    m.World(0, 2816, 16, 0);                              // 11264 KB
    auto lines = marks.Passed(S::Read(m.Reader(), kBase));
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "step memory grew past 10240 KB: 11264 KB held, 11200 KB in use (world 0)");
    CHECK(marks.Passed(S::Read(m.Reader(), kBase)).empty());   // said once
    m.World(0, 11000, 0, 0);                              // 44000 KB: past 2x and 4x in one read
    lines = marks.Passed(S::Read(m.Reader(), kBase));
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "step memory grew past 40960 KB: 44000 KB held, 44000 KB in use (world 0)");
    m.World(1, 3000, 0, 0);                               // the other world has its own marks
    lines = marks.Passed(S::Read(m.Reader(), kBase));
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "step memory grew past 10240 KB: 12000 KB held, 12000 KB in use (world 1)");
    CHECK(marks.Passed(S::Read(m.Reader(), kBase)).empty());
}

TEST_CASE("step memory log: the crash note's line is empty until a line was read") {
    S::Last last;
    CHECK(last.NoteLine().empty());
    last.Set("step memory 4 KB in use of 1024 KB held, most 8 KB, limit 10240 KB (world 0)");
    CHECK(last.NoteLine() == "physics step memory 4 KB in use of 1024 KB held, most 8 KB, limit 10240 KB (world 0)\n");
    // Longshot's crash record writes a note line with one of these as "redacted", and keeps 240 bytes of a line.
    Memory m;
    m.World(0, S::kMostBlocks, 0, 0x7fffffff, 0x7fffffff);
    m.World(1, S::kMostBlocks, 0, 0x7fffffff, 0x7fffffff);
    last.Set(S::Line(S::Read(m.Reader(), kBase)));
    CHECK(last.NoteLine().size() > 100);
    CHECK(last.NoteLine().size() <= 240);
    CHECK(last.NoteLine().find_first_of(":/\\@") == std::string::npos);
}
