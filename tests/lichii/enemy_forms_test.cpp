// Tests for enemy forms' pure part (lichii/hook/coop_enemy_forms.cpp, row 342).
#include <doctest/doctest.h>

#include <cmath>
#include <optional>
#include <ostream>
#include <set>
#include <string>

#include "coop_enemy_forms.h"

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
