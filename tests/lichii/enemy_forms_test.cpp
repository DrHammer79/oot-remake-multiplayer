// Tests for enemy forms' pure part (lichii/hook/coop_enemy_forms.cpp, row 342).
#include <doctest/doctest.h>

#include <cmath>
#include <cstring>
#include <optional>
#include <ostream>
#include <set>
#include <string>

#include "coop_enemy_forms.h"
#include "coop_puppet.h"

using namespace CoopEnemyForms;

TEST_CASE("enemy forms: on by default, LICHII_COOP_ENEMY_FORMS=0 turns them off") {
    CHECK(SwitchOn(nullptr));
    CHECK(SwitchOn(""));
    CHECK(SwitchOn("1"));
    CHECK_FALSE(SwitchOn("0"));
}

TEST_CASE("enemy forms: the game's verb and attention numbers") {
    // The verbs our merged code already proved in a game, from the same enum (coop_enemy_forms.h top).
    CHECK(verb::kWalk == 1);
    CHECK(verb::kWait == 40);
    CHECK(verb::kBasicAttack == 112);
    CHECK(verb::kInterruptSmallHit == 134);
    CHECK(verb::kInterruptDie == 141);
    CHECK(action::kCrawl == 14);  // issue 337's kDoActionCrawl
    CHECK(SendsBackToLink(action::kOpenDoor));
    CHECK(SendsBackToLink(action::kOpenShutter));
    CHECK(SendsBackToLink(action::kClimb));
    CHECK(SendsBackToLink(action::kCrawl));
    CHECK(SendsBackToLink(action::kTalk));
    CHECK_FALSE(SendsBackToLink(action::kNone));
    CHECK_FALSE(SendsBackToLink(3));  // Lift: not a door, ladder, crawlspace or talk
}

TEST_CASE("enemy forms: the form actor only when the pack has it, else plain Link") {
    const std::string with =
        R"({"actors": ["CoopPuppet_Child"], "forms": [{"actor": "CoopForm_Stalchild", "from": "Enemy_Stalchild"}]})";
    const auto forms = PackFormsIn(with);
    CHECK(forms == std::set<std::string>{"CoopForm_Stalchild"});
    CHECK(FormActorFor("Enemy_Stalchild", forms) == std::optional<std::string_view>("CoopForm_Stalchild"));
    CHECK_FALSE(FormActorFor("Enemy_Moblin", forms));
    // A pack from before forms, or made with them off: no "forms" key.
    CHECK(PackFormsIn(R"({"actors": ["CoopPuppet_Child"]})").empty());
    CHECK_FALSE(FormActorFor("Enemy_Stalchild", PackFormsIn(R"({"actors": []})")));
    // The name before the key does not count.
    CHECK(PackFormsIn(R"({"note": "CoopForm_Stalchild", "forms": []})").empty());
}

TEST_CASE("enemy forms: D-pad Down held half a second toggles once a hold") {
    HoldToggle t;
    CHECK_FALSE(t.Step(true, 1000));
    CHECK_FALSE(t.Step(true, 1499));
    CHECK(t.Step(true, 1500));
    CHECK_FALSE(t.Step(true, 1600));  // still the same hold
    CHECK_FALSE(t.Step(true, 5000));
    CHECK_FALSE(t.Step(false, 5016));
    // A short press is the game's.
    CHECK_FALSE(t.Step(true, 6000));
    CHECK_FALSE(t.Step(false, 6100));
    CHECK_FALSE(t.Step(true, 6200));
    CHECK(t.Step(true, 6700));
}

TEST_CASE("enemy forms: the stick walks or runs toward a place ahead on the camera's ground") {
    Driver d;
    const std::array<float, 3> at{10, 0, 20};
    Pad p;
    CHECK_FALSE(d.Step(p, at, 0));  // standing: nothing asked
    p.stick_y = 0.5f;               // forward, camera facing +Z
    auto m = d.Step(p, at, 16);
    REQUIRE(m);
    CHECK(m->verb == verb::kWalk);
    REQUIRE(m->place);
    CHECK((*m->place)[0] == doctest::Approx(10));
    CHECK((*m->place)[2] == doctest::Approx(20 + Driver::kStrideM));
    d.Answer(true, 16);
    p.stick_y = 1.0f;
    p.camera_yaw = 1.5707963f;  // camera facing +X: forward is +X
    m = d.Step(p, at, 32);
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);
    CHECK((*m->place)[0] == doctest::Approx(10 + Driver::kStrideM));
    CHECK((*m->place)[2] == doctest::Approx(20).epsilon(1e-3));
    d.Answer(true, 32);
    p = Pad{};
    m = d.Step(p, at, 48);  // let go: Wait once
    REQUIRE(m);
    CHECK(m->verb == verb::kWait);
    CHECK_FALSE(m->place);
    d.Answer(true, 48);
    CHECK_FALSE(d.Step(p, at, 64));
}

