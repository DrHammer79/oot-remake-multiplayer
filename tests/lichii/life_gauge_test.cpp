// SPDX-License-Identifier: GPL-3.0-or-later
// CoopLifeGauge (row 238, hearts-238-01112-2): when to ask the game's own heart and magic gauge refresh after co-op
// wrote life, max life or magic. The refresh itself is a game call (coop_hook.cpp, AddLifeGaugeCaller).
#include <doctest/doctest.h>

#include "coop_life_gauge.h"

using CoopLifeGauge::kDelayMs;
using CoopLifeGauge::kMostWaitMs;

TEST_CASE("life gauge: the flags it shows are life, max life and magic only") {
    CHECK(CoopLifeGauge::Shown(0xfbe01da1u));  // PlayerStatus.MaxLife
    CHECK(CoopLifeGauge::Shown(0x31ab5580u));  // PlayerStatus.Life
    CHECK(CoopLifeGauge::Shown(0x12d63a97u));  // PlayerStatus.MPMax
    CHECK(CoopLifeGauge::Shown(0x76b18200u));  // PlayerStatus.MP
    CHECK_FALSE(CoopLifeGauge::Shown(0xe753508bu));  // a capacity (bombs)
    CHECK_FALSE(CoopLifeGauge::Shown(0u));
}

TEST_CASE("life gauge: asked once, a moment after the last write") {
    CoopLifeGauge::Refresher r;
    r.SetInPlay(true);
    CHECK_FALSE(r.Due(100));  // nothing wanted
    r.Want(100);
    CHECK_FALSE(r.Due(100 + kDelayMs - 1));  // the setter's queue and Link's write-back first
    r.Want(200);                             // a later write moves it
    CHECK_FALSE(r.Due(100 + kDelayMs));
    CHECK(r.Due(200 + kDelayMs));
    CHECK_FALSE(r.Due(5000));  // once
}

TEST_CASE("life gauge: off play (the title, a load) it waits until Link is back") {
    CoopLifeGauge::Refresher r;
    r.Want(100);
    CHECK_FALSE(r.Due(1000));
    r.SetInPlay(true);
    CHECK(r.Due(1000));
}

TEST_CASE("life gauge: it waits for MaxLife and our Link's max to agree, but not for ever") {
    CoopLifeGauge::Refresher r;
    r.SetInPlay(true);
    r.SetSettled(false);  // the flag lowered, Link not yet (or the other way)
    r.Want(100);
    CHECK_FALSE(r.Due(100 + kDelayMs));
    r.SetSettled(true);  // the walk lowered Link
    CHECK(r.Due(100 + kDelayMs + 16));
    r.SetSettled(false);  // they never agree (a hold the game undoes): asked anyway after the longest wait
    r.Want(10000);
    CHECK_FALSE(r.Due(10000 + kMostWaitMs - 1));
    CHECK(r.Due(10000 + kMostWaitMs));
}

TEST_CASE("life gauge: writes without end do not hold the refresh off past the longest wait") {
    CoopLifeGauge::Refresher r;
    r.SetInPlay(true);
    std::uint64_t now = 1000;
    bool asked = false;
    for (; now < 1000 + 2 * kMostWaitMs && !asked; now += 16) {
        r.Want(now);  // a write every frame (a hold the game keeps putting back)
        asked = r.Due(now);
    }
    CHECK(asked);
    CHECK(now <= 1000 + kMostWaitMs + 16);
}

// design-magic-flash: the game's refresh action run whole (start half, then the update half each frame).
namespace {
using Runner = CoopLifeGauge::Runner;
using Call = Runner::Call;
using Event = Runner::Event;
constexpr std::uint64_t kHud = 0x1000, kHearts = 0x2000, kMagic = 0x3000;

// One start half on a frame where the refresh is due: find, hearts refresh, magic refresh.
void Start(Runner& r, std::uint64_t magic = kMagic) {
    REQUIRE(r.Frame(true, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, magic) == Call::kHeartsStart);
    CHECK(r.Hearts() == kHearts);
    if (magic != 0) {
        REQUIRE(r.Returned(0) == Call::kMagicStart);
        CHECK(r.Magic() == kMagic);
    }
    REQUIRE(r.Returned(0) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kStarted);
}
}  // namespace

