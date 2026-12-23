// SPDX-License-Identifier: GPL-3.0-or-later
// fix-trial-powers-0152: how much room is left in the heap the game makes our actor copies in. The copies' slots went from
// 36 to 84 (lichii/hook/coop_spawn.h kSlots), so the log says the lowest free memory seen. LOG ONLY.
// Not the scene heap (coop_scene_heap_log.h): that one is taken whole by the placement manager and reads 0 KB in every play
// scene. Read from main 1.1.1 (build e0f3ccfaf50065ae), 2026-12-23:
// - requestCreateActorAsync main+0x372a70 takes the heap of the create argument (+0x90), else with argument byte +0x50 == 1
//   the manager's [+0x30], else the manager's [+0x28] (main+0x372cc8). Our creates (CoopPuppet::Director::Create) set
//   neither. A type's own heap ([type + 0x18], main+0x373064) goes first for the actor's instance; so the line also counts
//   how many of our live copies lie inside this heap: all of them = it is the right one.
// - [manager + 0x28] = "ActorInstanceHeap" (main+0x3adba0c..0x3adba58), of CoopSceneHeapLog's list class as the game makes
//   it (main+0x9bf710). Every heap: +0x20 its name. The list class: s32 +0xc0 the number of free blocks.
// The game makes and frees memory while this walks the list, so a walk counts only when its blocks are as many as the
// heap says before and after it. Pure: reads through the given ReadFn only. The caller gates the build.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "coop_scene_heap_log.h"

namespace CoopCopiesHeapLog {

using ReadFn = CoopSceneHeapLog::ReadFn;

inline constexpr std::uint64_t kInstanceHeap = 0x28;   // the actor manager -> "ActorInstanceHeap"
inline constexpr std::uint64_t kName = 0x20, kFreeCount = 0xc0;
inline constexpr int kTries = 4;
inline constexpr std::uint64_t kStepBytes = 256 * 1024;   // a new lowest is said from this much lower on (or 5 %)

struct Reading {
    CoopSceneHeapLog::Heap heap;
    std::string name;
    std::uint64_t vtable = 0;        // main+: the class (0: no heap)
    std::uint64_t start = 0;
    std::size_t copies = 0, inside = 0;   // our live copies; those of them in this heap
};

// `manager_slot`: the address that holds the actor manager (CoopPuppet::addr::kActorManagerPtr + main).
inline Reading Read(const ReadFn& read, std::uint64_t main_base, std::uint64_t manager_slot,
                    const std::vector<std::uint64_t>& copies) {
    Reading r;
    r.copies = copies.size();
    std::uint64_t manager = 0, heap = 0, vtable = 0, name = 0;
    if (main_base == 0 || !read(manager_slot, &manager, 8) || manager == 0 ||
        !read(manager + kInstanceHeap, &heap, 8) || heap == 0 || !read(heap, &vtable, 8)) {
        return r;
    }
    r.vtable = vtable - main_base;
    if (read(heap + kName, &name, 8) && name != 0) {
        for (char c = 0; r.name.size() < 40 && read(name + r.name.size(), &c, 1) && c > 0x20 && c < 0x7f;) {
            r.name += c;
        }
    }
    const bool list = r.vtable == CoopSceneHeapLog::kListVtable;
    for (int i = 0; i < kTries && !r.heap.ok; ++i) {
        std::int32_t before = 0, after = 0;
        if (list && !read(heap + kFreeCount, &before, 4)) return r;
        const CoopSceneHeapLog::Heap h = CoopSceneHeapLog::ReadHeap(read, main_base, heap);
        if (list && !read(heap + kFreeCount, &after, 4)) return r;
        if (h.ok && (!list || (before == after && h.blocks == static_cast<std::uint32_t>(before)))) r.heap = h;
    }
    if (r.heap.ok && read(heap + CoopSceneHeapLog::kStart, &r.start, 8)) {
        r.inside = static_cast<std::size_t>(std::count_if(copies.begin(), copies.end(), [&r](std::uint64_t a) {
            return a >= r.start && a - r.start < r.heap.size;
        }));
    }
    return r;
}

// The lowest reads since the last scene load.
class Watch {
public:
    // The line to log: the first read after a load, a lowest free memory or lowest largest block a step under the one said
    // last, and with `always` every read; else "". A heap that cannot be read is said once.
    std::string Sample(const Reading& r, bool always) {
        std::lock_guard lock(mutex_);
        if (!r.heap.ok) {
            // (a list class: the game was busy in it, the next read answers)
            if (r.vtable == 0 || r.vtable == CoopSceneHeapLog::kListVtable || unread_said_) return {};
            unread_said_ = true;
            return "copies' heap \"" + r.name + "\" not read (class main+" + Hex(r.vtable) + ")";
        }
        const bool first = !has_;
        if (first || r.heap.free < free_) {
            free_ = r.heap.free;
            free_copies_ = r.copies;
        }
        if (first || r.heap.largest < largest_) {
            largest_ = r.heap.largest;
        }
        most_copies_ = first ? r.copies : std::max(most_copies_, r.copies);
        has_ = true;
        if (!first && !always && !Lower(free_, said_free_) && !Lower(largest_, said_largest_)) return {};
        said_free_ = free_;
        said_largest_ = largest_;
        const auto kb = [](std::uint64_t b) { return std::to_string(b / 1024) + " KB"; };
        return "copies' heap \"" + r.name + "\" free " + kb(r.heap.free) + ", largest block " + kb(r.heap.largest) + " of " +
               kb(r.heap.size) + ", " + std::to_string(r.copies) + " live copies (" + std::to_string(r.inside) +
               " in it); since the load: lowest free " + kb(free_) + " with " + std::to_string(free_copies_) +
               " copies, lowest largest block " + kb(largest_) + ", most copies " + std::to_string(most_copies_);
    }
    void NewLoad() {
        std::lock_guard lock(mutex_);
        has_ = false;
    }

private:
    static bool Lower(std::uint64_t now, std::uint64_t said) {
        return now < said && said - now >= std::max(kStepBytes, said / 20);
    }
    static std::string Hex(std::uint64_t v) {
        std::string s;
        do {
            s.insert(s.begin(), "0123456789abcdef"[v & 15]);
        } while ((v >>= 4) != 0);
        return "0x" + s;
    }
    std::mutex mutex_;
    bool has_ = false, unread_said_ = false;
    std::uint64_t free_ = 0, largest_ = 0, said_free_ = 0, said_largest_ = 0;
    std::size_t free_copies_ = 0, most_copies_ = 0;
};
inline Watch& TheWatch() {
    static Watch watch;
    return watch;
}

}  // namespace CoopCopiesHeapLog