TEST_CASE("enemy forms: B attacks, the swing is not cut by the stick, a busy slot is asked again") {
    Driver d;
    const std::array<float, 3> at{0, 0, 0};
    Pad p;
    p.attack = true;
    auto m = d.Step(p, at, 0);
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);
    CHECK_FALSE(m->start_over);
    d.Answer(false, 0);  // busy (3): the same next frame
    p.attack = false;
    m = d.Step(p, at, 16);
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);
    d.Answer(true, 16);
    p.stick_y = 1;
    CHECK_FALSE(d.Step(p, at, 16 + Driver::kAttackMs - 1));
    m = d.Step(p, at, 16 + Driver::kAttackMs);
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);
    d.Answer(true, 16 + Driver::kAttackMs);
    // A second swing right after the first: start over.
    Driver e;
    p = Pad{};
    p.attack = true;
    e.Step(p, at, 0);
    e.Answer(true, 0);
    m = e.Step(p, at, Driver::kAttackMs);
    REQUIRE(m);
    CHECK(m->start_over);
}

TEST_CASE("enemy forms: A sinks into the ground and brings it up, sunk the stick and B do nothing") {
    Driver d;
    const std::array<float, 3> at{0, 0, 0};
    Pad p;
    p.sink = true;
    auto m = d.Step(p, at, 0);
    REQUIRE(m);
    CHECK(m->verb == verb::kDisappear);
    d.Answer(true, 0);
    CHECK(d.Sunk());
    p = Pad{};
    p.stick_y = 1;
    p.attack = true;
    CHECK_FALSE(d.Step(p, at, Driver::kSinkMs + 10));
    p = Pad{};
    p.sink = true;
    CHECK_FALSE(d.Step(p, at, Driver::kSinkMs - 1));  // still sinking
    m = d.Step(p, at, Driver::kSinkMs);
    REQUIRE(m);
    CHECK(m->verb == verb::kAppear);
    d.Answer(true, Driver::kSinkMs);
    CHECK_FALSE(d.Sunk());
}

TEST_CASE("enemy forms: what sends the player back to Link") {
    World w;
    CHECK(LeaveFor(w) == Leave::none);
    w.toggle = true;
    CHECK(LeaveFor(w) == Leave::button);
    w = World{};
    w.do_action = action::kOpenDoor;
    CHECK(LeaveFor(w) == Leave::do_action);
    w.do_action = action::kClimb;
    CHECK(LeaveFor(w) == Leave::do_action);
    w.do_action = action::kCrawl;
    CHECK(LeaveFor(w) == Leave::do_action);
    w = World{};
    w.link_life = 0;
    w.toggle = true;
    CHECK(LeaveFor(w) == Leave::link_dead);
    w = World{};
    w.scene_changed = true;
    CHECK(LeaveFor(w) == Leave::scene);
    w = World{};
    w.event = true;
    CHECK(LeaveFor(w) == Leave::event);
    w = World{};
    w.void_out = true;
    CHECK(LeaveFor(w) == Leave::void_out);
    w = World{};
    w.form_live = false;
    CHECK(LeaveFor(w) == Leave::form_gone);
    w = World{};
    w.switch_on = false;
    CHECK(LeaveFor(w) == Leave::switch_off);
    for (Leave l : {Leave::none, Leave::button, Leave::link_dead, Leave::form_gone, Leave::do_action, Leave::event,
                    Leave::scene, Leave::void_out, Leave::switch_off}) {
        CHECK(LeaveName(l) != "?");
    }
}

