// owner-trial-pick-camera-zoom-0152: the view held still under the Trial party's pause (lichii/hook/coop_hold_view.h).
#include <doctest/doctest.h>

#include <limits>

#include "coop_hold_view.h"

using namespace CoopHoldView;

namespace {

struct CamView {
    double eye[3];
    double target[3];
};
const CamView kPlayer{{10.0, 3.0, -4.0}, {10.0, 1.5, 0.0}};    // behind our Link
const CamView kArena{{0.0, 40.0, -60.0}, {0.0, 0.0, 0.0}};     // far over the arena

bool Same(const CamView& a, const CamView& b) {
    for (int i = 0; i < 3; ++i) {
        if (a.eye[i] != b.eye[i] || a.target[i] != b.target[i]) return false;
    }
    return true;
}
Out Step(Keeper& k, CamView& v, Mode mode, std::uint64_t now_ms) {
    return k.Step(v.eye, v.target, mode, now_ms);
}

}  // namespace

TEST_CASE("hold view: no hold: the game's view to the bit, nothing said") {
    Keeper k;
    for (std::uint64_t t = 0; t < 100; t += 16) {
        CamView v = t < 50 ? kPlayer : kArena;
        const CamView was = v;
        const Out out = Step(k, v, Mode::free, t);
        CHECK(!out.replaced);
        CHECK(out.line == Line::none);
        CHECK(Same(v, was));
    }
    CHECK(!k.Holding());
}

TEST_CASE("hold view: the game's camera leaves under our hold: the last view before it is shown") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    v = kArena;   // (the first frame of the hold already has the far view)
    Out out = Step(k, v, Mode::ours, 16);
    CHECK(out.replaced);
    CHECK(out.line == Line::on);
    CHECK(out.eye[0] == kPlayer.eye[0]);
    CHECK(Same(v, kPlayer));
    v = kArena;
    out = Step(k, v, Mode::ours, 32);
    CHECK(out.replaced);
    CHECK(out.line == Line::moved);   // (said once)
    CHECK(out.away_m > 30.0);
    CHECK(out.eye[1] == kArena.eye[1]);
    CHECK(Same(v, kPlayer));
    for (std::uint64_t t = 48; t < 5000; t += 16) {
        v = kArena;
        out = Step(k, v, Mode::ours, t);
        CHECK(out.replaced);
        CHECK(out.line == Line::none);
        CHECK(Same(v, kPlayer));
    }
}

TEST_CASE("hold view: let go: back to the game's view at once when it is back, no jump") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    v = kArena;
    Step(k, v, Mode::ours, 16);
    v = kArena;
    Step(k, v, Mode::ours, 32);
    v = kPlayer;   // (the hold let go, the game's camera back on the player in the same frame)
    const Out out = Step(k, v, Mode::free, 48);
    CHECK(!out.replaced);
    CHECK(out.line == Line::off);
    CHECK(out.away_m > 30.0);
    CHECK(out.back_m == 0.0);
    CHECK(out.held_ms == 32);
    CHECK(!k.Holding());
}

TEST_CASE("hold view: let go with the game's view still away: held until it is back, kTailMs at most") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    v = kArena;
    Step(k, v, Mode::ours, 16);
    v = kArena;
    Out out = Step(k, v, Mode::free, 100);
    CHECK(out.replaced);
    CHECK(Same(v, kPlayer));
    SUBCASE("it comes back") {
        v = kPlayer;
        v.eye[0] += 0.01;
        out = Step(k, v, Mode::free, 116);
        CHECK(!out.replaced);
        CHECK(out.line == Line::off);
        CHECK(out.back_m < kMovedM);
    }
    SUBCASE("it never does") {
        v = kArena;
        out = Step(k, v, Mode::free, 100 + kTailMs - 1);
        CHECK(out.replaced);
        v = kArena;
        const CamView was = v;
        out = Step(k, v, Mode::free, 100 + kTailMs);
        CHECK(!out.replaced);
        CHECK(out.line == Line::off);
        CHECK(out.back_m > 30.0);
        CHECK(Same(v, was));
    }
    SUBCASE("wanted again in the tail: the same held view goes on") {
        v = kArena;
        out = Step(k, v, Mode::ours, 116);
        CHECK(out.replaced);
        CHECK(out.line == Line::none);
        v = kArena;
        out = Step(k, v, Mode::free, 100 + kTailMs + 10);   // (the tail starts again at this let go)
        CHECK(out.replaced);
    }
}

