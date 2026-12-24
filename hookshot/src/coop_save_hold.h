// SPDX-License-Identifier: GPL-3.0-or-later
//
// What holds an autosave our game has taken but not made (second-join-save, A300). A taken ask is one mark, bit 0 of
// the byte at state+5 (state = *(AutoSaveMgr+0x130)). The game's step main+0x6831b0 uses it up: it saves, drops the
// mark, or returns with the mark kept and looks again the next frame. This names what we can read of the last case, for
// the log. Every ask is watched, the game's own too. Read only. Offsets of main e0f3ccfaf50065ae.
//
// One input is Link's own: his frame step (main+0x6080c0) gives the manager his "safe to save here" flag, which
// main+0x60a41c makes from his work ([[actor+0x270]+0x358]). Not read here: that function's checks of the ground, of his
// place and of his animation. The places tell whether the flag still comes: his work's saved place follows him only while
// the flag is set, and the manager's place only while it is given on.
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace CoopSaveHold {

inline constexpr std::uint64_t kSystemList = 0x1f0;      // game system: -> the component list (main+0x6082c4)
inline constexpr std::uint64_t kListCount = 0x50;        // list: i32
inline constexpr std::uint64_t kListItems = 0x58;        // list: -> the components' pointers
inline constexpr std::uint64_t kMgrPlace = 0x17c;        // mgr: f32x3, the place Link gave last
inline constexpr std::uint64_t kStatePhase = 4;          // state+: u8, 0 idle, 1..6 the save's steps
inline constexpr std::uint64_t kStateFlags = 5;          // state+: u8, bit 0 the mark, bit 3 saving
inline constexpr std::uint64_t kMgrRun = 0x120;          // mgr: u32, not 0: main+0x6831b0 is not run
inline constexpr std::uint64_t kMgrSwitch = 0x124;       // mgr: u32, 0 normal
inline constexpr std::uint64_t kEventMgrA = 0x4c7e090;   // main+: -> -> the event manager main+0x6831b0 reads
inline constexpr std::uint64_t kEventMgrB = 0x4e94840;   // main+: -> the event manager main+0x60a41c reads
inline constexpr std::uint64_t kEventRunning = 0x68;     // event manager: u64, the running event
inline constexpr std::uint64_t kEventBits = 0xb8;        // event manager: u32, bit 14
inline constexpr std::uint64_t kEventName = 0xc0;        // event manager: -> text, not empty
inline constexpr std::uint64_t kBusyGot = 0x4c89098;     // main+: -> -> the object of kBusyBits
inline constexpr std::uint64_t kBusyBits = 0x2d8;        // u32, bits 0, 1, 2, 5
inline constexpr std::uint32_t kBusyMask = 0x27;
inline constexpr std::uint64_t kWorkFlags20 = 0x20;      // Link's work: 16 bytes, +0x21 bit 1, +0x2b bit 5, +0x2c bit 19
inline constexpr std::uint64_t kWorkState = 0x13d0;      // u32
inline constexpr std::uint64_t kWorkTimer = 0x15d4;      // float, above 0
inline constexpr std::uint64_t kWorkPlace = 0x18a4;      // f32x3, his last safe place
inline constexpr std::uint64_t kWorkSafe = 0x18b0;       // u8, his flag, cleared once given to the manager
inline constexpr std::uint64_t kWorkBits1c = 0x1c34;     // u32
inline constexpr std::uint64_t kWorkLate = 0x1c44;       // u8, bit 0

struct Seen {
    std::uint8_t phase = 0, flags = 0;
    std::uint32_t run = 0, sw = 0;
    std::uint64_t event_a = 0, event_b = 0;
    std::string event_name;
    std::uint32_t event_bits = 0, busy = 0;
    bool link = false;   // Link's work was read
    std::uint8_t work21 = 0, work2b = 0, late = 0, safe = 0;
    std::uint32_t work2c = 0, state = 0, bits1c = 0;
    float timer = 0.0f;
    std::array<float, 3> place{}, safe_place{}, mgr_place{};   // Link now, his last safe place, the manager's
};

// The same place, but for a frame's walk (the places are not read in the frame that wrote them).
inline bool Near(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z < 1.0f;
}

inline bool Marked(const Seen& s) { return (s.flags & 1) != 0; }

// The holders seen, in words, joined with "; ". Never empty.
inline std::string HeldBy(const Seen& s) {
    std::string out;
    const auto add = [&](const char* what) {
        if (!out.empty()) out += "; ";
        out += what;
    };
    if (s.run != 0 || s.sw != 0) add("the manager is in another step");
    if (s.phase != 0) add("a save's steps are not finished");
    if (s.event_a != 0) add("an event counts as running (the save step's look)");
    if (!s.event_name.empty()) add("an event is still named (the save step's look)");
    if (s.event_b != 0) add("an event counts as running (Link's look)");
    if ((s.event_bits & 0x4000) != 0) add("the event manager's bit 14 (Link's look)");
    if ((s.busy & kBusyMask) != 0) add("the game's busy bits");
    if (!s.link) {
        add("no Link");
    } else {
        if ((s.work21 & 2) != 0) add("Link +0x21 bit 1");
        if ((s.work2b & 0x20) != 0) add("Link +0x2b bit 5");
        if ((s.work2c & 0x80000) != 0) add("Link +0x2c bit 19");
        if ((s.late & 1) != 0) add("Link +0x1c44 bit 0");
        if ((s.state & 0x1182a00) != 0) add("Link's state +0x13d0");
        if ((s.bits1c & 0xc8) != 0) add("Link +0x1c34");
        if (s.timer > 1.1920929e-07f) add("Link's timer +0x15d4");
    }
    if (s.link && !Near(s.safe_place, s.place)) add("Link's safe-to-save sign is off here");
    if (s.link && Near(s.safe_place, s.place) && !Near(s.mgr_place, s.place)) add("Link's safe-to-save sign is not given on");
    if (out.empty()) add("nothing we read");
    return out;
}

// One ask's hang: true once, when the mark has stood kHungUs without a break. Looked at once a second.
inline constexpr std::uint64_t kHungUs = 10'000'000;
class Watch {
public:
    enum class What { none, hung, used };   // used: a hang that was told is over
    What Step(std::uint64_t now_us, bool marked) {
        if (!marked) {
            const bool told = told_;
            *this = Watch{};
            return told ? What::used : What::none;
        }
        if (since_ == 0) since_ = now_us;
        if (told_ || now_us - since_ < kHungUs) return What::none;
        told_ = true;
        return What::hung;
    }

private:
    std::uint64_t since_ = 0;
    bool told_ = false;
};

}  // namespace CoopSaveHold