TEST_CASE("life gauge runner: start, hearts steps until true, then the magic step until true, then idle") {
    Runner r;
    CHECK(r.Idle());
    CHECK(r.Frame(false, true) == Call::kNone);  // nothing wanted
    Start(r);
    CHECK_FALSE(r.Idle());
    for (int frame = 0; frame < 3; ++frame) {  // the hearts' part not ended yet
        REQUIRE(r.Frame(false, true) == Call::kFind);
        REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
        CHECK(r.Returned(0) == Call::kNone);
        CHECK(r.TakeEvent() == Event::kNone);
    }
    // Hearts ended: the magic step in the same frame, as the game does.
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);
    CHECK(r.Returned(0) == Call::kNone);  // the gauge not at its value yet
    // The next frame: hearts again (the game calls it every frame), then the magic step ends it.
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(0x101) == Call::kMagicStep);  // bit 0 only
    CHECK(r.Returned(1) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kEnded);
    CHECK(r.HeartsFrames() == 5);
    CHECK(r.MagicFrames() == 2);
    CHECK(r.Idle());
    CHECK(r.Frame(false, true) == Call::kNone);  // nothing more
}

TEST_CASE("life gauge runner: no magic gauge (no meter yet): hearts only, ends with the hearts step") {
    Runner r;
    Start(r, 0);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, 0) == Call::kHeartsStep);
    CHECK(r.Returned(1) == Call::kNone);  // never a magic call on gauge 0
    CHECK(r.TakeEvent() == Event::kEnded);
    CHECK(r.Idle());
}

TEST_CASE("life gauge runner: no HUD or no heart gauge: nothing called") {
    Runner r;
    REQUIRE(r.Frame(true, true) == Call::kFind);
    CHECK(r.Found(0, 0, 0) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kNoGauge);
    CHECK(r.Idle());
    REQUIRE(r.Frame(true, true) == Call::kFind);
    CHECK(r.Found(kHud, 0, kMagic) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kNoGauge);
}

TEST_CASE("life gauge runner: a want while stepping runs the start half again, then still ends") {
    Runner r;
    Start(r);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(0) == Call::kNone);
    Start(r);  // a new co-op write: the start half again
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);
    CHECK(r.Returned(1) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kEnded);
    CHECK(r.HeartsFrames() == 1);  // counted from the last start
    CHECK(r.Idle());
}

TEST_CASE("life gauge runner: off play it waits, then steps on") {
    Runner r;
    Start(r);
    CHECK(r.Frame(false, false) == Call::kNone);  // a menu, a load: no call, not dropped
    CHECK_FALSE(r.Idle());
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);
    CHECK(r.Returned(1) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kEnded);
}

TEST_CASE("life gauge runner: a want off play starts once back in play") {
    Runner r;
    CHECK(r.Frame(true, false) == Call::kNone);
    CHECK_FALSE(r.Idle());
    Start(r);  // due again or not, the start half runs once in play
    CHECK(r.Frame(false, true) == Call::kFind);
}

TEST_CASE("life gauge runner: the HUD or a gauge changed between frames (scene load): idle without a call") {
    for (int which = 0; which < 4; ++which) {
        Runner r;
        Start(r);
        REQUIRE(r.Frame(false, true) == Call::kFind);
        const std::uint64_t hud = which == 0 ? 0 : which == 1 ? kHud + 8 : kHud;
        const std::uint64_t hearts = which == 2 ? kHearts + 8 : kHearts;
        const std::uint64_t magic = which == 3 ? 0 : kMagic;
        CHECK(r.Found(hud, hearts, magic) == Call::kNone);
        CHECK(r.TakeEvent() == Event::kDropped);
        CHECK(r.Idle());
    }
}

