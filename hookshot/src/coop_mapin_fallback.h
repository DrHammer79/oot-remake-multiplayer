// SPDX-License-Identifier: GPL-3.0-or-later
// fix-minimap-save-0140: when the HUD minimap's MapIn is played by the fallback (coop_map_page.cpp MapInFallback).
// Pure logic, unit-tested (tests/hookshot/mapin_fallback_test.cpp).
//
// The game shows the HUD minimap by playing UIMapMenuScreen's MapIn with main+0x33dea80 (x0 = the screen): MapIn
// (+0x2b0) played forward at speed 1, its frame count kept at +0x2e4, the screen's vtable +0x28 called with 2. It is
// run only from main+0x3287c20, once main+0x328a760 has armed it (byte +0x672 of its object) and while no event runs
// ([[main+0x4e94840]+0x68] null). The arming is done by main+0xe73910 (a UI screen's state 2). On the owner's Continue
// loads in co-op with "World never pauses" the arming never comes (owner test 0140-13: event session 0x0 at the 3 s
// mark, N_InOut_00 still at own alpha 0), while a New Game plays MapIn. The fallback before this (2f51fbc6a) only
// stopped MapIn at its last frame and wrote N_InOut_00's alpha: the game set that alpha back to 0 (game 1 probe #2)
// or the pane was never drawn (game 2), so no minimap. Now the fallback runs the game's own MapIn routine, as
// main+0x3287c20 would once armed, under the same rule: only while no event runs.
#pragma once

#include <cstdint>

namespace CoopMapInFallback {

constexpr std::uint64_t kPlayMapIn = 0x33dea80;   // main+: UIMapMenuScreen's MapIn play (x0 = the screen)
constexpr std::uint64_t kWaitMs = 3000;           // N_InOut_00 at own alpha 0 this long after the load
constexpr std::uint64_t kLookMs = 1000;           // the look after the play
constexpr std::uint64_t kEventGraceMs = 1000;     // no event this long after one before the play (review CHANGE 2)

struct Input {
    bool in_force = false;     // "World never pauses" in force (a session): else nothing (solo, co-op idle, option off)
    bool hud_up = false;       // the HUD runs, no menu, no map page, the minimap was found
    bool hud_class = false;    // the HUD screen's vtable is UIMapMenuScreen's (main+kHudVtable): the game casts it
                               // before main+0x33dea80; patch 0018 knows a screen by its address alone (#340)
    bool readable = false;     // N_InOut_00's own alpha was read (finite)
    float own = 0.0f;          // N_InOut_00's own alpha
    bool event_runs = false;   // the game's event session is set: the game would not play MapIn now
    std::uint64_t now = 0;     // ms
};

enum class Act { none, play };

class Gate {
public:
    // Once per frame. Act::play at most once per load (Reset at each load / new HUD screen).
    Act Step(const Input& in) {
        if (done_ || !in.in_force) return Act::none;
        if (!in.hud_up || !in.hud_class) {   // (another class at the HUD's address: not our screen)
            zero_since_ = 0;
            return Act::none;
        }
        if (!in.readable) return Act::none;
        if (in.own > 0.0f) {   // (the game showed it itself: nothing to do this load)
            done_ = true;
            return Act::none;
        }
        if (zero_since_ == 0) zero_since_ = in.now;
        if (in.event_runs) {   // (as the game: MapIn waits for the event's end)
            event_seen_ = true;
            event_last_ = in.now;
            return Act::none;
        }
        if (in.now - zero_since_ < kWaitMs) return Act::none;
        // After an event the game's own arming may play MapIn a few frames later (an entrance cutscene on a load):
        // wait kEventGraceMs with no event, so MapIn is not played twice (a restarted fade, a second vtable+0x28(2)).
        if (event_seen_ && in.now - event_last_ < kEventGraceMs) return Act::none;
        done_ = true;
        return Act::play;
    }
    void Reset() { *this = Gate{}; }
    void Restart() { zero_since_ = 0; }   // (another HUD screen: its own wait)
    bool Done() const { return done_; }
    std::uint64_t ZeroSince() const { return zero_since_; }

private:
    bool done_ = false;
    std::uint64_t zero_since_ = 0;
    bool event_seen_ = false;
    std::uint64_t event_last_ = 0;   // ms: the last frame an event ran
};

}  // namespace CoopMapInFallback
