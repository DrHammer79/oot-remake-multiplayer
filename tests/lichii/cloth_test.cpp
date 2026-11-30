// SPDX-License-Identifier: GPL-3.0-or-later
// Row 375 (lichii/hook/coop_cloth.h): a copy's paused cloth list is let run, as the Player's own set-up does.
#include <doctest/doctest.h>

#include "coop_cloth.h"

#include <cstring>
#include <map>

namespace {

// A tiny guest: u64/s32 cells by address.
struct Mem {
    std::map<std::uint64_t, std::uint64_t> q;
    std::map<std::uint64_t, std::int32_t> d;
    int writes = 0;
    bool fail_write = false;
    CoopCloth::ReadFn Reader() {
        return [this](std::uint64_t a, void* out, std::size_t n) {
            if (n == 8 && q.count(a)) {
                std::memcpy(out, &q[a], 8);
                return true;
            }
            if (n == 4 && d.count(a)) {
                std::memcpy(out, &d[a], 4);
                return true;
            }
            return false;
        };
    }
    CoopCloth::WriteFn Writer() {
        return [this](std::uint64_t a, const void* in, std::size_t n) {
            if (fail_write || n != 8) return false;
            std::memcpy(&q[a], in, 8);
            ++writes;
            return true;
        };
    }
};

constexpr std::uint64_t kActor = 0x1000, kParts = 0x2000, kPhys = 0x3000, kSet = 0x4000, kHolder = 0x5000,
                        kP1 = 0x6000, kP2 = 0x7000, kList = 0x8000;

// The chain the game's head-gear refresh reads (main+0x4b8240): actor -> table -> physics -> set -> holder -> O.
Mem WithCloth(std::uint64_t flags) {
    Mem m;
    m.q[kActor + 0x270] = kParts;
    m.q[kParts + 0x50] = kPhys;
    m.q[kPhys + 0x20] = kSet;
    m.q[kSet + 0x1c8] = kHolder;
    m.d[kHolder + 0xd0] = 1;
    m.q[kHolder + 0xd8] = kP1;
    m.q[kP1] = kP2;
    m.q[kP2] = kList;
    m.q[kList + 0x48] = flags;
    return m;
}

}  // namespace

TEST_CASE("cloth: the paused bits are the ones main+0x14cb20 sets and main+0x2e7063c clears") {
    CHECK(CoopCloth::kPaused == 0x10400000000ull);
    CHECK(CoopCloth::kPaused == ((1ull << 34) | (1ull << 40)));
}

TEST_CASE("cloth: a copy's paused list (seen in game: 0x0000010400001001) runs, the game's own bits kept") {
    Mem m = WithCloth(0x0000010400001001ull);
    CHECK(CoopCloth::List(m.Reader(), kActor) == kList);
    CHECK(CoopCloth::Resume(m.Reader(), m.Writer(), kActor) == CoopCloth::Result::resumed);
    CHECK(m.q[kList + 0x48] == 0x1001ull);  // our own Link's value in the same run
    CHECK(CoopCloth::Resume(m.Reader(), m.Writer(), kActor) == CoopCloth::Result::running);
    CHECK(m.writes == 1);  // a running list is never written
}

TEST_CASE("cloth: our own Link's running list is left alone") {
    Mem m = WithCloth(0x1001ull);
    CHECK(CoopCloth::Resume(m.Reader(), m.Writer(), kActor) == CoopCloth::Result::running);
    CHECK(m.writes == 0);
}

TEST_CASE("cloth: only one of the two bits set still counts as paused and both are cleared") {
    Mem m = WithCloth(0x0000010000000001ull);
    CHECK(CoopCloth::Resume(m.Reader(), m.Writer(), kActor) == CoopCloth::Result::resumed);
    CHECK(m.q[kList + 0x48] == 0x1ull);
}

TEST_CASE("cloth: no cloth (a pack built --no-cloth, no holder, no list) is nothing to do") {
    Mem none;
    CHECK(CoopCloth::Resume(none.Reader(), none.Writer(), kActor) == CoopCloth::Result::none);
    CHECK(CoopCloth::Resume(none.Reader(), none.Writer(), 0) == CoopCloth::Result::none);
    Mem no_holder = WithCloth(0x10400000001ull);
    no_holder.q[kSet + 0x1c8] = 0;
    CHECK(CoopCloth::Resume(no_holder.Reader(), no_holder.Writer(), kActor) == CoopCloth::Result::none);
    Mem zero_count = WithCloth(0x10400000001ull);
    zero_count.d[kHolder + 0xd0] = 0;
    CHECK(CoopCloth::Resume(zero_count.Reader(), zero_count.Writer(), kActor) == CoopCloth::Result::none);
    CHECK(no_holder.writes + zero_count.writes == 0);
}

TEST_CASE("cloth: a failed write says so (checked again next frame)") {
    Mem m = WithCloth(0x10400001001ull);
    m.fail_write = true;
    CHECK(CoopCloth::Resume(m.Reader(), m.Writer(), kActor) == CoopCloth::Result::failed);
    CHECK(m.q[kList + 0x48] == 0x10400001001ull);
}
