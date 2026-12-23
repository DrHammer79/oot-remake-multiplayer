// SPDX-License-Identifier: GPL-3.0-or-later
// design-joint-budget-0153 phase 0: how full the game's physics constraint tables are ("joints": every ragdoll joint takes
// slots there), read for one log line at each scene load's start and end and once a minute.
// Read from main 1.1.1 (build e0f3ccfaf50065ae), 2026-12-22:
// - main+kPhysicsSlot is a GOT slot -> a global -> the physics system; [system+0xc0] holds the two worlds' wrappers at
//   +0xc8 (type 0) and +0xd0 (type 1) (main+0x1113144, main+0x11131b8 store them; main+0x28198..0x281a4 reads
//   [[slot]] -> +0xc0 -> +0xc8 + 8 x type -> +0xe0).
// - [wrapper+0xe0] = the Havok world (main+0xf36584); [world+0xb78] = its constraint manager (main+0xf39cac), whose first
//   word is the world again (main+0x1913a44): checked here, so a wrong chain gives no line.
// - The manager's slot list is at +8: +0xe8 slots in use (main+0x1917254: +1 when one is taken; main+0x1917f9c: -1 when
//   one is given back), +0xec the highest slot ever taken (-1: none; it only grows), +0xf0 the capacity (3584, set once
//   at the world's creation, main+0x1913c80). A new constraint asks "free list empty and list at capacity" first
//   (main+0x17c2640..0x17c265c).
// Pure: reads through the given ReadFn only (no lock taken, no game call, no write). Build e0f3ccfa only: the caller gates.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace CoopJointLog {

using ReadFn = std::function<bool(std::uint64_t, void*, std::size_t)>;

inline constexpr std::uint64_t kPhysicsSlot = 0x4c7df00;   // main+: GOT slot -> the global -> the physics system
inline constexpr std::uint64_t kWorldsOffset = 0xc0;       // system -> the object that holds the worlds' wrappers
inline constexpr std::uint64_t kWrapperOffset = 0xc8;      // that object -> wrapper of world 0; world 1's is the next word
inline constexpr std::uint64_t kHavokOffset = 0xe0;        // wrapper -> the Havok world
inline constexpr std::uint64_t kManagerOffset = 0xb78;     // Havok world -> its constraint manager
inline constexpr std::uint64_t kUsedOffset = 0xe8;         // manager: slots in use
inline constexpr std::uint64_t kHighestOffset = 0xec;      // manager: the highest slot ever taken, -1 none
inline constexpr std::uint64_t kCapacityOffset = 0xf0;     // manager: how many slots there are
inline constexpr std::uint32_t kMostCapacity = 0x10000;    // a bigger number is no capacity (a wrong read)

struct World {
    bool ok = false;             // false: a failed read or a value out of range: not said
    std::uint32_t used = 0;
    std::uint32_t capacity = 0;
    std::uint32_t most = 0;      // the most slots this world ever had in use, rounded up by its slot order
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
    const std::uint64_t system = ptr(ptr(main_base + kPhysicsSlot));
    const std::uint64_t worlds = system != 0 ? ptr(system + kWorldsOffset) : 0;
    if (worlds == 0) {
        return out;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::uint64_t wrapper = ptr(worlds + kWrapperOffset + 8 * i);
        const std::uint64_t world = wrapper != 0 ? ptr(wrapper + kHavokOffset) : 0;
        const std::uint64_t manager = world != 0 ? ptr(world + kManagerOffset) : 0;
        if (manager == 0 || ptr(manager) != world) {
            continue;
        }
        World w;
        std::int32_t highest = -1;
        if (!read(manager + kUsedOffset, &w.used, sizeof w.used) ||
            !read(manager + kHighestOffset, &highest, sizeof highest) ||
            !read(manager + kCapacityOffset, &w.capacity, sizeof w.capacity) || w.capacity == 0 ||
            w.capacity > kMostCapacity || w.used > w.capacity || highest < -1 ||
            highest >= static_cast<std::int32_t>(w.capacity)) {
            continue;
        }
        w.most = static_cast<std::uint32_t>(highest + 1);
        w.ok = true;
        out[i] = w;
    }
    return out;
}

// "constraints 812 of 3584, most 1024 (world 0); 3 of 3584, most 64 (world 1)"; "" when neither was read.
inline std::string Line(const Reading& r) {
    std::string out;
    for (std::size_t i = 0; i < r.size(); ++i) {
        if (!r[i].ok) {
            continue;
        }
        out += out.empty() ? "constraints " : "; ";
        out += std::to_string(r[i].used) + " of " + std::to_string(r[i].capacity) + ", most " +
               std::to_string(r[i].most) + " (world " + std::to_string(i) + ")";
    }
    return out;
}

// The marks said once a run each: our own budget (coop_joint_costs.h kJointBudget) and close to full.
inline constexpr std::array<std::uint32_t, 2> kMarks{2500, 3200};
class Marks {
public:
    // The lines due: "constraints passed 2500 of 3584 (world 0)", from the most a world ever had.
    std::vector<std::string> Passed(const Reading& r) {
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < r.size(); ++i) {
            for (std::size_t m = 0; m < kMarks.size(); ++m) {
                if (r[i].ok && r[i].most > kMarks[m] && !said_[i][m]) {
                    said_[i][m] = true;
                    lines.push_back("constraints passed " + std::to_string(kMarks[m]) + " of " +
                                    std::to_string(r[i].capacity) + " (world " + std::to_string(i) + ")");
                }
            }
        }
        return lines;
    }

private:
    std::array<std::array<bool, kMarks.size()>, 2> said_{};
};

}  // namespace CoopJointLog