TEST_CASE("enemy forms: a form starts only from plain play, as a child, with the pack's actor") {
    StartWorld s;
    s.form_in_pack = true;
    s.link_life = 12;
    CHECK(CanStart(s) == NoStart::none);
    auto t = s;
    t.form_in_pack = false;
    CHECK(CanStart(t) == NoStart::not_in_pack);
    t = s;
    t.child = false;
    CHECK(CanStart(t) == NoStart::adult);
    t = s;
    t.event = true;
    CHECK(CanStart(t) == NoStart::event);
    t = s;
    t.menu = true;
    CHECK(CanStart(t) == NoStart::menu);
    t = s;
    t.on_ground = false;
    CHECK(CanStart(t) == NoStart::in_air);
    t = s;
    t.link_life.reset();
    CHECK(CanStart(t) == NoStart::dead);
    t = s;
    t.switch_on = false;
    CHECK(CanStart(t) == NoStart::switch_off);
}

TEST_CASE("enemy forms: a held walk is asked again only on a turn or after kReaskMs") {
    Driver d;
    const std::array<float, 3> at{0, 0, 0};
    Pad p;
    p.stick_y = 0.5f;
    auto m = d.Step(p, at, 0);
    REQUIRE(m);
    d.Answer(true, 0);
    CHECK_FALSE(d.Step(p, at, 16));                       // the same walk goes on
    CHECK_FALSE(d.Step(p, at, Driver::kReaskMs - 1));
    p.stick_x = 0.5f;                                      // a 45 degree turn: asked at once
    m = d.Step(p, at, 32);
    REQUIRE(m);
    CHECK(m->verb == verb::kWalk);
    d.Answer(true, 32);
    CHECK_FALSE(d.Step(p, at, 48));
    m = d.Step(p, at, 32 + Driver::kReaskMs);              // its place is near: asked again
    REQUIRE(m);
    d.Answer(true, 32 + Driver::kReaskMs);
    // A walk the game answered busy is asked again the next frame, throttle or not.
    Driver e;
    p = Pad{};
    p.stick_y = 0.5f;
    REQUIRE(e.Step(p, at, 0));
    e.Answer(false, 0);
    CHECK(e.Step(p, at, 16));
}

TEST_CASE("enemy forms: D-pad Down: the hold never reaches the game, a short press does after it is let go") {
    DownButton b;
    // A short press: held back while held, then handed on for kPulseReads reads.
    CHECK_FALSE(b.Step(true, 0).down);
    CHECK_FALSE(b.Step(true, 100).down);
    auto o = b.Step(false, 116);
    CHECK(o.down);
    CHECK_FALSE(o.toggle);
    for (int i = 1; i < DownButton::kPulseReads; ++i) {
        CHECK(b.Step(false, 116 + 16 * i).down);
    }
    CHECK_FALSE(b.Step(false, 1000).down);
    // A hold: one toggle, nothing for the game, at its release either.
    int toggles = 0, downs = 0;
    for (std::uint64_t t = 2000; t <= 3000; t += 16) {
        o = b.Step(true, t);
        toggles += o.toggle, downs += o.down;
    }
    for (std::uint64_t t = 3016; t <= 3200; t += 16) {
        o = b.Step(false, t);
        toggles += o.toggle, downs += o.down;
    }
    CHECK(toggles == 1);
    CHECK(downs == 0);
}

TEST_CASE("enemy forms: the stick on the ground as the camera sees it (the bridge's MoveAxes axes)") {
    // A camera looking along +Z with +X to the right: w row (12..15) = (0,0,1,0), x row (0..3) = (1,0,0,0).
    std::array<float, 16> m{};
    m[0] = 1;
    m[14] = 1;
    auto s = StickOnGround(m, 0, 1);
    REQUIRE(s);
    CHECK(s->yaw == doctest::Approx(0));
    CHECK(s->length == doctest::Approx(1));
    s = StickOnGround(m, 1, 0);  // right on the screen = +X
    REQUIRE(s);
    CHECK(s->yaw == doctest::Approx(1.5707963f));
    // The same camera mirrored (right = -X): the stick's right follows the screen, not a fixed handedness.
    m[0] = -1;
    s = StickOnGround(m, 1, 0);
    REQUIRE(s);
    CHECK(s->yaw == doctest::Approx(-1.5707963f));
    s = StickOnGround(m, 0.3f, 0.4f);
    REQUIRE(s);
    CHECK(s->length == doctest::Approx(0.5f));
    std::array<float, 16> none{};
    CHECK_FALSE(StickOnGround(none, 0, 1));
    m[3] = NAN;
    CHECK_FALSE(StickOnGround(m, 0, 1));
}

