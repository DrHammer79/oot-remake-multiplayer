// SPDX-License-Identifier: GPL-3.0-or-later
// fix-minimap-save-0140 (hookshot/src/coop_mapin_fallback.h): when the HUD minimap fallback runs the game's own MapIn
// routine. Once per load, only in force, only after 3 s at alpha 0 with the HUD up, never while an event runs, never
// when the game showed the minimap itself.
#include <doctest/doctest.h>

#include "coop_mapin_fallback.h"

#include <cstdint>

using CoopMapInFallback::Act;
using CoopMapInFallback::Gate;
using CoopMapInFallback::Input;

namespace {
Input Hidden(std::uint64_t now) {
    Input in;
    in.in_force = true;
    in.hud_up = true;
    in.readable = true;
    in.own = 0.0f;
    in.now = now;
    return in;
}
}  // namespace

TEST_CASE("mapin fallback: the game's MapIn routine (main+0x33dea80) after 3 s at alpha 0, once") {
    CHECK(CoopMapInFallback::kPlayMapIn == 0x33dea80);
    Gate g;
    CHECK(g.Step(Hidden(1000)) == Act::none);
    CHECK(g.Step(Hidden(3999)) == Act::none);
    CHECK(g.Step(Hidden(4000)) == Act::play);
    CHECK(g.Done());
    CHECK(g.Step(Hidden(9000)) == Act::none);   // once per load
    g.Reset();
    CHECK_FALSE(g.Done());
    CHECK(g.Step(Hidden(10000)) == Act::none);   // the next load waits again
    CHECK(g.Step(Hidden(13000)) == Act::play);
}

TEST_CASE("mapin fallback: solo, co-op idle and the option off never play (the idle path unchanged)") {
    Gate g;
    for (std::uint64_t t = 0; t < 20000; t += 100) {
        Input in = Hidden(t);
        in.in_force = false;
        CHECK(g.Step(in) == Act::none);
    }
    CHECK_FALSE(g.Done());
}

TEST_CASE("mapin fallback: while an event runs it waits, as the game does (main+0x3287c20)") {
    Gate g;
    Input in = Hidden(1000);
    CHECK(g.Step(in) == Act::none);
    in.now = 5000;
    in.event_runs = true;
    CHECK(g.Step(in) == Act::none);
    CHECK_FALSE(g.Done());
    in.now = 6000;
    in.event_runs = false;
    CHECK(g.Step(in) == Act::play);
}

TEST_CASE("mapin fallback: the game showed the minimap itself (New Game): nothing this load") {
    Gate g;
    Input in = Hidden(1000);
    in.own = 0.5f;
    CHECK(g.Step(in) == Act::none);
    CHECK(g.Done());
    CHECK(g.Step(Hidden(9000)) == Act::none);
}

TEST_CASE("mapin fallback: a menu or the map page restarts the 3 s, another HUD screen too") {
    Gate g;
    CHECK(g.Step(Hidden(1000)) == Act::none);
    Input menu = Hidden(3500);
    menu.hud_up = false;
    CHECK(g.Step(menu) == Act::none);
    CHECK(g.Step(Hidden(3600)) == Act::none);   // the wait starts again here
    CHECK(g.Step(Hidden(6599)) == Act::none);
    CHECK(g.Step(Hidden(6600)) == Act::play);
    Gate h;
    CHECK(h.Step(Hidden(1000)) == Act::none);
    h.Restart();
    CHECK(h.Step(Hidden(3500)) == Act::none);
    CHECK(h.Step(Hidden(6500)) == Act::play);
}

TEST_CASE("mapin fallback: an unreadable pane does nothing") {
    Gate g;
    Input in = Hidden(1000);
    in.readable = false;
    CHECK(g.Step(in) == Act::none);
    in.now = 9000;
    CHECK(g.Step(in) == Act::none);
    CHECK_FALSE(g.Done());
}
