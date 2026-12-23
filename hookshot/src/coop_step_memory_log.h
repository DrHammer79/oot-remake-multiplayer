// SPDX-License-Identifier: GPL-3.0-or-later
// fix-crash-havok-oom-0152 (rows 2282, 2281, 953): the game closed inside a physics step because the physics heap gave
// no memory. Row 2282's record ends in the step's block memory asking for one more 4 KB block (main+0x170a460, called
// from main+0x3a25118) and the heap's "Out of memory" (main+0x167d380). What filled the heap is not known: this reads
// how much block memory each physics world keeps, for one log line a minute and at each scene load, a warning when a
// world grows past the game's own limit, and the same line in the next crash record (coop_crash_note.h).
// Read from main 1.1.1 (build e0f3ccfaf50065ae), 2026-12-23:
// - the world's wrapper is found as coop_joint_log.h finds it; [wrapper+0x120] = that world's block memory, made at
//   main+0xf363fc with 1 MB and its vtable main+0x4c53c00 stored at main+0xf36410 (checked here: a wrong chain gives no
//   line), [+0x60] = 10 MB (the game's limit: past it the game is only told, main+0x3a250e4..0x3a25104) and [+0x64] =
//   1 MB (the least it grows by);
// - +0x40 = the 4 KB blocks it holds (main+0x3519d0: that x 4096 = its size), +0x50 = how many of them are free
//   (main+0x170a8b8: in use = (held - free) x 4096), +0x5c = the most bytes ever in use (main+0x170a8cc). It takes
//   every block from the physics heap one by one (main+0x170a51c..0x170a530) and never gives one back while the world
//   lives, so "held" only grows.
// Pure: reads through the given ReadFn only (no lock taken, no game call, no write). Build e0f3ccfa only: the caller gates.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "coop_joint_log.h"

namespace CoopStepMemoryLog {

using ReadFn = CoopJointLog::ReadFn;

inline constexpr std::uint64_t kBlocksOffset = 0x120;     // wrapper -> the world's block memory
inline constexpr std::uint64_t kVtable = 0x4c53c00;       // main+: the block memory's vtable
inline constexpr std::uint64_t kHeldOffset = 0x40;        // blocks held (int)
inline constexpr std::uint64_t kFreeOffset = 0x50;        // ... of which free (int)
inline constexpr std::uint64_t kMostOffset = 0x5c;        // the most bytes ever in use (int)
inline constexpr std::uint64_t kLimitOffset = 0x60;       // the game's limit in bytes (int)
inline constexpr std::uint32_t kBlockKb = 4;
inline constexpr std::int32_t kMostBlocks = 0x80000;      // 2 GB of blocks: more is a wrong read

struct World {
    bool ok = false;             // false: a failed read or a value out of range: not said
    std::uint32_t held_kb = 0;   // what the world took from the physics heap
    std::uint32_t used_kb = 0;   // ... of which in use now
    std::uint32_t most_kb = 0;   // the most ever in use
    std::uint32_t limit_kb = 0;  // the game's own limit
};
using Reading = std::array<World, 2>;

inline Reading Read(const ReadFn& read, std::uint64_t main_base) {
    Reading out{};
    const auto ptr = [&read](std::uint64_t at) {
        std::uint64_t v = 0;
        return at != 0 && read(at, &v, sizeof v) ? v : std::uint64_t{0};
    };
    if (main_base == 0) {
        return out;
    }
    const std::uint64_t system = ptr(ptr(main_base + CoopJointLog::kPhysicsSlot));
    const std::uint64_t worlds = system != 0 ? ptr(system + CoopJointLog::kWorldsOffset) : 0;
    if (worlds == 0) {
        return out;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::uint64_t wrapper = ptr(worlds + CoopJointLog::kWrapperOffset + 8 * i);
        const std::uint64_t blocks = wrapper != 0 ? ptr(wrapper + kBlocksOffset) : 0;
        if (blocks == 0 || ptr(blocks) != main_base + kVtable) {
            continue;
        }
        std::int32_t held = 0, free_blocks = 0, most = 0, limit = 0;
        if (!read(blocks + kHeldOffset, &held, sizeof held) || !read(blocks + kFreeOffset, &free_blocks, sizeof free_blocks) ||
            !read(blocks + kMostOffset, &most, sizeof most) || !read(blocks + kLimitOffset, &limit, sizeof limit) ||
            held < 0 || held > kMostBlocks || free_blocks < 0 || free_blocks > held || most < 0 || limit <= 0) {
            continue;
        }
        World w;
        w.held_kb = static_cast<std::uint32_t>(held) * kBlockKb;
        w.used_kb = static_cast<std::uint32_t>(held - free_blocks) * kBlockKb;
        w.most_kb = static_cast<std::uint32_t>(most) / 1024;
        w.limit_kb = static_cast<std::uint32_t>(limit) / 1024;
        w.ok = true;
        out[i] = w;
    }
    return out;
}

// "step memory 512 KB in use of 1024 KB held, most 900 KB, limit 10240 KB (world 0); ... (world 1)"; "" when neither
// was read.
inline std::string Line(const Reading& r) {
    std::string out;
    for (std::size_t i = 0; i < r.size(); ++i) {
        if (!r[i].ok) {
            continue;
        }
        out += out.empty() ? "step memory " : "; ";
        out += std::to_string(r[i].used_kb) + " KB in use of " + std::to_string(r[i].held_kb) + " KB held, most " +
               std::to_string(r[i].most_kb) + " KB, limit " + std::to_string(r[i].limit_kb) + " KB (world " +
               std::to_string(i) + ")";
    }
    return out;
}

// The warnings said once a run each: a world holds more than the game's limit, then 2, 4 and 8 times that.
inline constexpr std::array<std::uint32_t, 4> kTimes{1, 2, 4, 8};
class Marks {
public:
    // "step memory grew past 10240 KB: 11264 KB held, 11000 KB in use (world 0)"; the highest mark passed only.
    std::vector<std::string> Passed(const Reading& r) {
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < r.size(); ++i) {
            if (!r[i].ok) {
                continue;
            }
            std::uint64_t passed = 0;
            for (std::size_t m = 0; m < kTimes.size(); ++m) {
                const std::uint64_t mark = std::uint64_t{r[i].limit_kb} * kTimes[m];
                if (r[i].held_kb > mark && !said_[i][m]) {
                    said_[i][m] = true;
                    passed = mark;
                }
            }
            if (passed != 0) {
                lines.push_back("step memory grew past " + std::to_string(passed) + " KB: " +
                                std::to_string(r[i].held_kb) + " KB held, " + std::to_string(r[i].used_kb) +
                                " KB in use (world " + std::to_string(i) + ")");
            }
        }
        return lines;
    }

private:
    std::array<std::array<bool, kTimes.size()>, 2> said_{};
};

// The last line read, kept for the crash record's note: set off the frame (the minute line's thread, a scene load's
// reads), taken on the frame (CoopCrashNote::Frame).
class Last {
public:
    void Set(std::string line) {
        std::lock_guard lock(mutex_);
        line_ = std::move(line);
    }
    // "physics <line>\n", or "" before the first read. No ':': the crash record writes a note line with one (or a '/',
    // '\\', '@') as "redacted".
    std::string NoteLine() const {
        std::lock_guard lock(mutex_);
        return line_.empty() ? std::string() : "physics " + line_ + "\n";
    }

private:
    mutable std::mutex mutex_;
    std::string line_;
};
inline Last& TheLast() {
    static Last last;
    return last;
}

}  // namespace CoopStepMemoryLog