namespace {
Session::In PlainIn() {
    Session::In in;
    in.start.form_in_pack = true;
    in.start.link_life = 12;
    in.scene = std::string("Field");
    in.link = {1, 2, 3};
    in.link_known = true;
    return in;
}
}  // namespace

TEST_CASE("enemy forms: the session makes the form at Link's place and drives it once its AI names a node") {
    Session s;
    Session::In in = PlainIn();
    CHECK_FALSE(s.Step(in, 0).want);  // no hold: nothing
    in.toggle = true;
    auto o = s.Step(in, 10);
    CHECK(o.want);
    CHECK(o.epoch == 1);
    CHECK(o.at == std::array<float, 3>{1, 2, 3});
    in.toggle = false;
    in.link = {9, 9, 9};  // Link moves (carried): the form's place is where it was made
    o = s.Step(in, 20);
    CHECK(o.want);
    CHECK(o.at == std::array<float, 3>{1, 2, 3});
    in.form_live = true;
    in.node = true;
    o = s.Step(in, 30);
    CHECK(o.want);
    // The hold again: back to Link.
    in.toggle = true;
    o = s.Step(in, 40);
    CHECK_FALSE(o.want);
    CHECK(o.left == Leave::button);
    CHECK_FALSE(s.On());
    // The next form is a new copy.
    o = s.Step(in, 50);
    CHECK(o.want);
    CHECK(o.epoch == 2);
}

TEST_CASE("enemy forms: every missing part ends in plain Link") {
    Session::In in = PlainIn();
    {
        Session s;  // the form never made
        in.toggle = true;
        REQUIRE(s.Step(in, 0).want);
        in.toggle = false;
        CHECK(s.Step(in, Session::kMakeMs - 1).want);
        const auto o = s.Step(in, Session::kMakeMs);
        CHECK_FALSE(o.want);
        CHECK(o.left == Leave::not_made);
    }
    {
        Session s;  // made, but its AI never named a node
        in.toggle = true;
        REQUIRE(s.Step(in, 0).want);
        in.toggle = false;
        in.form_live = true;
        CHECK(s.Step(in, Session::kMakeMs + Session::kNodeMs - 1).want);
        CHECK(s.Step(in, Session::kMakeMs + Session::kNodeMs).left == Leave::no_driver);
    }
    {
        Session s;  // driven, then the form went
        in.toggle = true;
        in.form_live = false;
        REQUIRE(s.Step(in, 0).want);
        in.toggle = false;
        in.form_live = true;
        in.node = true;
        REQUIRE(s.Step(in, 10).want);
        in.form_live = false;
        CHECK(s.Step(in, 20).left == Leave::form_gone);
    }
    {
        Session s;  // a loading zone, a door, an event, Link's death
        for (int k = 0; k < 4; ++k) {
            Session::In i = PlainIn();
            i.toggle = true;
            REQUIRE(s.Step(i, 0).want);
            i.toggle = false;
            i.form_live = i.node = true;
            REQUIRE(s.Step(i, 10).want);
            Leave want = Leave::none;
            if (k == 0) i.scene = std::string("LonLon"), want = Leave::scene;
            if (k == 1) i.do_action = action::kOpenDoor, want = Leave::do_action;
            if (k == 2) i.start.event = true, want = Leave::event;
            if (k == 3) i.start.link_life = 0, want = Leave::link_dead;
            CHECK(s.Step(i, 20).left == want);
            CHECK_FALSE(s.On());
        }
    }
    {
        Session s;  // refused: adult, no form in the pack, Link not read (a load)
        Session::In i = PlainIn();
        i.toggle = true;
        i.start.child = false;
        auto o = s.Step(i, 0);
        CHECK_FALSE(o.want);
        CHECK(o.refused == NoStart::adult);
        i = PlainIn();
        i.toggle = true;
        i.start.form_in_pack = false;
        CHECK(s.Step(i, 0).refused == NoStart::not_in_pack);
        i = PlainIn();
        i.toggle = true;
        i.link_known = false;
        CHECK_FALSE(s.Step(i, 0).want);
        CHECK_FALSE(s.On());
    }
}