TEST_CASE("life gauge runner: a frame whose calls ran out in the start half starts it again") {
    Runner r;
    REQUIRE(r.Frame(true, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    // CoopSvc::kCallsPerFrame ran out: no result; the next frame asks again.
    CHECK(r.Frame(false, true) == Call::kFind);
    CHECK(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
}

TEST_CASE("life gauge runner: a frame whose calls ran out while stepping just steps on") {
    Runner r;
    Start(r);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);  // ran out before the magic step's result
    CHECK(r.Frame(false, true) == Call::kFind);
    CHECK(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);  // not the start half again
}

TEST_CASE("life gauge runner: a hearts step that never ends stops at the cap") {
    Runner r;
    Start(r);
    for (int frame = 0; frame < Runner::kMostStepFrames; ++frame) {
        REQUIRE(r.Frame(false, true) == Call::kFind);
        REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
        REQUIRE(r.Returned(0) == Call::kNone);
    }
    REQUIRE(r.Frame(false, true) == Call::kFind);
    CHECK(r.Found(kHud, kHearts, kMagic) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kCapped);
    CHECK(r.Idle());
}

// design-form-damage D1 step 4 (D15): while a form is on the heart gauge's own words carry the form's pair, written as
// the game's refresh (f_71033bc100, its at-once path) writes them, only when they differ.
TEST_CASE("life gauge: form damage D1: the form's pair written as the refresh writes it, only when it differs") {
    using CoopLifeGauge::FormPair;
    using CoopLifeGauge::FormWords;
    using CoopLifeGauge::GaugeWords;
    CHECK(CoopLifeGauge::addr::kGaugeShownLife == 1872);
    CHECK(CoopLifeGauge::addr::kGaugeLife == 1876);
    CHECK(CoopLifeGauge::addr::kGaugeShownMax == 1880);
    CHECK(CoopLifeGauge::addr::kGaugeMax == 1884);
    CHECK(CoopLifeGauge::addr::kGaugeFlags == 1920);
    GaugeWords link;  // Link's 3 hearts on the gauge, flag bits 0x10 and 0x100 set
    link.life = 12;
    link.max = 12;
    link.shown_life = 12.0f;
    link.shown_max = 12.0f;
    link.flags = 0x0110;
    const auto w = FormWords(link, FormPair{2, 2});  // a Stalchild: half a heart
    REQUIRE(w);
    CHECK(w->life == 2);
    CHECK(w->max == 2);
    CHECK(w->shown_life == 2.0f);
    CHECK(w->shown_max == 2.0f);
    CHECK(w->flags == 0x0121);  // 0x30 cleared, 0x21 set, the rest kept
    CHECK_FALSE(FormWords(*w, FormPair{2, 2}));  // already shown: nothing written
    GaugeWords hit = *w;
    CHECK(FormWords(hit, FormPair{1, 2}));  // the form lost life: written again
    GaugeWords refreshed = *w;  // the game's own refresh ran (a heart pickup): Link's pair back
    refreshed.life = 12;
    refreshed.max = 12;
    CHECK(FormWords(refreshed, FormPair{2, 2}));
    GaugeWords max_only = *w;  // only the max differs
    max_only.max = 12;
    CHECK(FormWords(max_only, FormPair{2, 2}));
}

TEST_CASE("life gauge: form damage D1: the form's pair handed over, the refresh asked once at its end") {
    CoopLifeGauge::FormGauge g;
    CHECK_FALSE(g.Pair());
    CHECK_FALSE(g.Set(std::nullopt));  // no form, none before: nothing to give back
    CHECK_FALSE(g.Set(CoopLifeGauge::FormPair{18, 18}));
    REQUIRE(g.Pair());
    CHECK(g.Pair()->life == 18);
    CHECK_FALSE(g.Set(CoopLifeGauge::FormPair{16, 18}));
    CHECK(g.Set(std::nullopt));        // the form ended: the refresh once (Link's hearts back)
    CHECK_FALSE(g.Set(std::nullopt));  // once
    CHECK_FALSE(g.Pair());
}

// design-fix-496 G1/G2 (row 496): patch 0074's intake hooks take the form's pair from FormGauge::Intake; only site 1's
// first call (the per-frame update, SeeUpdate) turns the run-time switch on, never a refresh site's (no hook: Hooked()
// false, so no pair is ever published and Link's hearts stay).
TEST_CASE("life gauge: fix-496: the intake hook gets the form's pair while one is on, Link's untouched otherwise") {
    CoopLifeGauge::FormGauge g;
    CHECK_FALSE(g.Hooked());  // the Lichii emulator / an older Hookshot: never called
    std::int32_t life = 12, max = 16;
    CHECK_FALSE(g.Intake(&life, &max));  // a refresh site (18), no form: Link's pair goes in untouched
    CHECK(life == 12);
    CHECK(max == 16);
    CHECK_FALSE(g.Hooked());  // a refresh call never turns it on
    CHECK(g.SeeUpdate());     // site 1 (17): on, logged once
    CHECK_FALSE(g.SeeUpdate());
    CHECK(g.Hooked());  // the forms caller may publish a pair now
    g.Set(CoopLifeGauge::FormPair{9, 9});  // a Wolfos: 2 and a quarter hearts
    CHECK(g.Intake(&life, &max));          // the first substituted call of the form (one log line)
    CHECK(life == 9);
    CHECK(max == 9);
    life = 12;
    max = 16;
    CHECK_FALSE(g.Intake(&life, &max));  // later calls: substituted, not logged again
    CHECK(life == 9);
    CHECK(max == 9);
    g.Set(CoopLifeGauge::FormPair{7, 9});  // a hit: the next intake hands the lower life to the game's own drain
    CHECK_FALSE(g.Intake(&life, &max));
    CHECK(life == 7);
    CHECK(g.Set(std::nullopt));  // the form ended
    life = 12;
    max = 16;
    CHECK_FALSE(g.Intake(&life, &max));  // Link's pair again
    CHECK(life == 12);
    CHECK(max == 16);
    CHECK_FALSE(g.Intake(nullptr, &max));
    g.Set(CoopLifeGauge::FormPair{2, 2});  // the next form logs its first call again
    CHECK(g.Intake(&life, &max));
}

// G3: at once at both ends; the end owes ONE write of Link's pair, cancelled by a new form.
TEST_CASE("life gauge: fix-496: a form's end owes one at-once write of Link's pair") {
    CoopLifeGauge::FormGauge g;
    CHECK_FALSE(g.EndPending());
    g.Set(CoopLifeGauge::FormPair{9, 9});
    CHECK_FALSE(g.EndPending());
    CHECK(g.Set(std::nullopt));
    CHECK(g.EndPending());
    CHECK(g.TakeEnd());
    CHECK_FALSE(g.TakeEnd());  // once
    g.Set(CoopLifeGauge::FormPair{9, 9});
    g.Set(std::nullopt);
    g.Set(CoopLifeGauge::FormPair{34, 34});  // a new form before the end was written: no Link write
    CHECK_FALSE(g.EndPending());
}

TEST_CASE("life gauge: fix-496: at-once words also when only the shown floats differ (a drain the update began)") {
    using CoopLifeGauge::AtOnceWords;
    CoopLifeGauge::GaugeWords w;
    w.life = 9;
    w.max = 9;
    w.shown_life = 9.0f;
    w.shown_max = 9.0f;
    w.flags = 0x0110;
    CHECK_FALSE(AtOnceWords(w, {9, 9}));
    CoopLifeGauge::GaugeWords draining = w;  // the update took the form's 9 in first: shown still Link's 12
    draining.shown_life = 12.0f;
    draining.shown_max = 16.0f;
    CHECK_FALSE(CoopLifeGauge::FormWords(draining, {9, 9}));  // life and max match: FormWords sees nothing
    const auto at = AtOnceWords(draining, {9, 9});
    REQUIRE(at);
    CHECK(at->shown_life == 9.0f);
    CHECK(at->shown_max == 9.0f);
    CHECK(at->flags == 0x0121);
}

namespace {
CoopLifeGauge::GaugeWords Words(std::int32_t life, std::int32_t max) {
    CoopLifeGauge::GaugeWords w;
    w.life = life;
    w.max = max;
    w.shown_life = static_cast<float>(life);
    w.shown_max = static_cast<float>(max);
    return w;
}
}  // namespace

TEST_CASE("life gauge: fix-496: the caller writes at a start and a max change, never for a hit") {
    using W = CoopLifeGauge::FormGaugeSteps::Write;
    CoopLifeGauge::FormGaugeSteps s;
    CHECK(s.Decide(Words(12, 16), {9, 9}) == W::kAtOnce);  // the form starts: its pair at once
    for (int i = 0; i < 10; ++i) CHECK(s.Decide(Words(9, 9), {9, 9}) == W::kNone);
    // A hit: the form's life drops; the gauge still holds 9 until the game's update takes the 7 in (patch 0074).
    CHECK(s.Decide(Words(9, 9), {7, 9}) == W::kNone);
    CHECK(s.Decide(Words(9, 9), {7, 9}) == W::kNone);
    CHECK(s.Decide(Words(7, 9), {7, 9}) == W::kNone);  // the game wrote it (and drains the shown life itself)
    for (int i = 0; i < 10; ++i) CHECK(s.Decide(Words(7, 9), {7, 9}) == W::kNone);
    CHECK(s.Heals() == 0);
    CHECK(s.Decide(Words(7, 9), {7, 12}) == W::kAtOnce);  // a max change: at once
    CHECK(s.Decide(Words(7, 12), {7, 12}) == W::kNone);
    s.Reset();                                             // the form ended
    CHECK(s.Decide(Words(16, 16), {2, 2}) == W::kAtOnce);  // the next form's start
}

TEST_CASE("life gauge: fix-496: a gauge another intake keeps on Link's pair is healed after it settles, then STILL FOUGHT once") {
    using W = CoopLifeGauge::FormGaugeSteps::Write;
    CoopLifeGauge::FormGaugeSteps s;
    CHECK(s.Decide(Words(12, 16), {9, 9}) == W::kAtOnce);
    int heals = 0, fought = 0;
    for (int i = 0; i < 40; ++i) {
        const W w = s.Decide(Words(12, 16), {9, 9});  // something writes Link's pair back every frame
        if (w == W::kSelfHeal) ++heals;
        if (s.TakeFought()) ++fought;
        if (i < CoopLifeGauge::FormGaugeSteps::kSettleFrames - 1) CHECK(w == W::kNone);
    }
    CHECK(heals > CoopLifeGauge::FormGaugeSteps::kFoughtWrites);
    CHECK(fought == 1);
    s.Reset();
    CHECK(s.Heals() == 0);
}

// owner5b U5 (symptom 7): the magic gauge's half only for a co-op write of a magic flag.
TEST_CASE("life gauge: the refresh says whether a magic flag was written") {
    CoopLifeGauge::Refresher r;
    r.SetInPlay(true);
    r.Want(100, CoopLifeGauge::kLife);
    REQUIRE(r.Due(100 + kDelayMs));
    CHECK(r.DueMagic() == 0u);  // life only: the magic gauge is left alone
    r.Want(1000);               // Link's component / a form's end
    REQUIRE(r.Due(1000 + kDelayMs));
    CHECK(r.DueMagic() == 0u);
    r.Want(2000, CoopLifeGauge::kMP);
    r.Want(2010, CoopLifeGauge::kMaxLife);  // a later hearts write keeps the magic one
    CHECK_FALSE(r.Due(2000 + kDelayMs));
    REQUIRE(r.Due(2010 + kDelayMs));
    CHECK(r.DueMagic() == CoopLifeGauge::kMP);
    r.Want(3000, CoopLifeGauge::kMaxLife);  // handed on once
    REQUIRE(r.Due(3000 + kDelayMs));
    CHECK(r.DueMagic() == 0u);
    r.Want(4000, CoopLifeGauge::kMPMax);
    REQUIRE(r.Due(4000 + kDelayMs));
    CHECK(r.DueMagic() == CoopLifeGauge::kMPMax);
}

TEST_CASE("life gauge runner: a refresh for hearts only never calls the magic gauge") {
    Runner r;
    REQUIRE(r.Frame(true, true, false) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    CHECK_FALSE(r.UsesMagic());
    REQUIRE(r.Returned(0) == Call::kNone);  // no magic start: the start half done
    CHECK(r.TakeEvent() == Event::kStarted);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);  // the magic gauge is there and unchanged
    CHECK(r.Returned(1) == Call::kNone);                           // ends with the hearts step, no magic step
    CHECK(r.TakeEvent() == Event::kEnded);
    CHECK(r.MagicFrames() == 0);
    CHECK(r.Idle());
}

TEST_CASE("life gauge runner: a magic want while a hearts-only run steps starts again with the magic half") {
    Runner r;
    REQUIRE(r.Frame(true, true, false) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    REQUIRE(r.Returned(0) == Call::kNone);
    REQUIRE(r.Frame(true, true, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    CHECK(r.UsesMagic());
    REQUIRE(r.Returned(0) == Call::kMagicStart);
    REQUIRE(r.Returned(0) == Call::kNone);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);
    CHECK(r.Returned(1) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kEnded);
}

TEST_CASE("life gauge runner: a hearts-only want after the magic start keeps the magic step (it alone ends that mode)") {
    Runner r;
    Start(r);  // with the magic half
    REQUIRE(r.Frame(true, true, false) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    CHECK(r.UsesMagic());
    REQUIRE(r.Returned(0) == Call::kMagicStart);
    REQUIRE(r.Returned(0) == Call::kNone);
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStep);
    REQUIRE(r.Returned(1) == Call::kMagicStep);
    CHECK(r.Returned(1) == Call::kNone);
    CHECK(r.TakeEvent() == Event::kEnded);
    // The next run, for hearts only, has no magic half again.
    REQUIRE(r.Frame(true, true, false) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    CHECK_FALSE(r.UsesMagic());
}

TEST_CASE("life gauge runner: a magic want whose start ran out mid-frame keeps the magic half") {
    Runner r;
    REQUIRE(r.Frame(true, true, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    // the frame's calls ran out here: the start half again next frame, still with magic
    REQUIRE(r.Frame(false, true) == Call::kFind);
    REQUIRE(r.Found(kHud, kHearts, kMagic) == Call::kHeartsStart);
    CHECK(r.Returned(0) == Call::kMagicStart);
}

TEST_CASE("life gauge: the magic watch says each change, then only bounces") {
    CoopLifeGauge::MagicWatch w;
    const auto first = w.See(240, 480, 1000);
    REQUIRE(first);
    CHECK(*first == "magic: MP 240 of 480 (first reading)");
    CHECK_FALSE(w.See(240, 480, 1016));  // unchanged: nothing
    const auto spent = w.See(228, 480, 2000);
    REQUIRE(spent);
    CHECK(*spent == "magic: MP 240 of 480 -> 228 of 480 (change 1)");
    // A value fought over: 4 changes inside one second is a bounce, said once that second.
    CHECK(w.See(240, 480, 5000));
    CHECK(w.See(228, 480, 5016));
    CHECK(w.See(240, 480, 5032));
    const auto bounce = w.See(228, 480, 5048);
    REQUIRE(bounce);
    CHECK(bounce->find("magic: BOUNCING: 4 changes in 1 s") == 0);
    const auto again = w.See(240, 480, 5064);  // the same second: a plain change line, not a second bounce
    REQUIRE(again);
    CHECK(again->find("BOUNCING") == std::string::npos);
    // After kChangeLines plain lines only bounces are said.
    for (int i = 0; i < CoopLifeGauge::MagicWatch::kChangeLines; ++i) w.See(i, 480, 100000 + 2000 * i);
    CHECK_FALSE(w.See(1, 480, 900000));
}
