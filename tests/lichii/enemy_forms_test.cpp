// Tests for enemy forms' pure part (lichii/hook/coop_enemy_forms.cpp, row 342).
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <vector>

#include "coop_enemy_forms.h"
#include "coop_enemy_forms_game.h"
#include "coop_puppet.h"

using namespace CoopEnemyForms;

TEST_CASE("enemy forms: out of 0.13.0, no variable turns them on (forms-off-0131)") {
    // The default build (no -DCOOP_ENEMY_FORMS_BUILT=ON, as the tests and every normal kit are built) has no forms.
    static_assert(kBuilt == (COOP_ENEMY_FORMS_BUILT != 0));
#if !COOP_ENEMY_FORMS_BUILT
    static_assert(!kBuilt, "enemy forms are out of 0.13.0 (owner 2026-12-01); the row 342 redo's P-ON turns this on");
    CHECK_FALSE(SwitchOn(nullptr));
    CHECK_FALSE(SwitchOn(""));
    CHECK_FALSE(SwitchOn("1"));
    CHECK_FALSE(SwitchOn("on"));
#endif
    CHECK_FALSE(SwitchOn("0"));
}

TEST_CASE("enemy forms: when built, on by default and LICHII_COOP_ENEMY_FORMS=0 turns them off") {
    CHECK(SwitchOn(nullptr, true));
    CHECK(SwitchOn("", true));
    CHECK(SwitchOn("1", true));
    CHECK_FALSE(SwitchOn("0", true));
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

TEST_CASE("enemy forms: what sends the player back to Link") {
    World w;
    CHECK(LeaveFor(w) == Leave::none);
    w.toggle = true;
    CHECK(LeaveFor(w) == Leave::button);
    w = World{};
    w.a_pressed = true;  // (P2: A at the prompt)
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
    t = s;
    t.killed = false;  // forms-gate-342: no enemy of this kind killed on this save
    CHECK(CanStart(t) == NoStart::not_killed);
    CHECK(NoStartName(NoStart::not_killed) != "?");
    t.form_in_pack = false;  // (the pack's actor is checked first)
    CHECK(CanStart(t) == NoStart::not_in_pack);
}

TEST_CASE("enemy forms: D-pad Down: every press reaches the game at once, only a toggled hold's rest is held back") {
    DownButton b;
    // A short tap: the game's the same read it comes and while held, nothing after it is let go (never late).
    auto o = b.Step(true, 0);
    CHECK(o.down);
    CHECK_FALSE(o.toggle);
    CHECK(b.Step(true, 100).down);
    o = b.Step(false, 116);
    CHECK_FALSE(o.down);
    CHECK_FALSE(o.toggle);
    CHECK_FALSE(b.Step(false, 132).down);
    // A hold: the game's until it lasts kHoldMs, then one toggle and the rest of it kept (the form change).
    int toggles = 0;
    std::uint64_t last_down = 0;
    for (std::uint64_t t = 2000; t <= 3000; t += 16) {
        o = b.Step(true, t);
        toggles += o.toggle;
        if (o.down) {
            last_down = t;
        }
        if (o.toggle) {
            CHECK_FALSE(o.down);
        }
    }
    CHECK(toggles == 1);
    CHECK(last_down >= 2000 + HoldToggle::kHoldMs - 16);
    CHECK(last_down < 2000 + HoldToggle::kHoldMs);
    for (std::uint64_t t = 3016; t <= 3200; t += 16) {
        o = b.Step(false, t);
        CHECK_FALSE(o.down);
        CHECK_FALSE(o.toggle);
    }
    // The next press is the game's again at once.
    CHECK(b.Step(true, 3300).down);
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
            if (k == 1) i.do_action = action::kOpenDoor, i.a_pressed = true, want = Leave::do_action;  // (A at it: P2)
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
    // A hold that began unarmed stays the game's when armed meanwhile, no toggle, nothing at its release.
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
    t.killed = false;  // forms-gate-342: none of the kind killed on this save: D-pad Down stays the game's
    CHECK_FALSE(DownArmed(t));
    t.form_on = true;  // (a form already on is still watched: the hold back to Link)
    CHECK(DownArmed(t));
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

TEST_CASE("enemy forms: Link's sensor bodies no-hit by the game's own requester bits, ours only") {
    NoHit n;
    CHECK(n.Marked(0x100, 0));              // value was 0: the game's setter (body, 1) is called
    CHECK_FALSE(n.Marked(0x200, 0x2));      // the Life's invincibility (bit 1) already holds it: no call
    CHECK_FALSE(n.Marked(0x100, NoHit::kOurBit));  // next frame, already ours: no call, kept once
    CHECK(n.Count() == 2);
    CHECK(n.Ours(0x100));
    CHECK_FALSE(n.Ours(0x300));
    // Leaving: our bit was all that held 0x100: (body, 0); 0x200 still held by the game's bit 1: no call.
    CHECK(NoHit::Unmarked(NoHit::kOurBit));
    CHECK_FALSE(NoHit::Unmarked(NoHit::kOurBit | 0x2));
    CHECK_FALSE(NoHit::Unmarked(0x1));  // not ours (the game cleared nothing of ours): no call
    n.Reset();
    CHECK(n.Count() == 0);
    // Solo, no form: nothing marked, nothing to clear.
    NoHit s;
    CHECK(s.Count() == 0);
    CHECK_FALSE(s.Ours(0x100));
}

// P2 kinds (coop_enemy_forms_kinds.h, forms-kinds-342).
namespace {
const Kind& Row(std::string_view actor) {
    const Kind* k = KindOf(actor);
    REQUIRE(k != nullptr);
    return *k;
}
}  // namespace

TEST_CASE("enemy forms kinds: one row per kind, row 0 is P1's Stalchild, kForms the same rows") {
    REQUIRE(kKinds.size() == kForms.size());
    std::set<std::string> actors;
    for (std::size_t i = 0; i < kKinds.size(); ++i) {
        const Kind& k = kKinds[i];
        CHECK(kForms[i].enemy == k.enemy);
        CHECK(kForms[i].actor == k.actor);
        // CoopForm_<the enemy's name less Enemy_> (tools/puppet_pack/enemy_forms.py KINDS)
        REQUIRE(k.enemy.substr(0, 6) == "Enemy_");
        CHECK(k.actor == "CoopForm_" + std::string(k.enemy.substr(6)));
        CHECK(actors.insert(std::string(k.actor)).second);
        CHECK(k.attack != 0);
        CHECK(KindOf(k.actor) == &k);
        CHECK(FormActorFor(k.enemy, {std::string(k.actor)}) == k.actor);
    }
    CHECK(KindOf("CoopForm_Nothing") == nullptr);
    const Kind& s = kKinds[0];
    CHECK(s.actor == "CoopForm_Stalchild");
    CHECK(s.age == Age::child);
    CHECK(s.a_press == APress::hide);
    CHECK_FALSE(s.places);
    CHECK(Driver().kind().actor == "CoopForm_Stalchild");
    // Verbs (the game's enum, coop_enemy_forms_kinds.h top): each is one the enemy's own AI asks.
    CHECK(KindOf("CoopForm_Moblin_Club") == nullptr);  // none of its AI asks Walk or Run
    CHECK(s.run == verb::kRun);                         // P1 as shipped (enemy_forms.py P1_KEPT)
    CHECK(Row("CoopForm_Moblin").attack == 116);       // RushAttack
    CHECK(Row("CoopForm_Moblin").a_verb == 118);       // DodgeAttack
    CHECK(Row("CoopForm_Moblin").run == 0);            // no Run asked
    CHECK(Row("CoopForm_Stalfos").walk == verb::kRun);  // no Walk asked: the stick runs
    CHECK(Row("CoopForm_Stalfos").run == 0);
    CHECK(Row("CoopForm_Wolfos").run == verb::kRun);
    CHECK(Row("CoopForm_Stalfos").a_verb == 13);       // Jump
    CHECK(Row("CoopForm_Stalfos").r_verb == 9);        // BackStep
    CHECK(Row("CoopForm_Wolfos").a_verb == 13);        // Jump
    CHECK(Row("CoopForm_Wolfos").r_verb == 10);        // BackFlip
}

TEST_CASE("enemy forms kinds: the pack lists only the kinds it made") {
    const auto in = PackFormsIn(R"({"forms": [{"actor": "CoopForm_Stalfos", "from": "Enemy_Stalfos"}]})");
    CHECK(in == std::set<std::string>{"CoopForm_Stalfos"});
    CHECK(FormActorFor("Enemy_Stalfos", in) == std::string_view("CoopForm_Stalfos"));
    CHECK_FALSE(FormActorFor("Enemy_Wolfos", in));
    CHECK_FALSE(FormActorFor("Enemy_Stalchild", in));
}

TEST_CASE("enemy forms kinds: adult Link may start a kind for any age, never the Stalchild") {
    StartWorld s;
    s.form_in_pack = true;
    s.link_life = 12;
    s.child = false;
    CHECK(CanStart(s) == NoStart::adult);
    s.adult_ok = Row("CoopForm_Stalfos").age == Age::any;
    CHECK(CanStart(s) == NoStart::none);
    CHECK(AgeFits(Row("CoopForm_Wolfos"), false));
    CHECK_FALSE(AgeFits(kKinds[0], false));
    CHECK(AgeFits(kKinds[0], true));
    ArmWorld a;
    a.form_in_pack = true;
    a.in_play = true;
    a.link_known = true;
    a.child = false;
    a.link_life = 12;
    CHECK_FALSE(DownArmed(a));
    a.adult_ok = true;
    CHECK(DownArmed(a));
    a.link_known = false;
    a.reading_adult = true;
    a.reading_life = 12;
    CHECK(DownArmed(a));
    a.adult_ok = false;
    CHECK_FALSE(DownArmed(a));
}

TEST_CASE("enemy forms kinds P4: each new kind maps only moves its own AI asks (coop_enemy_forms_kinds.h top)") {
    CHECK(kKinds.size() >= 10);  // (P5 adds rows after them)
    const Kind& dino = Row("CoopForm_Dinolfos");
    CHECK(dino.walk == verb::kWalk);
    CHECK(dino.run == verb::kRun);
    CHECK(dino.attack == 116);  // RushAttack (no BasicAttack asked)
    CHECK(dino.a_verb == 13);   // Jump
    CHECK(dino.r_verb == 9);    // BackStep
    const Kind& iron = Row("CoopForm_IronKnuckle_Black");
    CHECK(iron.run == verb::kRun);
    CHECK(iron.attack == verb::kBasicAttack);
    CHECK(iron.a_verb == 118);  // DodgeAttack
    CHECK(iron.r_verb == 0);
    CHECK(Row("CoopForm_TorchSlug").run == verb::kRun);
    for (const char* walker : {"CoopForm_LikeLike", "CoopForm_ReDead", "CoopForm_Gibdo"}) {
        CAPTURE(walker);
        const Kind& k = Row(walker);
        CHECK(k.walk == verb::kWalk);
        CHECK(k.run == 0);  // no Run asked: the stick walks at every length
        CHECK(k.attack == verb::kBasicAttack);
        CHECK(k.a_verb == 0);
        CHECK(k.r_verb == 0);
    }
    for (std::size_t i = 4; i < 10; ++i) {  // the P4 rows
        CAPTURE(kKinds[i].actor);
        CHECK(kKinds[i].age == Age::any);
        CHECK(kKinds[i].a_press == APress::move);
        CHECK(kKinds[i].places);
        CHECK(kKinds[i].camera_radius_m > 0);
    }
    CHECK(KindOf("CoopForm_Lizalfos") == nullptr);  // no game name label for the strip
}

TEST_CASE("enemy forms: the fight brain verb is the game's enum number, set only after its own first (rc17f/rc17j)") {
    // The BSA keeps the game's BrainVerb enum number (LandBattle 12: every kind's brain root has that case,
    // enemy_forms.check_form); 860217336 is the bgyml's murmur3 of the name, which no brain root handles: forcing it
    // walked the selector's Alert child, a null node in a release game (the crash, own form and every copy).
    CHECK(kFightBrainVerb == 12);  // (coop_enemy_forms_game.h kDrivenBrainVerb is it: test_enemy_forms.py)
    // Its BSA at 0 (its brain root not walked yet): its own first set runs, ours waits.
    CHECK_FALSE(RefuseOwnBrainVerb(true, false, 0));
    CHECK_FALSE(SetDrivenBrainVerbNow(0));
    // In its own first verb (Wolfos: SpringOutAppear 56, Wait 1): ours is set; its own changes still run (the game's,
    // every one a case of its brain root).
    for (const std::int32_t own : {1, 16, 18, 44, 56, 62}) {
        CHECK(SetDrivenBrainVerbNow(own));
        CHECK_FALSE(RefuseOwnBrainVerb(true, false, own));
    }
    // In the fight verb: its own changes are refused, ours is not set again (re-pick, a late copy, a reload: each new
    // form or copy starts from its own BSA's verb again).
    CHECK(RefuseOwnBrainVerb(true, false, kFightBrainVerb));
    CHECK_FALSE(SetDrivenBrainVerbNow(kFightBrainVerb));
    // Our caller's own call and every other actor's: the game's.
    CHECK_FALSE(RefuseOwnBrainVerb(true, true, kFightBrainVerb));
    CHECK_FALSE(RefuseOwnBrainVerb(false, false, kFightBrainVerb));
}

TEST_CASE("enemy forms: the ask node is learnt only from an ask in the fight brain verb (rc17j)") {
    // rc17j: Wolfos' own first verb SpringOutAppear asked Appear 95 from its own container; that node was learnt as the
    // fight's. Only an ask made while the BSA is in the fight verb names the node our moves are asked with.
    CHECK(LearnsNodeIn(kFightBrainVerb));
    CHECK_FALSE(LearnsNodeIn(56));
    CHECK_FALSE(LearnsNodeIn(1));
    CHECK_FALSE(LearnsNodeIn(0));
    CHECK_FALSE(LearnsNodeIn(860217336));
    CHECK_FALSE(LearnsNodeIn(std::nullopt));  // (its brain verb not read)
}

TEST_CASE("enemy forms kinds P5: each new kind maps only moves its own AI asks (coop_enemy_forms_kinds.h top)") {
    REQUIRE(kKinds.size() >= 15);
    for (const char* iron : {"CoopForm_IronKnuckle_Silver", "CoopForm_IronKnuckle_White"}) {
        CAPTURE(iron);
        const Kind& k = Row(iron);
        const Kind& black = Row("CoopForm_IronKnuckle_Black");
        CHECK(k.walk == black.walk);
        CHECK(k.run == black.run);
        CHECK(k.attack == black.attack);
        CHECK(k.a_verb == 118);  // DodgeAttack
        CHECK(k.r_verb == 0);
    }
    const Kind& white = Row("CoopForm_Wolfos_White");
    CHECK(white.run == verb::kRun);
    CHECK(white.attack == verb::kBasicAttack);
    CHECK(white.a_verb == 13);   // Jump
    CHECK(white.r_verb == 10);   // BackFlip
    const Kind& dodongo = Row("CoopForm_Dodongo");
    CHECK(dodongo.walk == verb::kWalk);
    CHECK(dodongo.run == 0);       // no Run asked
    CHECK(dodongo.attack == verb::kBasicAttack);
    CHECK(dodongo.a_press == APress::move);
    CHECK(dodongo.a_verb == 117);  // SpinAttack
    const Kind& baby = Row("CoopForm_BabyDodongo");
    CHECK(baby.a_press == APress::hide);
    CHECK(baby.a_verb == 93);  // Dive
    CHECK(baby.a_back == verb::kAppear);
    for (std::size_t i = 10; i < 15; ++i) {
        CAPTURE(kKinds[i].actor);
        CHECK(kKinds[i].age == Age::any);
        CHECK(kKinds[i].places);
        CHECK(kKinds[i].camera_radius_m > 0);
    }
    for (const char* out : {"CoopForm_Stalfos_Weak", "CoopForm_Stalchild_Big", "CoopForm_Leever", "CoopForm_Leever_Big",
                            "CoopForm_Poe", "CoopForm_Biri"}) {
        CAPTURE(out);
        CHECK(KindOf(out) == nullptr);
    }
}

TEST_CASE("enemy forms kinds P6: each new kind maps only moves its own AI asks (coop_enemy_forms_kinds.h top)") {
    CHECK(kKinds.size() >= 19);
    const Kind& freezard = Row("CoopForm_Freezard");
    CHECK(freezard.walk == verb::kRun);  // no Walk asked: the stick runs
    CHECK(freezard.run == 0);
    CHECK(freezard.attack == verb::kBasicAttack);
    CHECK(freezard.a_press == APress::hide);
    CHECK(freezard.a_verb == verb::kDisappear);
    CHECK(freezard.a_back == verb::kAppear);
    const Kind& liz = Row("CoopForm_MiddleBoss_Lizalfos");
    CHECK(liz.walk == verb::kWalk);
    CHECK(liz.run == verb::kRun);
    CHECK(liz.attack == verb::kBasicAttack);
    CHECK(liz.a_press == APress::move);
    CHECK(liz.a_verb == 13);  // Jump
    CHECK(liz.r_verb == 0);
    for (const char* tek : {"CoopForm_Tektite_Blue", "CoopForm_Tektite_Red"}) {
        CAPTURE(tek);
        const Kind& k = Row(tek);
        CHECK(k.walk == verb::kWalk);
        CHECK(k.run == verb::kRun);
        CHECK(k.attack == 13);  // Jump: no attack asked, B jumps
        CHECK(k.a_verb == 0);
        CHECK(k.r_verb == 0);
    }
    for (std::size_t i = 15; i < 19; ++i) {
        CAPTURE(kKinds[i].actor);
        CHECK(kKinds[i].age == Age::any);
        CHECK(kKinds[i].places);
        CHECK(kKinds[i].camera_radius_m > 0);
    }
    for (const char* out : {"CoopForm_Lizalfos", "CoopForm_Freezard_Fixed"}) {
        CAPTURE(out);
        CHECK(KindOf(out) == nullptr);
    }
}

TEST_CASE("enemy forms kinds P7: Big Octo maps only moves its own AI asks (coop_enemy_forms_kinds.h top)") {
    CHECK(kKinds.size() == 20);
    const Kind& octo = Row("CoopForm_MiddleBoss_BigOcto");
    CHECK(octo.walk == verb::kWalk);
    CHECK(octo.run == 0);  // no Run asked: the stick walks
    CHECK(octo.attack == 117);  // SpinAttack
    CHECK(octo.a_press == APress::move);
    CHECK(octo.a_verb == 13);  // Jump
    CHECK(octo.r_verb == 0);
    CHECK(octo.age == Age::any);
    CHECK(octo.places);
    CHECK(octo.camera_radius_m > 0);
    // Left out: their AI starts an event or writes GameData (enemy_forms.py FORM_REFUSED_NODES), or the reasons at
    // the top of coop_enemy_forms_kinds.h.
    for (const char* out : {"CoopForm_MiddleBoss_IronKnuckle_Nabooru", "CoopForm_MiddleBoss_GerudoThief",
                            "CoopForm_Leever_Big", "CoopForm_MiddleBoss_DarkLink", "CoopForm_MiddleBoss_FlareDancer",
                            "CoopForm_MiddleBoss_Poe_Meg", "CoopForm_Poe", "CoopForm_Keese", "CoopForm_Stinger"}) {
        CAPTURE(out);
        CHECK(KindOf(out) == nullptr);
    }
}

TEST_CASE("enemy forms P2: a do-action prompt ends the form only with A") {
    World w;
    w.do_action = action::kTalk;
    CHECK(LeaveFor(w) == Leave::none);  // walking past Market people: you stay the enemy
    w.a_pressed = true;
    CHECK(LeaveFor(w) == Leave::do_action);
    w.do_action = action::kNone;
    CHECK(LeaveFor(w) == Leave::none);  // A with no prompt: the form's own A move
}

// design-forms-control-452 P3 (row 456): ZL is Link's; design-forms-native-463 P2 (1): so is the left stick.
TEST_CASE("enemy forms P2 native: in a form Link keeps both sticks, ZL and the pause buttons only") {
    namespace gp = CoopEnemyFormsGame::pad;
    CHECK(gp::zl == (1ull << 8));  // hookshot/src/coop_pause_tab.h kPadZL
    const std::uint64_t all = gp::a | gp::b | gp::y | gp::r | gp::zl | gp::plus | gp::minus | gp::down |
                              gp::stick_l_dirs | gp::stick_r_dirs;
    CHECK(gp::LinkInForm(all) == (gp::zl | gp::plus | gp::minus | gp::stick_l_dirs | gp::stick_r_dirs));
    CHECK(gp::LinkInForm(gp::a | gp::b | gp::r) == 0);
}

TEST_CASE("enemy forms P4: leaving, the Session stops wanting the form in the same Step") {
    Session s;
    Session::In i;
    i.start.form_in_pack = true;
    i.start.link_life = 12;
    i.link_known = true;
    i.toggle = true;
    REQUIRE(s.Step(i, 0).want);
    i.toggle = false;
    i.form_live = i.node = true;
    REQUIRE(s.Step(i, 10).want);
    i.toggle = true;  // the hold again
    const auto out = s.Step(i, 20);
    CHECK(out.left == Leave::button);
    CHECK_FALSE(out.want);  // the form is deleted the frame Link is given back (the Follow's Show, Begin(form 0))
}

// design-forms-native-463 P2: Link drives, the body follows. design-form-move P2: the Driver picks the body's verb
// from the player's stick length (held kHoldFrames, asked once per change) and plays abilities to their animation's
// end (unread here: the kind's frame count).
namespace {
Pad LinkPad(float stick, float facing = 0.0f) {
    Pad p;
    p.stick = stick;  // 0: at rest, 0.5: walk, 1.0: run
    p.link_at = {0, 0, 0};
    p.facing_yaw = facing;
    return p;
}
// Steps frames [from, to] with the slot showing `slot` (0: the taken verb, `start` until the first), answering
// every ask as taken; the asks made.
std::vector<Move> Run(Driver& d, const Pad& p, std::uint64_t from, std::uint64_t to, std::int32_t slot = 0,
                      std::int32_t start = verb::kWait) {
    std::vector<Move> asks;
    std::int32_t now = slot != 0 ? slot : start;
    for (std::uint64_t f = from; f <= to; ++f) {
        if (auto m = d.Step(p, f, Slot{now, false})) {
            asks.push_back(*m);
            d.Answer(true, f);
            if (slot == 0) {
                now = m->verb;
            }
        }
    }
    return asks;
}
}  // namespace

TEST_CASE("form move P2: the stick picks the verb, with the game's 0.75 run and the module's dead zone, in one place") {
    CHECK(Driver::kRunStick == 0.75f);
    CHECK(Driver::kStickDeadZone == 0.25f);
    CHECK(Driver::kWalkOnlyStick == 0.70f);
    Driver w(Row("CoopForm_Wolfos"));  // Walk 1, Run 4
    CHECK(w.WantFor(0.0f) == verb::kWait);
    CHECK(w.WantFor(Driver::kStickDeadZone) == verb::kWait);
    CHECK(w.WantFor(0.26f) == verb::kWalk);
    CHECK(w.WantFor(0.5f) == verb::kWalk);
    CHECK(w.WantFor(0.74f) == verb::kWalk);
    CHECK(w.WantFor(0.75f) == verb::kRun);
    CHECK(w.WantFor(1.0f) == verb::kRun);
    CHECK(w.WantFor(std::nanf("")) == verb::kWait);
    CHECK(Driver(Row("CoopForm_Moblin")).WantFor(1.0f) == verb::kWalk);   // no Run: walks at every stick
    CHECK(Driver(Row("CoopForm_Stalfos")).WantFor(0.5f) == verb::kRun);   // no Walk: its `walk` is Run
    CHECK(Driver(Row("CoopForm_Stalfos")).WantFor(1.0f) == verb::kRun);
    // Walk-only kinds (design-form-move fact 14): run 0 AND walk = Walk.
    for (const char* a : {"CoopForm_Moblin", "CoopForm_LikeLike", "CoopForm_ReDead"}) {
        CAPTURE(a);
        CHECK(Driver::WalkOnly(Row(a)));
    }
    CHECK_FALSE(Driver::WalkOnly(Row("CoopForm_Stalfos")));
    CHECK_FALSE(Driver::WalkOnly(Row("CoopForm_Wolfos")));
    CHECK_FALSE(Driver::WalkOnly(Row("CoopForm_Stalchild")));
}

TEST_CASE("enemy forms P2 native: standing asks Wait once, walking Walk once, running Run once, no re-ask") {
    Driver d(Row("CoopForm_Wolfos"));
    auto asks = Run(d, LinkPad(0.0f), 1, 300);
    REQUIRE(asks.size() == 1);
    CHECK(asks[0].verb == verb::kWait);
    CHECK_FALSE(asks[0].place);
    CHECK_FALSE(asks[0].start_over);
    // He walks: asked once his stick held kHoldFrames, at Link's own place (design-form-move P2 (2): nowhere to go).
    asks = Run(d, LinkPad(0.5f), 301, 600);
    REQUIRE(asks.size() == 1);
    CHECK(asks[0].verb == verb::kWalk);
    REQUIRE(asks[0].place);
    CHECK(*asks[0].place == std::array<float, 3>{0, 0, 0});
    CHECK_FALSE(asks[0].start_over);
    // (asked at the 4th frame of the new want)
    Driver e(Row("CoopForm_Wolfos"));
    Run(e, LinkPad(0.0f), 1, 10);
    CHECK(Run(e, LinkPad(0.5f), 11, 13).empty());
    CHECK(Run(e, LinkPad(0.5f), 14, 14).size() == 1);
    // He runs, facing +X, standing at (3, 1, -7): Run once, at his own place (never ahead along his facing).
    Pad run = LinkPad(1.0f, 1.5707964f);
    run.link_at = {3, 1, -7};
    asks = Run(d, run, 601, 900, 0, verb::kWalk);
    REQUIRE(asks.size() == 1);
    CHECK(asks[0].verb == verb::kRun);
    REQUIRE(asks[0].place);
    CHECK(*asks[0].place == std::array<float, 3>{3, 1, -7});
    // He stops: Wait once.
    asks = Run(d, LinkPad(0.0f), 901, 1200, 0, verb::kRun);
    REQUIRE(asks.size() == 1);
    CHECK(asks[0].verb == verb::kWait);
}

TEST_CASE("enemy forms P2 native: a want shorter than kHoldFrames is never asked") {
    Driver d(Row("CoopForm_Wolfos"));
    Run(d, LinkPad(0.0f), 1, 10);
    CHECK(Run(d, LinkPad(0.5f), 11, 13).empty());  // a 3-frame step
    CHECK(Run(d, LinkPad(0.0f), 14, 100).empty());  // back to standing: still Wait, nothing asked
}

TEST_CASE("enemy forms P2 native: the slot left the want: asked again at most every kReaskFrames (N2)") {
    Driver d(Row("CoopForm_Wolfos"));
    Run(d, LinkPad(0.0f), 1, 10);
    auto asks = Run(d, LinkPad(0.5f), 11, 14);
    REQUIRE(asks.size() == 1);  // Walk taken at 14
    // The slot shows Wait (the body did not keep its walk): one re-ask at 44, one at 74.
    asks = Run(d, LinkPad(0.5f), 15, 99, verb::kWait);
    REQUIRE(asks.size() == 2);
    CHECK(asks[0].verb == verb::kWalk);
    CHECK(asks[1].verb == verb::kWalk);
    CHECK_FALSE(asks[0].start_over);
    // The walk seen in the slot and then gone while still wanted: the "form walk" line's record, once.
    Driver e(Row("CoopForm_Wolfos"));
    Run(e, LinkPad(0.0f), 1, 10);
    Run(e, LinkPad(0.5f), 11, 20);  // Walk taken at 14, seen in the slot since
    CHECK_FALSE(e.TakeWalkLeft());
    e.Step(LinkPad(0.5f), 21, Slot{verb::kWait, false});
    const auto left = e.TakeWalkLeft();
    REQUIRE(left);
    CHECK(left->verb == verb::kWalk);
    CHECK(left->frames == 7);
    CHECK(left->now == verb::kWait);
    e.Step(LinkPad(0.5f), 22, Slot{verb::kWait, false});
    CHECK_FALSE(e.TakeWalkLeft());
}

TEST_CASE("enemy forms P2 native: an ability plays its frames with no locomotion asked, then the want") {
    const Kind& k = Row("CoopForm_Wolfos");
    REQUIRE(k.attack_frames == 60);
    Driver d(k);
    Run(d, LinkPad(0.0f), 1, 9);
    Pad p = LinkPad(0.0f);
    p.attack = true;
    auto m = d.Step(p, 10, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);
    CHECK_FALSE(m->start_over);
    REQUIRE(m->place);
    CHECK((*m->place)[2] == doctest::Approx(Driver::kAbilityAheadM));  // just ahead of his facing
    d.Answer(true, 10);
    CHECK(d.Playing());
    // He runs meanwhile: nothing asked for its 60 frames.
    CHECK(Run(d, LinkPad(1.0f), 11, 69, verb::kBasicAttack).empty());
    m = d.Step(LinkPad(1.0f), 70, Slot{verb::kBasicAttack, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);  // the want, at once
    const auto ended = d.TakeEnded();
    REQUIRE(ended);
    CHECK(ended->verb == verb::kBasicAttack);
    CHECK(ended->frames == 60);
    CHECK(ended->seen);
    d.Answer(true, 70);
    // Attack again: one whole swing, then again at once, starting over.
    p = LinkPad(1.0f);
    p.attack = true;
    m = d.Step(p, 80, Slot{verb::kRun, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);
    CHECK(m->start_over);
    // At a lock-on target, before his facing.
    Driver e(k);
    p = LinkPad(0.0f);
    p.attack = true;
    p.lock_at = std::array<float, 3>{-3, 0, 7};
    m = e.Step(p, 1);
    REQUIRE(m);
    CHECK(*m->place == std::array<float, 3>{-3, 0, 7});
    // A kind asked with no place (P1's Stalchild) stays so.
    Driver s;
    m = s.Step(p, 1);
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);
    CHECK_FALSE(m->place);
}

TEST_CASE("enemy forms P2 native: one press kept for a move's end when at most kPressKeepFrames old") {
    const Kind& k = Row("CoopForm_Wolfos");
    for (const std::uint64_t at : {std::uint64_t{30}, std::uint64_t{60}}) {
        Driver d(k);
        Run(d, LinkPad(0.0f), 1, 9);
        Pad p = LinkPad(0.0f);
        p.attack = true;
        REQUIRE(d.Step(p, 10, Slot{verb::kWait, false}));
        d.Answer(true, 10);  // plays to 70
        CHECK_FALSE(d.Step(p, at, Slot{verb::kBasicAttack, false}));  // pressed while it plays
        CHECK(Run(d, LinkPad(0.0f), at + 1, 69, verb::kBasicAttack).empty());
        const auto m = d.Step(LinkPad(0.0f), 70, Slot{verb::kBasicAttack, false});
        REQUIRE(m);
        if (at == 60) {
            CHECK(m->verb == verb::kBasicAttack);  // 10 frames old: asked
            CHECK(m->start_over);
        } else {
            CHECK(m->verb == verb::kWait);  // 40 frames old: dropped, the want asked
        }
    }
}

TEST_CASE("enemy forms P2 native: a hide kind sinks on A, sunk no locomotion, rises on A") {
    const Kind& k = kKinds[0];  // the Stalchild: A sinks (96), A again rises (95)
    REQUIRE(k.a_frames == 72);
    Driver d(k);
    Run(d, LinkPad(0.0f), 1, 4);
    Pad p = LinkPad(0.0f);
    p.sink = true;
    auto m = d.Step(p, 5, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kDisappear);
    CHECK_FALSE(m->place);
    d.Answer(true, 5);
    CHECK(d.Sunk());
    CHECK(Run(d, LinkPad(1.0f), 6, 79, verb::kDisappear).empty());  // sinking, then sunk: Link runs, nothing asked
    Pad b = LinkPad(1.0f);
    b.attack = true;
    CHECK_FALSE(d.Step(b, 80, Slot{verb::kDisappear, false}));  // B does nothing sunk
    p = LinkPad(1.0f);
    p.sink = true;
    m = d.Step(p, 90, Slot{verb::kDisappear, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kAppear);
    d.Answer(true, 90);
    CHECK_FALSE(d.Sunk());
    CHECK(Run(d, LinkPad(1.0f), 91, 161, verb::kAppear).empty());
    m = d.Step(LinkPad(1.0f), 162, Slot{verb::kAppear, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);
}

TEST_CASE("enemy forms P2 native: a hit reaction plays whole, nothing asked until it leaves") {
    Driver d(Row("CoopForm_Wolfos"));
    Run(d, LinkPad(0.0f), 1, 9);
    Pad p = LinkPad(1.0f);
    p.attack = true;
    for (std::uint64_t f = 10; f < 20; ++f) {
        CHECK_FALSE(d.Step(p, f, Slot{verb::kInterruptSmallHit, true}));
        p.attack = false;
    }
    const auto m = d.Step(LinkPad(1.0f), 20, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kBasicAttack);  // the press kept for its end (10 frames old)
}

TEST_CASE("enemy forms P2 native: a made form asks its Appear first, it plays kAppearFrames, then the want") {
    const Kind& k = Row("CoopForm_Wolfos");
    REQUIRE(k.appear == verb::kAppear);
    Driver d(k);
    d.Start();
    auto m = d.Step(LinkPad(1.0f), 1, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kAppear);
    d.Answer(false, 1);  // busy: asked again
    m = d.Step(LinkPad(1.0f), 2, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kAppear);
    d.Answer(true, 2);
    CHECK(Run(d, LinkPad(1.0f), 3, 2 + Driver::kAppearFrames - 1, verb::kAppear).empty());
    m = d.Step(LinkPad(1.0f), 2 + Driver::kAppearFrames, Slot{verb::kAppear, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);
    // A kind without Appear asks the want at once.
    Driver r(Row("CoopForm_ReDead"));
    r.Start();
    m = r.Step(LinkPad(0.0f), 1, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kWait);
    // A refused Appear is dropped: the next Step asks the want.
    Driver e(k);
    e.Start();
    REQUIRE(e.Step(LinkPad(0.0f), 1)->verb == verb::kAppear);
    e.Refused();
    m = e.Step(LinkPad(0.0f), 2);
    REQUIRE(m);
    CHECK(m->verb == verb::kWait);
    CHECK_FALSE(e.Playing());
    // Every kind's Appear is 95 or nothing.
    for (const Kind& each : kKinds) {
        CHECK((each.appear == 0 || each.appear == verb::kAppear));
    }
}

// design-forms-pvp-hit P2: a PvP strike applied on our form asks its small-hit reaction once (Pad::hit), cutting an
// ability that plays; it plays kHitFrames with nothing asked, then the want. No hit, no reaction; a kind whose root
// refused it never asks it again; sunk, none.
TEST_CASE("forms pvp hit P2: a hit on our form asks its small-hit reaction once, then the want") {
    const Kind& k = Row("CoopForm_Wolfos");
    Driver d(k);
    Run(d, LinkPad(1.0f), 1, 20);  // settled on the want (Run)
    CHECK(Run(d, LinkPad(1.0f), 21, 40, verb::kRun).empty());  // no hit: nothing asked
    Pad hit = LinkPad(1.0f);
    hit.hit = true;
    auto m = d.Step(hit, 41, Slot{verb::kRun, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kInterruptSmallHit);
    CHECK_FALSE(m->place);  // (a reaction goes nowhere)
    d.Answer(true, 41);
    CHECK(d.Playing());
    CHECK(Run(d, LinkPad(1.0f), 42, 41 + Driver::kHitFrames - 1, verb::kInterruptSmallHit).empty());
    m = d.Step(LinkPad(1.0f), 41 + Driver::kHitFrames, Slot{verb::kInterruptSmallHit, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kRun);  // the want again
    d.Answer(true, 41 + Driver::kHitFrames);

    // A hit while an attack plays cuts it (as a hit enemy's own reaction does).
    Pad attack = LinkPad(0.0f);
    attack.attack = true;
    std::uint64_t f = 100;
    m = d.Step(attack, f, Slot{verb::kRun, false});
    REQUIRE(m);
    REQUIRE(m->verb == k.attack);
    d.Answer(true, f);
    hit = LinkPad(0.0f);
    hit.hit = true;
    m = d.Step(hit, f + 3, Slot{k.attack, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kInterruptSmallHit);
    const auto ended = d.TakeEnded();
    REQUIRE(ended);
    CHECK(ended->verb == k.attack);

    // Refused by the game (its action root lacks it): never asked again for this form; the hearts path is the glue's.
    d.Refused();
    CHECK(d.HitRefused());
    hit.hit = true;
    m = d.Step(hit, f + 10, Slot{verb::kWait, false});
    CHECK((!m || m->verb != verb::kInterruptSmallHit));
}

TEST_CASE("enemy forms P2 native: a refused move is never asked every frame") {
    // A refused attack is not asked again by itself.
    Driver e(Row("CoopForm_Wolfos"));
    Pad q = LinkPad(0.0f);
    q.attack = true;
    REQUIRE(e.Step(q, 1, Slot{verb::kWait, false})->verb == verb::kBasicAttack);
    e.Refused();
    const auto m = e.Step(LinkPad(0.0f), 2, Slot{verb::kWait, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kWait);  // (the want, never the refused attack)
    // A refused locomotion verb waits for the re-ask rule.
    Driver d(Row("CoopForm_Wolfos"));
    REQUIRE(d.Step(LinkPad(0.0f), 1, Slot{verb::kWalk, false})->verb == verb::kWait);
    d.Refused();
    int asks = 0;
    for (std::uint64_t f = 2; f <= 31; ++f) {
        if (d.Step(LinkPad(0.0f), f, Slot{verb::kWalk, false})) {
            ++asks;
            d.Refused();
        }
    }
    CHECK(asks == 1);  // at frame 31 only
}

TEST_CASE("enemy forms P2 native: every move a kind maps has a frame count, none without a move") {
    for (const Kind& k : kKinds) {
        CAPTURE(k.actor);
        CHECK((k.attack != 0) == (k.attack_frames != 0));
        CHECK((k.a_verb != 0) == (k.a_frames != 0));
        CHECK((k.r_verb != 0) == (k.r_frames != 0));
        // (the old ms at 60 a second: whole frames between 0.5 s and 2 s)
        for (const std::uint64_t f : {k.attack_frames, k.a_frames, k.r_frames}) {
            CHECK((f == 0 || (f >= 30 && f <= 120)));
        }
    }
}

// design-form-move P2 (4)-(5): an ability ends with the form's own animation (else its kind's count); Link has no
// stick while it plays; a walk-only kind caps the stick Link gets.
namespace {
// Takes Wolfos's attack (60 frames) at frame 10 after standing; the Driver.
Driver Attacking(float stick = 0.0f) {
    Driver d(Row("CoopForm_Wolfos"));
    Run(d, LinkPad(stick), 1, 9);
    Pad p = LinkPad(stick);
    p.attack = true;
    REQUIRE(d.Step(p, 10, Slot{verb::kWait, false}));
    d.Answer(true, 10);
    REQUIRE(d.Playing());
    return d;
}
Pad AnimPad(float stick, std::optional<std::string> command, std::optional<float> frame) {
    Pad p = LinkPad(stick);
    p.anim_command = std::move(command);
    p.anim_frame = frame;
    return p;
}
}  // namespace

TEST_CASE("form move P2: an ability's frame advancing keeps it playing; held 3 calls ends it") {
    Driver d = Attacking();
    // Frames 11..39: the clip advances one a call.
    for (std::uint64_t f = 11; f <= 39; ++f) {
        CAPTURE(f);
        CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", static_cast<float>(f - 10)), f, Slot{verb::kBasicAttack, false}));
    }
    CHECK(d.StickZero());
    // It ends (the frame stays 29): 3 held calls (40, 41, 42) end it at 42, long before the count (70).
    CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", 29.0f), 40, Slot{verb::kBasicAttack, false}));
    CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", 29.0f), 41, Slot{verb::kBasicAttack, false}));
    const auto m = d.Step(AnimPad(0.0f, "Attack", 29.0f), 42, Slot{verb::kBasicAttack, false});
    REQUIRE(m);
    CHECK(m->verb == verb::kWait);
    const auto ended = d.TakeEnded();
    REQUIRE(ended);
    CHECK(ended->by == Driver::EndBy::frame_held);
    CHECK(ended->frames == 32);
    REQUIRE(ended->command);
    CHECK(*ended->command == "Attack");
    CHECK_FALSE(d.StickZero());  // Link has the stick again the frame it ends
}

TEST_CASE("form move P2: a command change ends an ability, a frame going back too, never before 12 calls") {
    {
        Driver d = Attacking();
        for (std::uint64_t f = 11; f <= 19; ++f) {
            CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", static_cast<float>(f)), f, Slot{verb::kBasicAttack, false}));
        }
        // Frame 20 (10 calls): another command already, but under kAnimMinFrames: it plays on until 22.
        CHECK_FALSE(d.Step(AnimPad(0.0f, "Wait", 0.0f), 20, Slot{verb::kBasicAttack, false}));
        CHECK_FALSE(d.Step(AnimPad(0.0f, "Wait", 1.0f), 21, Slot{verb::kBasicAttack, false}));
        const auto m = d.Step(AnimPad(0.0f, "Wait", 2.0f), 22, Slot{verb::kBasicAttack, false});
        REQUIRE(m);
        const auto ended = d.TakeEnded();
        REQUIRE(ended);
        CHECK(ended->by == Driver::EndBy::command);
        CHECK(ended->frames == Driver::kAnimMinFrames);
    }
    {
        Driver d = Attacking();
        for (std::uint64_t f = 11; f <= 29; ++f) {
            CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", static_cast<float>(f)), f, Slot{verb::kBasicAttack, false}));
        }
        REQUIRE(d.Step(AnimPad(0.0f, "Attack", 0.0f), 30, Slot{verb::kBasicAttack, false}));  // looped
        const auto ended = d.TakeEnded();
        REQUIRE(ended);
        CHECK(ended->by == Driver::EndBy::frame_back);
    }
    {
        // A clip that holds its frame from the start: still not over before 12 calls.
        Driver d = Attacking();
        for (std::uint64_t f = 11; f <= 21; ++f) {
            CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", 5.0f), f, Slot{verb::kBasicAttack, false}));
        }
        REQUIRE(d.Step(AnimPad(0.0f, "Attack", 5.0f), 22, Slot{verb::kBasicAttack, false}));
        CHECK(d.TakeEnded()->by == Driver::EndBy::frame_held);
    }
}

TEST_CASE("form move P2: an unread animation ends by the count, a read one never past 2 x the count") {
    {
        Driver d = Attacking();
        CHECK(Run(d, LinkPad(0.0f), 11, 69, verb::kBasicAttack).empty());
        REQUIRE(d.Step(LinkPad(0.0f), 70, Slot{verb::kBasicAttack, false}));
        const auto ended = d.TakeEnded();
        REQUIRE(ended);
        CHECK(ended->by == Driver::EndBy::count);
        CHECK(ended->frames == 60);
        CHECK_FALSE(ended->command);
    }
    {
        // Its frame advances for ever (a pose with a running counter): the cap, 2 x 60.
        Driver d = Attacking();
        for (std::uint64_t f = 11; f <= 129; ++f) {
            CAPTURE(f);
            CHECK_FALSE(d.Step(AnimPad(0.0f, "Attack", static_cast<float>(f)), f, Slot{verb::kBasicAttack, false}));
        }
        REQUIRE(d.Step(AnimPad(0.0f, "Attack", 130.0f), 130, Slot{verb::kBasicAttack, false}));
        const auto ended = d.TakeEnded();
        REQUIRE(ended);
        CHECK(ended->by == Driver::EndBy::cap);
        CHECK(ended->frames == Driver::kAnimCapTimes * 60);
    }
}

TEST_CASE("form move P2: the stick held through an ability: its end frame asks the kind's Run, no Wait between") {
    Driver d = Attacking(1.0f);  // (the want is Run from the start; the attack cut it)
    for (std::uint64_t f = 11; f <= 30; ++f) {
        CHECK_FALSE(d.Step(AnimPad(1.0f, "Attack", static_cast<float>(f)), f, Slot{verb::kBasicAttack, false}));
    }
    std::vector<Move> asks;
    for (std::uint64_t f = 31; f <= 40; ++f) {
        if (auto m = d.Step(AnimPad(1.0f, "Attack", 30.0f), f, Slot{verb::kBasicAttack, false})) {
            asks.push_back(*m);
            d.Answer(true, f);
        }
    }
    REQUIRE(asks.size() == 1);
    CHECK(asks[0].verb == verb::kRun);
    // A walk-only kind's want at full stick after its ability: Walk.
    Driver m(Row("CoopForm_Moblin"));
    CHECK(m.WantFor(1.0f) == verb::kWalk);
}

TEST_CASE("form move P2: Link's stick is zero while an ability plays, not in a hit reaction, back at its end") {
    Driver d = Attacking();
    CHECK(d.StickZero());
    CHECK(Run(d, LinkPad(0.0f), 11, 69, verb::kBasicAttack).empty());
    CHECK(d.StickZero());
    REQUIRE(d.Step(LinkPad(0.0f), 70, Slot{verb::kBasicAttack, false}));
    CHECK_FALSE(d.StickZero());
    // The form ends mid-ability (a new form starts a new Driver; the caller publishes "no form" the same frame).
    Driver e = Attacking();
    CHECK(e.StickZero());
    e.Reset();
    CHECK_FALSE(e.StickZero());
    // A hit reaction: the stick stays Link's.
    Driver h(Row("CoopForm_Wolfos"));
    Run(h, LinkPad(0.0f), 1, 9);
    Pad hit = LinkPad(0.0f);
    hit.hit = true;
    const auto r = h.Step(hit, 10, Slot{verb::kWait, false});
    REQUIRE(r);
    REQUIRE(r->verb == verb::kInterruptSmallHit);
    h.Answer(true, 10);
    CHECK(h.Playing());
    CHECK_FALSE(h.StickZero());
}

TEST_CASE("form move P2: the stick Link gets: zero in an ability, capped at 0.70 for walk-only kinds, else as it is") {
    const float full = CoopEnemyFormsGame::pad::kStickMax;
    CHECK(StickForLink(32767, 0, full, true, false) == std::array<std::int32_t, 2>{0, 0});
    CHECK(StickForLink(-20000, 15000, full, true, true) == std::array<std::int32_t, 2>{0, 0});
    // Moblin (walk-only), full stick up-right: length 0.70, same direction.
    const auto c = StickForLink(23170, 23170, full, false, Driver::WalkOnly(Row("CoopForm_Moblin")));
    CHECK(StickLength(c[0], c[1], full) == doctest::Approx(Driver::kWalkOnlyStick).epsilon(1e-3));
    CHECK(c[0] == c[1]);
    CHECK(c[0] > 0);
    const auto f = StickForLink(32767, 0, full, false, true);
    CHECK(f[0] == static_cast<std::int32_t>(std::lround(32767 * 0.70)));
    CHECK(f[1] == 0);
    // Under the cap: as it is.
    CHECK(StickForLink(16000, 0, full, false, true) == std::array<std::int32_t, 2>{16000, 0});
    // Stalfos (walk = Run) and Wolfos (has Run): never capped.
    CHECK(StickForLink(32767, 0, full, false, Driver::WalkOnly(Row("CoopForm_Stalfos"))) ==
          std::array<std::int32_t, 2>{32767, 0});
    CHECK(StickForLink(32767, 0, full, false, Driver::WalkOnly(Row("CoopForm_Wolfos"))) ==
          std::array<std::int32_t, 2>{32767, 0});
    CHECK(Driver(Row("CoopForm_Stalfos")).WantFor(StickLength(32767, 0, full)) == verb::kRun);
    // The want of a capped Moblin is Walk, as Link (under 0.75) walks.
    CHECK(Driver(Row("CoopForm_Moblin")).WantFor(StickLength(c[0], c[1], full)) == verb::kWalk);
    CHECK(StickLength(32767, 32767, full) == 1.0f);  // (clamped)
    CHECK(StickLength(0, 0, full) == 0.0f);
    CHECK(StickLength(100, 0, 0.0f) == 0.0f);
}

TEST_CASE("form move P2: no wall-clock speed is left in the form caller (source check)") {
    std::ifstream f(std::filesystem::path(COOP_TEST_SOURCE_DIR) / ".." / "lichii" / "hook" /
                        "coop_enemy_forms_game.cpp",
                    std::ios::binary);
    REQUIRE(f);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (const char* gone : {"steady_clock", "LinkTrail", "link_speed_", "TopFor", "TopAfter", "kBsaSlotStatus",
                             "NoteStatus", "form speed"}) {
        CAPTURE(gone);
        CHECK(text.find(gone) == std::string::npos);
    }
}