TEST_CASE("enemy forms: D-pad Down is the game's as it comes while unarmed (a menu's held scroll), held too") {
    DownButton b;
    for (std::uint64_t t = 0; t <= 2000; t += 16) {
        const auto o = b.Step(true, t, false);
        CHECK(o.down);
        CHECK_FALSE(o.toggle);
    }
    CHECK_FALSE(b.Step(false, 2016, false).down);
    // A hold that began unarmed stays the game's when armed meanwhile, no toggle, no pulse at its release.
    DownButton c;
    CHECK(c.Step(true, 0, false).down);
    int toggles = 0;
    for (std::uint64_t t = 16; t <= 1500; t += 16) {
        const auto o = c.Step(true, t, true);
        CHECK(o.down);
        toggles += o.toggle;
    }
    CHECK(toggles == 0);
    CHECK_FALSE(c.Step(false, 1516, true).down);
    // Then a hold that starts armed toggles as usual.
    for (std::uint64_t t = 2000; t <= 2600; t += 16) {
        toggles += c.Step(true, t, true).toggle;
    }
    CHECK(toggles == 1);
}

TEST_CASE("enemy forms: D-pad Down is watched only while a form could start or is on") {
    ArmWorld w;
    w.form_in_pack = true;
    w.in_play = true;
    CHECK(DownArmed(w));  // Link not read yet (before the first hold): armed
    w.link_known = true;
    w.child = true;
    w.link_life = 12;
    CHECK(DownArmed(w));
    ArmWorld t = w;
    t.child = false;
    CHECK_FALSE(DownArmed(t));  // adult Link
    t = w;
    t.link_life = 0;
    CHECK_FALSE(DownArmed(t));
    t = w;
    t.menu = true;
    CHECK_FALSE(DownArmed(t));
    t = w;
    t.event = true;
    CHECK_FALSE(DownArmed(t));
    t = w;
    t.form_in_pack = false;
    CHECK_FALSE(DownArmed(t));
    t = w;
    t.in_play = false;
    CHECK_FALSE(DownArmed(t));
    t = w;
    t.switch_on = false;
    CHECK_FALSE(DownArmed(t));
    t.form_on = true;  // a form on: always watched (the hold back to Link)
    t.menu = true;
    CHECK(DownArmed(t));
}

TEST_CASE("enemy forms: before Link is read, the player reading's age and life decide (an adult's held Down stays his)") {
    ArmWorld w;
    w.form_in_pack = true;
    w.in_play = true;
    w.reading_adult = true;
    CHECK_FALSE(DownArmed(w));
    w.reading_adult = false;
    CHECK(DownArmed(w));
    w.reading_life = 0;
    CHECK_FALSE(DownArmed(w));
    w.reading_life = 12;
    CHECK(DownArmed(w));
    w.reading_adult.reset();
    w.reading_life.reset();
    CHECK(DownArmed(w));  // nothing read: armed, the first hold reads Link
    w.reading_adult = true;
    DownButton b;
    for (std::uint64_t t = 0; t <= 1500; t += 16) {
        const auto o = b.Step(true, t, DownArmed(w));
        CHECK(o.down);
        CHECK_FALSE(o.toggle);
    }
}

TEST_CASE("enemy forms: a hit on the form takes Link's hearts, the form's life is put back") {
    Hearts h;
    CHECK_FALSE(h.Step(std::nullopt).write_form);  // not read: nothing
    auto o = h.Step(4);                             // the Stalchild's own life: raised first
    REQUIRE(o.write_form);
    CHECK(*o.write_form == Hearts::kFormLife);
    CHECK(o.hurt_link == 0);
    o = h.Step(255);  // the game kept 255 of it (its max): the base, no hurt
    CHECK_FALSE(o.write_form);
    CHECK(o.hurt_link == 0);
    o = h.Step(255);
    CHECK_FALSE(o.write_form);
    CHECK(o.hurt_link == 0);
    o = h.Step(251);  // a hit of 4 (one heart)
    CHECK(o.hurt_link == 4);
    REQUIRE(o.write_form);
    CHECK(*o.write_form == 255);
    o = h.Step(255);
    CHECK(o.hurt_link == 0);
    o = h.Step(-20);  // a hit past its life: all of it to Link, never more than the base
    CHECK(o.hurt_link == 255);
    h.Reset();
    o = h.Step(4);
    CHECK(o.write_form);
}

