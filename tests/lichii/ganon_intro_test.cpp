// fix-ganon-intro-guest-black-0152: the way out of Ganon's intro (lichii/hook/coop_ganon_intro.h).
#include <doctest/doctest.h>

#include "coop_ganon_intro.h"

using CoopGanonIntro::Did;
using CoopGanonIntro::kMaster;
using CoopGanonIntro::Look;
using CoopGanonIntro::Watch;

namespace {
Look Intro(std::optional<std::string_view> flag, std::optional<std::string_view> body, bool here = false) {
    Look l;
    l.runs = true;
    l.walk_read = true;
    l.here = here;
    l.flag = flag;
    l.body = body;
    return l;
}
struct Count {
    unsigned equips = 0, skips = 0, lines = 0;
    std::uint64_t first_equip = 0, first_skip = 0;
};
Count Run(Watch& w, const Look& l, std::uint64_t from, std::uint64_t to) {
    Count c;
    for (std::uint64_t t = from; t < to; t += Watch::kFrameMs) {
        const Did d = w.Step(l, t);
        if (d.equip && c.equips++ == 0) c.first_equip = t;
        if (d.skip && c.skips++ == 0) c.first_skip = t;
        c.lines += d.line.empty() ? 0u : 1u;
    }
    return c;
}
}  // namespace

TEST_CASE("ganon intro: the flag names the Master Sword, the body has another: the game's equip is asked (owner, two games)") {
    Watch w;
    const Count c = Run(w, Intro(kMaster, "Weapon_Sword_Kokiri"), 1'000, 11'000);
    CHECK(c.equips == 2);
    CHECK(c.first_equip == 1'000 + Watch::kSwordMs);
    CHECK(c.lines == 1);
    CHECK(c.skips == 0);
    // It holds: the flow goes on, takes the sword away (an empty flag) and makes him.
    CHECK(Run(w, Intro(kMaster, kMaster), 11'000, 12'000).equips == 0);
    CHECK(Run(w, Intro("", ""), 12'000, 20'000).equips == 0);
    CHECK_FALSE(w.Step(Intro("", "", true), 20'000).line.empty());
    const Count after = Run(w, Intro("", "", true), 20'100, 200'000);
    CHECK(after.equips + after.skips + after.lines == 0);
}

TEST_CASE("ganon intro: an empty body slot under the flag counts too, a swap on its way does not") {
    Watch w;
    CHECK(Run(w, Intro(kMaster, ""), 0, 1'500).equips == 0);
    CHECK(Run(w, Intro(kMaster, kMaster), 1'500, 2'000).equips == 0);
    CHECK(Run(w, Intro(kMaster, ""), 2'000, 3'900).equips == 0);
    CHECK(Run(w, Intro(kMaster, ""), 3'900, 4'100).equips == 1);
}

TEST_CASE("ganon intro: a normal one is left alone, however long his cutscene is") {
    Watch w;
    Count c = Run(w, Intro(kMaster, kMaster), 0, 3'000);
    CHECK(c.equips + c.skips + c.lines == 0);
    c = Run(w, Intro("", ""), 3'000, 25'000);
    CHECK(c.equips + c.skips + c.lines == 0);
    c = Run(w, Intro("", "", true), 25'000, 26'000);
    CHECK(c.lines == 0);
    c = Run(w, Intro("", ""), 26'000, 200'000);  // (off the walk in the cutscene: he was made)
    CHECK(c.equips + c.skips + c.lines == 0);
}

TEST_CASE("ganon intro: no Ganon after a minute, past the sword: the game's own skip, a few times") {
    Watch w;
    const Count c = Run(w, Intro("", ""), 0, 200'000);
    CHECK(c.first_skip == Watch::kOutMs);
    CHECK(c.skips == Watch::kOuts);
    CHECK(c.lines == Watch::kOuts);
}

TEST_CASE("ganon intro: never skipped in the sword's wait or with nothing read, and that is said once") {
    for (const int what : {0, 1, 2}) {
        CAPTURE(what);
        Look l = what == 2 ? Intro(std::nullopt, std::nullopt) : Intro(kMaster, "Weapon_Sword_Kokiri");
        if (what == 1) {
            l = Intro("", "");
            l.walk_read = false;
        }
        Watch w;
        const Count c = Run(w, l, 0, 200'000);
        CHECK(c.skips == 0);
        CHECK(c.lines == (what == 0 ? 2u : 1u));
    }
}

TEST_CASE("ganon intro: each run of it starts over") {
    Watch w;
    Run(w, Intro("", ""), 0, 59'000);
    w.Step({}, 59'000);
    CHECK(Run(w, Intro("", ""), 59'100, 100'000).skips == 0);
}

TEST_CASE("ganon intro: only its own time counts: a paused game, a menu and a slow PC are no stuck intro") {
    Watch w;
    CHECK(Run(w, Intro("", ""), 0, 5'000).skips == 0);
    // The whole game stood still for ten minutes (no frames), then goes on.
    CHECK(Run(w, Intro("", ""), 605'000, 650'000).skips == 0);
    // A menu that holds the world, frames going on.
    Look menu = Intro("", "");
    menu.still = true;
    CHECK(Run(w, menu, 650'000, 900'000).skips == 0);
    CHECK(Run(w, Intro("", ""), 900'000, 920'000).skips == 1);
    // 10 frames a second: twice the time.
    Watch slow;
    std::uint64_t first = 0;
    for (std::uint64_t t = 0; t < 200'000 && first == 0; t += 100) {
        if (slow.Step(Intro("", ""), t).skip) first = t;
    }
    CHECK(first == 2 * Watch::kOutMs);
}
