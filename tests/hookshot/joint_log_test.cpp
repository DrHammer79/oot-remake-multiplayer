// SPDX-License-Identifier: GPL-3.0-or-later
// The physics constraint tables' reader (hookshot/src/coop_joint_log.h) against a made-up game memory.
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <string>

#include "coop_joint_log.h"

namespace {
namespace J = CoopJointLog;
constexpr std::uint64_t kBase = 0x80020000, kGlobal = 0x85000000, kSystem = 0x86000000, kWorlds = 0x86100000;

struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <class T>
    void Put(std::uint64_t a, T v) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        for (std::size_t i = 0; i < sizeof v; ++i) bytes[a + i] = p[i];
    }
    J::ReadFn Reader() {
        return [this](std::uint64_t a, void* out, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i) {
                const auto it = bytes.find(a + i);
                if (it == bytes.end()) return false;
                static_cast<std::uint8_t*>(out)[i] = it->second;
            }
            return true;
        };
    }
    static std::uint64_t Manager(std::uint64_t i) { return 0x89000000 + i * 0x10000; }
    void World(std::uint64_t i, std::uint32_t used, std::int32_t highest, std::uint32_t capacity) {
        const std::uint64_t wrapper = 0x87000000 + i * 0x10000, world = 0x88000000 + i * 0x10000;
        Put(kBase + J::kPhysicsSlot, kGlobal);
        Put(kGlobal, kSystem);
        Put(kSystem + J::kWorldsOffset, kWorlds);
        Put(kWorlds + J::kWrapperOffset + 8 * i, wrapper);
        Put(wrapper + J::kHavokOffset, world);
        Put(world + J::kManagerOffset, Manager(i));
        Put(Manager(i), world);
        Put(Manager(i) + J::kUsedOffset, used);
        Put(Manager(i) + J::kHighestOffset, highest);
        Put(Manager(i) + J::kCapacityOffset, capacity);
    }
};
}  // namespace

TEST_CASE("joint log: both worlds' slots in use, capacity and most") {
    Memory m;
    m.World(0, 812, 1023, 3584);
    m.World(1, 0, -1, 3584);
    const J::Reading r = J::Read(m.Reader(), kBase);
    CHECK(J::Line(r) == "constraints 812 of 3584, most 1024 (world 0); 0 of 3584, most 0 (world 1)");
}

TEST_CASE("joint log: a failed read or a value out of range leaves that world out") {
    Memory m;
    CHECK(J::Line(J::Read(m.Reader(), kBase)).empty());   // nothing mapped
    m.World(0, 10, 9, 3584);
    CHECK(J::Line(J::Read(m.Reader(), 0)).empty());       // no main
    CHECK(J::Line(J::Read(m.Reader(), kBase)) == "constraints 10 of 3584, most 10 (world 0)");   // no world 1 yet
    m.World(1, 3585, 9, 3584);                            // more in use than there are
    CHECK_FALSE(J::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 1, 3584, 3584);                            // a slot past the last
    CHECK_FALSE(J::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 0, -1, 0);
    CHECK_FALSE(J::Read(m.Reader(), kBase)[1].ok);
    m.World(1, 1, 1, 3584);
    CHECK(J::Read(m.Reader(), kBase)[1].ok);
    m.Put(Memory::Manager(1), std::uint64_t{0x1234});     // a manager of another world: a wrong chain
    CHECK_FALSE(J::Read(m.Reader(), kBase)[1].ok);
}

TEST_CASE("joint log: each mark is said once a world") {
    Memory m;
    J::Marks marks;
    m.World(0, 100, 2499, 3584);
    CHECK(marks.Passed(J::Read(m.Reader(), kBase)).empty());   // 2500: at the mark, not past it
    m.World(0, 100, 2500, 3584);
    auto lines = marks.Passed(J::Read(m.Reader(), kBase));
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "constraints passed 2500 of 3584 (world 0)");
    CHECK(marks.Passed(J::Read(m.Reader(), kBase)).empty());
    m.World(1, 100, 3300, 3584);
    CHECK(marks.Passed(J::Read(m.Reader(), kBase)).size() == 2);   // the other world: its own two
}