TEST_CASE("enemy forms: Link's body hidden by the game's model-visible bit, only our bits set again") {
    BodyHide b;
    b.Hidden(0x1234 | BodyHide::kModelVisibleBit | BodyHide::kShownBit);  // both were on: both ours
    CHECK(b.Ours() == BodyHide::kBits);
    b.Hidden(0x1234);  // already off (our clear): nothing new
    CHECK(b.Ours() == BodyHide::kBits);
    CHECK(b.Back() == BodyHide::kBits);  // leaving: both set again
    CHECK(b.Back() == 0u);               // nothing of ours left

    // The game had the model hidden itself (an event): only the shown bit is ours, the model bit stays off.
    BodyHide e;
    e.Hidden(0x10 | BodyHide::kShownBit);
    CHECK(e.Back() == BodyHide::kShownBit);

    // Solo, no form: never hidden, nothing set on leave.
    BodyHide n;
    CHECK(n.Back() == 0u);
}

namespace {
// Guest::Fetch32's default (fakes): one step, old word out, a word with nothing to change not written.
struct WordGuest final : CoopPuppet::Guest {
    std::uint32_t word = 0;
    int writes = 0;
    bool Read(std::uint64_t, void* out, std::size_t n) override {
        std::memcpy(out, &word, n);
        return true;
    }
    bool Write(std::uint64_t, const void* in, std::size_t n) override {
        std::memcpy(&word, in, n);
        ++writes;
        return true;
    }
};
}  // namespace

TEST_CASE("enemy forms: Guest::Fetch32 sets and clears in one step") {
    WordGuest g;
    g.word = 0x00810001;
    std::uint32_t before = 0;
    REQUIRE(g.Fetch32(0x4ac, 0, BodyHide::kBits, &before));
    CHECK(before == 0x00810001u);
    CHECK(g.word == 0x1u);
    REQUIRE(g.Fetch32(0x4ac, 0, BodyHide::kBits, &before));
    CHECK(g.writes == 1);  // nothing to change: not written
    REQUIRE(g.Fetch32(0x4ac, BodyHide::kModelVisibleBit, 0, nullptr));
    CHECK(g.word == (0x1u | BodyHide::kModelVisibleBit));
}

TEST_CASE("enemy forms: Link's bodies off by the game's layer-mask setter, kept masks given back") {
    using B = BodyOff::Body;
    BodyOff o;
    // Two bodies with layers on, one already at 0 (not ours), one with a pending change (not read: skipped).
    auto calls = o.Off({B{0x100, 0x3f, true}, B{0x200, 0x5, true}, B{0x300, 0, true}, B{0x400, 0x7, false}});
    REQUIRE(calls.size() == 2);
    CHECK(calls[0] == BodyOff::Set{0x100, 0});
    CHECK(calls[1] == BodyOff::Set{0x200, 0});
    CHECK(o.Kept() == 2);
    // Next frame: all at 0 now: no call. The pending one settles with its layers: kept and set to 0.
    calls = o.Off({B{0x100, 0, true}, B{0x200, 0, true}, B{0x300, 0, true}, B{0x400, 0x7, true}});
    REQUIRE(calls.size() == 1);
    CHECK(calls[0] == BodyOff::Set{0x400, 0});
    // The game turns 0x200 on again with a newer mask: set to 0 again, the newer one is given back.
    calls = o.Off({B{0x100, 0, true}, B{0x200, 0x9, true}, B{0x400, 0, true}});
    REQUIRE(calls.size() == 1);
    CHECK(o.Kept() == 3);
    // Leaving: 0x100 still Link's at 0: back to 0x3f; 0x200 the game set itself (0x2): left as it is; 0x400 no longer
    // listed (gone): no call on it.
    calls = o.Back({B{0x100, 0, true}, B{0x200, 0x2, true}, B{0x300, 0, true}});
    REQUIRE(calls.size() == 1);
    CHECK(calls[0] == BodyOff::Set{0x100, 0x3f});
    CHECK(o.Kept() == 0);
    CHECK(o.Back({B{0x100, 0, true}}).empty());  // nothing kept: nothing given back

    // Solo, no form: Off never runs; Back gives nothing.
    BodyOff n;
    CHECK(n.Back({B{0x100, 0x3f, true}}).empty());
}