TEST_CASE("hold view: the camera never moves under the hold: nothing changes on screen, the off line says 0") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    for (std::uint64_t t = 16; t < 200; t += 16) {
        v = kPlayer;
        const Out out = Step(k, v, Mode::ours, t);
        CHECK(out.line != Line::moved);
        CHECK(Same(v, kPlayer));
    }
    v = kPlayer;
    const Out out = Step(k, v, Mode::free, 200);
    CHECK(out.line == Line::off);
    CHECK(out.away_m == 0.0);
    CHECK(!out.replaced);
}

TEST_CASE("hold view: a view under a hold that is not ours is never the remembered one") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    for (std::uint64_t t = 16; t < 100; t += 16) {   // (a menu that stops the world: its capture covers this view)
        v = kArena;
        const CamView was = v;
        const Out out = Step(k, v, Mode::other, t);
        CHECK(!out.replaced);
        CHECK(Same(v, was));
    }
    v = kArena;   // (the menu shut, a player picks: our hold)
    const Out out = Step(k, v, Mode::ours, 100);
    CHECK(out.replaced);
    CHECK(Same(v, kPlayer));
}

TEST_CASE("hold view: no view seen before the hold, a dropped one, not a number") {
    Keeper k;
    CamView v = kArena;
    Out out = Step(k, v, Mode::ours, 0);
    CHECK(!out.replaced);   // (nothing to hold: the game's)
    CHECK(Same(v, kArena));
    v = kPlayer;
    Step(k, v, Mode::free, 16);
    k.Drop();               // (another view took a frame: the Customize page's, a watching player's)
    v = kArena;
    out = Step(k, v, Mode::ours, 32);
    CHECK(!out.replaced);
    CamView bad = kPlayer;
    bad.eye[1] = std::numeric_limits<double>::quiet_NaN();
    Step(k, bad, Mode::free, 48);   // (never remembered)
    v = kArena;
    out = Step(k, v, Mode::ours, 64);
    CHECK(!out.replaced);
    v = kPlayer;
    Step(k, v, Mode::free, 80);
    bad = kArena;
    bad.target[2] = std::numeric_limits<double>::infinity();
    out = Step(k, bad, Mode::ours, 96);   // (the game's view not a number under the hold: the held one all the same)
    CHECK(out.replaced);
    CHECK(Same(bad, kPlayer));
}

TEST_CASE("hold view: no view built for kGapMs, then our hold is gone: let go at once, no tail") {
    Keeper k;
    CamView v = kPlayer;
    Step(k, v, Mode::free, 0);
    v = kArena;
    CHECK(Step(k, v, Mode::ours, 16).replaced);
    SUBCASE("a load: the first view after it is the game's") {
        v = kArena;
        const CamView was = v;
        const Out out = Step(k, v, Mode::free, 16 + kGapMs + 1);
        CHECK(!out.replaced);
        CHECK(out.line == Line::off);
        CHECK(Same(v, was));
        CHECK(!k.Holding());
    }
    SUBCASE("a hitch with our hold still in: the held view goes on") {
        v = kArena;
        const Out out = Step(k, v, Mode::ours, 16 + kGapMs + 1);
        CHECK(out.replaced);
        CHECK(Same(v, kPlayer));
    }
    SUBCASE("a short gap: the tail as always") {
        v = kArena;
        const Out out = Step(k, v, Mode::free, 16 + kGapMs);
        CHECK(out.replaced);
    }
}
