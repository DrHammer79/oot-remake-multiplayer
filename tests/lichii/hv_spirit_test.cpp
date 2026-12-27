// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "coop_enemy_forms.h"
#include "coop_form_copies.h"
#include "coop_ground_ray.h"
#include "coop_hv_life.h"
#include "coop_hv_navi.h"
#include "coop_hv_spirit.h"
#include "coop_hv_spirit_game.h"

namespace {

namespace sp = CoopHvSpirit;
namespace action = CoopEnemyForms::action;

CoopDbno::Teammate Hero(std::uint8_t number, float x) {
    CoopDbno::Teammate t;
    t.number = number;
    t.in_game = true;
    t.scene = "Field";
    t.position = CoopDbno::Vec3{x, 0.0f, 0.0f};
    return t;
}

sp::Input At(std::uint64_t now_ms, const std::vector<CoopDbno::Teammate>& heroes) {
    sp::Input in;
    in.now_ms = now_ms;
    in.villain = true;
    in.free = true;
    in.hop_wait_ms = 3000;
    in.heroes = heroes;
    in.scene = "Field";
    return in;
}

}  // namespace

TEST_CASE("hv spirit: starts beside a Hero, and not again when beside one") {
    // No Hero in our scene: the pick moves to the lowest number (another scene's place is not ours to compare).
    std::vector<CoopDbno::Teammate> heroes{Hero(3, 40.0f), Hero(2, 90.0f)};
    for (auto& t : heroes) t.scene = "Dungeon";
    sp::Spirit s;
    CHECK(s.Step(At(0, heroes)).hop_to == 2);
    CHECK(s.Step(At(16, heroes)).hop_to == 0);  // asked once
    auto in = At(100, heroes);
    in.moved = false;  // refused (the Hero is busy): again after a short wait
    CHECK(s.Step(in).hop_to == 0);
    CHECK(s.Step(At(100 + sp::kRetryMs, heroes)).hop_to == 2);
    // Thrown out of an enemy next to a Hero: nothing to move.
    const std::vector<CoopDbno::Teammate> near{Hero(2, 5.0f)};
    auto out_of = At(9000, near);
    out_of.thrown_out = true;
    CHECK(s.Step(out_of).hop_to == 0);
    CHECK(s.At() == 2);
    // Thrown out far from the Heroes of our scene: the nearest one of them.
    const std::vector<CoopDbno::Teammate> far{Hero(2, 90.0f), Hero(3, 40.0f)};
    out_of = At(20000, far);
    out_of.thrown_out = true;
    CHECK(s.Step(out_of).hop_to == 3);
}

// design-hv-villain-world-0143 V1 (Q3, row 941 "when switching between hero and villain enemies in the room respawn"):
// a side pick with a Hero in our scene moves nobody, near or far, downed or not; the move into another dungeon room
// was what loaded the room again.
TEST_CASE("hv spirit: a side pick with a Hero in the scene moves nobody") {
    std::vector<CoopDbno::Teammate> heroes{Hero(2, 90.0f), Hero(3, 40.0f)};
    heroes[1].state = CoopDbno::State::downed;
    sp::Spirit s;
    auto menu = At(0, heroes);
    menu.free = false;  // (the side row's menu still open)
    CHECK(s.Step(menu).hop_to == 0);
    CHECK(s.Step(At(100, heroes)).hop_to == 0);
    CHECK(s.At() == 3);  // (the nearest: the hop button goes on from it)
    CHECK(s.Step(At(5000, heroes)).hop_to == 0);  // nothing owed after
    // Hero again, then Villain again with the Heroes in another scene: today's move.
    auto hero = At(6000, heroes);
    hero.villain = false;
    s.Step(hero);
    for (auto& t : heroes) t.scene = "Dungeon";
    CHECK(s.Step(At(7000, heroes)).hop_to == 2);
    // A fall after a pick that moved nobody still goes back to a Hero.
    std::vector<CoopDbno::Teammate> here{Hero(2, 60.0f)};
    sp::Spirit f;
    auto in = At(0, here);
    in.life = 12;
    CHECK(f.Step(in).hop_to == 0);
    in = At(500, here);
    in.life = 8;
    CHECK(f.Step(in).hop_to == 2);
}

TEST_CASE("hv spirit: yields in an event or a menu, the pad whole but the forms button") {
    sp::Yield y;
    sp::YieldInput in;
    in.spirit = true;
    in.free = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    in.free = false;  // a text box (a first rupee's), a shop, the pause menu
    CHECK(y.Step(in) == sp::YieldWhy::event_or_menu);
    in.free = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    in.spirit = false;
    in.free = false;
    CHECK(y.Step(in) == sp::YieldWhy::none);  // (not a spirit: nothing of ours to yield)
    namespace g = CoopHvSpiritGame;
    namespace pad = CoopEnemyFormsGame::pad;
    const std::uint64_t all = pad::a | pad::b | pad::x | pad::y | pad::stick_l | pad::stick_l_dirs | pad::plus;
    CHECK(g::YieldPad(all, true, false) == (all & ~pad::stick_l));
    CHECK(g::YieldPad(all, false, false) == g::SpiritPad(all, false));
    CHECK(g::YieldPad(all, false, true) == g::SpiritPad(all, true));
    // design-form-buttons-0143: the forms button chosen (right stick) is the one a yielding spirit keeps from the game
    CHECK(g::YieldPad(all, true, false, pad::stick_r) == (all & ~pad::stick_r));
    CHECK(g::YieldPad(all, false, false, pad::stick_r) == g::SpiritPad(all, false, pad::stick_r));
}

TEST_CASE("hv spirit: A at a ladder or crawlspace yields for Link's own act, until he is on the ground again") {
    sp::Yield y;
    sp::YieldInput in;
    in.spirit = true;
    in.free = true;
    in.now_ms = 0;
    in.a_act = true;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    in.a_act = false;
    in.now_ms = 100;
    in.movable = false;  // ClimbLadder, Climb, Crawl (234)
    for (int i = 0; i < 300; ++i, in.now_ms += 16) CHECK(y.Step(in) == sp::YieldWhy::act);  // a long ladder
    in.movable = true;  // off at the top
    for (int i = 1; i < sp::kActGroundFrames; ++i) CHECK(y.Step(in) == sp::YieldWhy::act);
    CHECK(y.Step(in) == sp::YieldWhy::none);  // flight again
    // A text box during the act: event first, the act still counted.
    in.a_act = true;
    in.movable = true;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    in.a_act = false;
    in.movable = false;
    in.free = false;
    CHECK(y.Step(in) == sp::YieldWhy::event_or_menu);
    in.free = true;
    CHECK(y.Step(in) == sp::YieldWhy::act);
}

TEST_CASE("hv spirit: an act that never starts ends after a second, a void-out ends it at once") {
    sp::Yield y;
    sp::YieldInput in;
    in.spirit = true;
    in.free = true;
    in.now_ms = 1000;
    in.a_act = true;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    in.a_act = false;
    in.now_ms = 1000 + sp::kActNeverMs - 1;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    in.now_ms = 1000 + sp::kActNeverMs;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    in.a_act = true;
    y.Step(in);
    in.a_act = false;
    in.movable = false;
    y.Step(in);
    in.void_out = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    // The spirit ending mid-act (back to Hero, into an enemy): nothing left over.
    in.void_out = false;
    in.a_act = true;
    y.Step(in);
    in.a_act = false;
    in.spirit = false;
    y.Step(in);
    in.spirit = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    CHECK_FALSE(y.InAct());
}

TEST_CASE("hv spirit: a load gives the spirit a new fairy (A314)") {
    // Lane NEXT2-233: two map changes as one spirit, and the fairy was gone on both screens: its body's key is made once.
    sp::Yield y;
    sp::Spell s;
    sp::YieldInput in;
    in.free = true;
    auto step = [&](const char* scene, bool spirit) {
        in.now_ms += 16;
        in.scene = scene;
        in.spirit = spirit;
        y.Step(in);
        return s.Step(spirit, y.Arrivals());
    };
    CHECK(step("A", false) == 0);
    CHECK(step("A", true) == 1);
    CHECK(step("A", true) == 1);
    CHECK(step("B", true) == 2);   // another scene
    CHECK(step("B", true) == 2);
    step("", true);
    in.now_ms += sp::kArrivalBlankMs;
    CHECK(step("B", true) == 3);   // the same one loaded again (Try Again)
    CHECK(step("C", false) == 3);  // no spirit: none
    CHECK(step("C", true) == 4);
}

TEST_CASE("hv spirit: in flight the game starts no climb by itself, one under way is the spirit's own act") {
    using CoopLiftPlayer::HeldAsk;
    for (const std::int32_t verb : {25, 29, 68, 70, 71}) {  // CliffHold, its jump, Clamber, Climb (vines), ClimbLadder
        CAPTURE(verb);
        CHECK(sp::ClimbAsk(true, verb, 1) == HeldAsk::to_wait);
        CHECK(sp::ClimbAsk(true, verb, 40) == HeldAsk::taken);  // (in Wait already)
        CHECK(sp::ClimbAsk(false, verb, 1) == HeldAsk::pass);   // (a Hero, an event, his own climb)
    }
    for (const std::int32_t verb : {1, 4, 33, 40, 84, 234}) CHECK(sp::ClimbAsk(true, verb, 1) == HeldAsk::pass);
    // A refused grab of vines or a ladder offers the climb for a moment; a ledge's does not (NEXT343).
    for (const std::int32_t verb : {70, 71}) CHECK(sp::OffersClimb(verb));
    for (const std::int32_t verb : {0, 25, 29, 68}) CHECK_FALSE(sp::OffersClimb(verb));
    CHECK_FALSE(sp::ClimbOffered(0, 100));
    CHECK(sp::ClimbOffered(1000, 1000 + sp::kClimbOfferMs - 1));
    CHECK_FALSE(sp::ClimbOffered(1000, 1000 + sp::kClimbOfferMs));
    // Made a spirit on the vines: an act, so the pad is the game's and he is not in flight.
    sp::Yield y;
    sp::YieldInput in;
    in.spirit = in.free = in.climbing = true;
    in.movable = false;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    CHECK(sp::PadIsGames(sp::YieldWhy::act));
    for (int i = 0; i < 200; ++i, in.now_ms += 16) CHECK(y.Step(in) == sp::YieldWhy::act);
    // Let go in the air: flight at once, no fall through the floor.
    in.climbing = false;
    in.in_air = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    CHECK(y.Step(in) == sp::YieldWhy::none);
    // A at a prompt with the air's verb still read: the act waits for the climb.
    in.a_act = true;
    CHECK(y.Step(in) == sp::YieldWhy::act);
    in.a_act = false;
    CHECK(y.Step(in) == sp::YieldWhy::act);
}

TEST_CASE("hv spirit: after a load the spirit yields until the arrival event is over") {
    sp::Yield y;
    sp::YieldInput in;
    in.scene = "FirstMap";
    in.free = true;
    y.Step(in);
    in.now_ms = sp::kArrivalMs;
    y.Step(in);  // (no spirit yet: the first arrival is over all the same)
    in.spirit = true;
    in.now_ms += 100;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    // The order in the log of the game that fell: the load, free, the event about 1.2 s later, free.
    in.free = false;
    in.scene = {};
    CHECK(y.Step(in) == sp::YieldWhy::event_or_menu);
    in.now_ms += 3000;
    in.scene = "KokiriForest_Child";
    CHECK(y.Step(in) == sp::YieldWhy::event_or_menu);
    in.free = true;
    for (int i = 0; i < 70; ++i, in.now_ms += 16) CHECK(y.Step(in) == sp::YieldWhy::arrival);  // no flight here
    in.free = false;
    CHECK(y.Step(in) == sp::YieldWhy::event_or_menu);
    in.now_ms += 5000;
    in.free = true;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    // A short gap in the reading is no load; the same scene loaded again is.
    in.scene = {};
    y.Step(in);
    in.now_ms += sp::kArrivalBlankMs - 1;
    in.scene = "KokiriForest_Child";
    CHECK(y.Step(in) == sp::YieldWhy::none);
    in.scene = {};
    y.Step(in);
    in.now_ms += sp::kArrivalBlankMs;
    in.scene = "KokiriForest_Child";
    CHECK(y.Step(in) == sp::YieldWhy::arrival);
    // No event on this arrival: flight after kArrivalMs.
    in.now_ms += sp::kArrivalMs - 1;
    CHECK(y.Step(in) == sp::YieldWhy::arrival);
    in.now_ms += 1;
    CHECK(y.Step(in) == sp::YieldWhy::none);
    // A spirit from between the load and the event on: the same.
    in.spirit = false;
    in.scene = "SecondMap";
    CHECK(y.Step(in) == sp::YieldWhy::none);
    in.spirit = true;
    CHECK(y.Step(in) == sp::YieldWhy::arrival);
    CHECK(sp::YieldName(sp::YieldWhy::arrival) == "arrival");
    CHECK_FALSE(sp::PadIsGames(sp::YieldWhy::arrival));  // (A opens and takes nothing meanwhile)
    CHECK(sp::PadIsGames(sp::YieldWhy::event_or_menu));
    CHECK(sp::PadIsGames(sp::YieldWhy::act));
}

TEST_CASE("hv spirit: an event or a menu changes nothing on our Link's body (A324)") {
    using W = sp::BodyWant;
    const W hero{}, flying{true, true}, grounded{true, false};
    // The order in the log of the game that fell: the box open, then the side; it closes.
    {
        sp::BodyHold b;
        CHECK(b.Step(false, false, 1, hero) == hero);
        CHECK(b.Step(true, false, 1, hero) == hero);
        for (int i = 0; i < 300; ++i) CHECK(b.Step(true, false, 1, grounded) == hero);  // (as the game has him)
        CHECK_FALSE(b.Held());
        CHECK(b.Step(false, false, 1, flying) == flying);
        // A box over the spirit in flight: he hovers. A Hero again under it: given back once it is over.
        CHECK(b.Step(true, false, 1, grounded) == flying);
        CHECK(b.Step(true, false, 1, hero) == flying);
        CHECK(b.Held());
        CHECK(b.Step(false, false, 1, hero) == hero);
        CHECK_FALSE(b.Held());
    }
    // On a ladder or in a crawlspace, then an event: he stays on it; once he is off it, he flies.
    {
        sp::BodyHold b;
        b.Step(false, false, 1, grounded);
        CHECK(b.Step(true, false, 1, grounded, false, true) == grounded);
        CHECK(b.Step(true, false, 1, grounded, false, false) == flying);
    }
    // ... a load under the event: the new Link flies.
    {
        sp::BodyHold b;
        b.Step(false, false, 1, grounded);
        CHECK(b.Step(true, false, 1, grounded, false, true) == grounded);
        CHECK(b.Step(true, false, 2, grounded, false, true) == flying);
        CHECK(b.Step(true, false, 2, grounded, false, false) == flying);
    }
    // NEXT2-275: a load, some free frames (the arrival's yield), then the arrival's event. Hidden he always flies.
    {
        sp::BodyHold b;
        CHECK(sp::WantsFlight(true, sp::YieldWhy::arrival));
        CHECK_FALSE(sp::WantsFlight(true, sp::YieldWhy::act));
        CHECK_FALSE(sp::WantsFlight(false, sp::YieldWhy::none));
        const W arrival{true, sp::WantsFlight(true, sp::YieldWhy::arrival)};
        CHECK(b.Step(true, false, 1, flying, true) == hero);    // (the map change's event: he stands)
        CHECK(b.Step(false, false, 2, arrival) == flying);      // (loaded, free)
        for (int i = 0; i < 300; ++i) CHECK(b.Step(true, false, 2, arrival) == flying);
    }
    // In an enemy as it opens: the form's anchor has him, and its end under the event is flight.
    {
        sp::BodyHold b;
        b.Step(false, true, 1, grounded);
        CHECK(b.Step(true, true, 1, grounded) == grounded);
        CHECK(b.Step(true, false, 1, grounded) == flying);
    }
    // A Hero's own form (nothing hidden by the spirit) ending under one: never ours.
    {
        sp::BodyHold b;
        b.Step(false, true, 1, hero);
        CHECK(b.Step(true, false, 2, hero) == hero);
    }
}

TEST_CASE("hv spirit: an event that waits for our Link to stand ends his flight, a text box does not (A324)") {
    using W = sp::BodyWant;
    const W flying{true, true}, games{};  // games: seen, hit and with his weight, as a Hero
    CHECK(sp::GroundEventOf("Dm_SY_BancChangeGo") == sp::GroundEvent::map_change);
    CHECK(sp::GroundEventOf("Dm_SY_BancChangeGo_RunningRace") == sp::GroundEvent::map_change);
    CHECK(sp::GroundEventOf("HidingHole_Entry_01") == sp::GroundEvent::other);
    CHECK(sp::GroundEventOf("SageOfSpirit_Navi_LeaveDungeon") == sp::GroundEvent::other);
    for (const char* n : {"Dm_SY_BancChangeArrive", "DmF_SY_FallDown", "Npc_Hylia_051_Child_D_N", ""}) {
        CHECK(sp::GroundEventOf(n) == sp::GroundEvent::no);
    }
    struct Rig {
        sp::BodyHold body;
        sp::GroundNeed need;
        W Frame(bool event, std::uint32_t arrivals, const char* asked = nullptr) {
            need.Step(event, arrivals);
            if (asked != nullptr) need.Asked(asked);
            return body.Step(event, false, arrivals, event ? W{true, false} : W{true, true}, need.On());
        }
    };
    // In flight, a map change: the flight ends as its request is read, some frames into the event, and stays off.
    {
        Rig r;
        CHECK(r.Frame(false, 1) == flying);
        CHECK(r.Frame(true, 1) == flying);
        CHECK(r.Frame(true, 1, "Dm_SY_BancChangeGo") == games);
        for (int i = 0; i < 300; ++i) CHECK(r.Frame(true, 1) == games);
        // The load: a new Link flies, and the arrival's own event changes nothing.
        CHECK(r.Frame(true, 2) == flying);
        CHECK(r.Frame(true, 2, "Dm_SY_BancChangeArrive") == flying);
    }
    // A Hero again under it: after the load nothing of ours is put on him.
    {
        Rig r;
        r.Frame(false, 1);
        CHECK(r.Frame(true, 1, "Dm_SY_BancChangeGo") == games);
        r.need.Step(true, 2);
        CHECK(r.body.Step(true, false, 2, W{}, r.need.On()) == games);
        CHECK_FALSE(r.body.Held());
    }
    // The request read just before the event is seen to run.
    {
        Rig r;
        CHECK(r.Frame(false, 1, "Dm_SY_BancChangeGo") == flying);
        CHECK(r.Frame(false, 1) == flying);
        CHECK(r.Frame(true, 1) == games);
    }
    // A text box: he hovers, also one opened after such an event is over.
    {
        Rig r;
        r.Frame(false, 1);
        for (int i = 0; i < 300; ++i) CHECK(r.Frame(true, 1, i == 0 ? "Npc_Hylia_051_Child_D_N" : nullptr) == flying);
        CHECK(r.Frame(true, 1, "HidingHole_Entry_01") == games);
        for (int i = 0; i < sp::GroundNeed::kFreeFrames; ++i) CHECK(r.Frame(false, 1) == flying);
        CHECK(r.Frame(true, 1) == flying);
    }
}

TEST_CASE("hv spirit: the side change line (L2) and the buttons line") {
    CHECK(sp::SideLine(true, std::nullopt, 2, 1, 7, 7) ==
          "hv side: now villain; moved no; difficulty count 2 -> 1; enemies live 7 / 7");
    sp::SideMove m;
    m.player = 2;
    m.distance_m = 41.25f;
    m.same_scene = false;
    CHECK(sp::SideLine(false, m, 1, 2, 7, 3) ==
          "hv side: now hero; moved beside player 2, 41.2 m, same scene n; difficulty count 1 -> 2; enemies live 7 / 3");
    CHECK(std::string(sp::kButtonsLine).find("X up") != std::string::npos);
}

TEST_CASE("hv spirit: alone in a boss room, a Hero just outside the door still moves it out") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 5.0f)};
    sp::Spirit s;
    CHECK(s.Step(At(0, heroes)).hop_to == 0);  // beside: nothing to move
    auto in = At(100, heroes);
    in.boss_room_alone = true;
    CHECK(s.Step(in).hop_to == 2);
}

TEST_CASE("hv spirit: the button cycles the Heroes, with the host's wait") {
    std::vector<CoopDbno::Teammate> heroes{Hero(4, 2.0f), Hero(2, 50.0f), Hero(3, 60.0f)};
    heroes[2].state = CoopDbno::State::downed;  // a downed Hero is passed over
    sp::Spirit s;
    s.Step(At(0, heroes));
    CHECK(s.At() == 4);
    const auto press = [&](std::uint64_t now) {
        auto in = At(now, heroes);
        in.button = true;
        const sp::Output out = s.Step(in);
        s.Step(At(now + 16, heroes));  // let go
        return out;
    };
    CHECK(press(1000).hop_to == 2);  // wraps to the lowest number
    const sp::Output early = press(2000);
    CHECK(early.hop_to == 0);
    CHECK(early.wait_ms == 2000);
    CHECK(early.refused == sp::HopRefused::wait);
    CHECK(sp::HopLine(early) == "Hop: wait 2 s");
    CHECK(sp::HopLine(press(2500)) == "Hop: wait 2 s");  // 1.5 s left, rounded up
    CHECK(press(4000).hop_to == 4);
    auto zero = At(4100, heroes);
    zero.button = true;
    zero.hop_wait_ms = 0;  // the host set no wait
    const sp::Output hop = s.Step(zero);
    CHECK(hop.hop_to == 2);
    CHECK(sp::HopLine(hop).empty());
}

TEST_CASE("hv spirit: a hop the game never took is followed by a pause, for a press and for an owed move (A322)") {
    std::vector<CoopDbno::Teammate> heroes{Hero(2, 40.0f)};
    heroes[0].scene = "Dungeon";
    for (const bool owed : {true, false}) {
        sp::Spirit s;
        CHECK(s.Step(At(0, heroes)).hop_to == 2);  // the owed one
        auto in = At(100, heroes);
        in.moved = true;                           // (the scene change asked)
        s.Step(in);
        if (!owed) {
            in = At(5000, heroes);
            in.button = true;
            CHECK(s.Step(in).hop_to == 2);
        }
        in = At(70000, heroes);
        in.gave_up = true;
        CHECK(s.Step(in).hop_to == 0);
        in = At(71000, heroes);
        in.button = true;
        const sp::Output early = s.Step(in);
        CHECK(early.hop_to == 0);
        CHECK(sp::HopLine(early) == "Hop: wait 4 s");
        CHECK(s.Step(At(70000 + sp::kGaveUpMs - 1, heroes)).hop_to == 0);
        CHECK((s.Step(At(70000 + sp::kGaveUpMs, heroes)).hop_to == 2) == owed);
    }
}

// fix-hv-spirit-hop-silent-0152: a refused press said nothing.
TEST_CASE("hv spirit: a press with no Hero to go to says so") {
    std::vector<CoopDbno::Teammate> none;
    std::vector<CoopDbno::Teammate> downed{Hero(2, 30.0f)};
    downed[0].state = CoopDbno::State::downed;
    for (const auto* heroes : {&none, &downed}) {
        sp::Spirit s;
        CHECK(s.Step(At(0, *heroes)).refused == sp::HopRefused::none);  // the automatic move owed is not a press
        auto in = At(1000, *heroes);
        in.button = true;
        const sp::Output out = s.Step(in);
        CHECK(out.hop_to == 0);
        CHECK(out.refused == sp::HopRefused::no_hero);
        CHECK(sp::HopLine(out) == "Hop: no Hero to go to right now");
        in.now_ms = 1016;  // held on: one press, one line
        CHECK(s.Step(in).refused == sp::HopRefused::none);
        s.Step(At(1100, *heroes));
        in.now_ms = 1200;
        in.free = false;  // a trip under way
        CHECK(s.Step(in).refused == sp::HopRefused::none);
    }
    // The press that leaves an enemy is the possession's: no hop line, during its own wait neither.
    sp::Spirit f;
    auto in = At(1000, none);
    in.formed = true;
    in.button = true;
    in.hit_at_ms = 1000;
    CHECK(f.Step(in).refused == sp::HopRefused::none);
}

TEST_CASE("hv spirit: one press leaves an enemy, held on it hops to the nearest Hero") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 30.0f), Hero(3, 80.0f)};
    sp::Spirit s;
    const auto step = [&](std::uint64_t now, bool button, bool formed) {
        auto in = At(now, heroes);
        in.button = button;
        in.formed = formed;
        return s.Step(in);
    };
    step(0, false, true);
    CHECK(step(100, true, true).release);
    CHECK(step(200, true, false).hop_to == 0);
    CHECK(step(100 + sp::kHoldMs, true, false).hop_to == 2);
    // A short press leaves and stays; the next press hops at once (no wait after leaving).
    step(2000, false, true);
    CHECK(step(2100, true, true).release);
    CHECK(step(2200, false, false).hop_to == 0);
    CHECK(step(2300, true, false).hop_to == 3);
}

// fix-hv-stuck-form: the button was read only while the spirit was on, so the leaving press, still down, was a new one.
TEST_CASE("hv spirit: the press that leaves an enemy, still down when the spirit comes on, does not hop") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 30.0f)};
    sp::Spirit s;
    const auto step = [&](std::uint64_t now, bool held, bool formed) {
        auto in = At(now, heroes);
        in.formed = formed;
        in.button = sp::ButtonSeen(true, formed, sp::SpiritOn(true, formed, false, false), false, held);
        return s.Step(in);
    };
    step(0, false, true);
    step(100, true, true);
    CHECK(step(133, true, false).hop_to == 0);
    CHECK(step(200, false, false).hop_to == 0);
    CHECK(step(300, true, false).hop_to == 2);  // a press of its own
}

TEST_CASE("hv spirit: no leave within 3 s of a hit on the enemy") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 30.0f)};
    sp::Spirit s;
    auto in = At(10000, heroes);
    in.formed = true;
    in.button = true;
    in.hit_at_ms = 9000;
    const auto out = s.Step(in);
    CHECK_FALSE(out.release);
    CHECK(out.wait_ms == 2000);
    in.button = false;
    s.Step(in);
    in.now_ms = 12000;
    in.button = true;
    CHECK(s.Step(in).release);
}

TEST_CASE("hv spirit: a fall costs no life and goes back to a Hero") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 4.0f)};
    sp::Spirit s;
    auto in = At(0, heroes);
    in.life = 12;
    s.Step(in);
    const std::vector<CoopDbno::Teammate> far{Hero(2, 70.0f)};
    in = At(500, far);
    in.life = 8;  // the fall's damage
    in.free = false;
    const sp::Output hurt = s.Step(in);
    CHECK(hurt.set_life == 12);
    CHECK(hurt.hop_to == 0);  // not while the game is still putting Link back
    in = At(900, far);
    in.life = 12;
    CHECK(s.Step(in).hop_to == 2);
    // A Hero stays a Hero's business: a player who is not a Villain is never moved.
    in = At(1000, far);
    in.villain = false;
    in.void_out = true;
    CHECK(s.Step(in).hop_to == 0);
}

TEST_CASE("hv spirit: a Villain's hearts are held, in an enemy, over a loaded save, and given back as a Hero") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 4.0f)};
    sp::Spirit s;
    auto in = At(0, heroes);
    in.life = 0;  // (not up yet: no hearts to hold)
    CHECK_FALSE(s.Step(in).set_life);
    in.life = 12;
    CHECK_FALSE(s.Step(in).set_life);
    in = At(100, heroes);
    in.formed = true;
    in.life = 3;  // a hit, a fall or lava on the hidden Link
    CHECK(s.Step(in).set_life == 12);
    in.life = 20;  // hearts picked up are not his either
    CHECK(s.Step(in).set_life == 12);
    in.life = 12;
    CHECK_FALSE(s.Step(in).set_life);
    // A save made meanwhile and loaded again: no life while it loads, then the save's.
    in = At(200, heroes);
    in.life.reset();
    CHECK_FALSE(s.Step(in).set_life);
    in = At(5000, heroes);
    in.life = 8;
    CHECK(s.Step(in).set_life == 12);
    // A Hero again before that was written: once more, then his hearts are the game's.
    in = At(5100, heroes);
    in.villain = false;
    in.life = 8;
    CHECK(s.Step(in).set_life == 12);
    CHECK_FALSE(s.Step(in).set_life);
}

TEST_CASE("hv spirit: a loaded save with fewer heart containers never gets more hearts than it has") {
    for (const bool villain : {true, false}) {
        CAPTURE(villain);
        sp::Spirit s;
        sp::Input in;
        in.villain = true;
        in.life = 40;
        in.life_max = 40;
        CHECK_FALSE(s.Step(in).set_life);
        in.villain = villain;  // (the save is loaded as a Villain, or as the mode goes off)
        in.life = 8;
        in.life_max = 12;
        CHECK(s.Step(in).set_life == 12);
        in.life = 12;
        CHECK_FALSE(s.Step(in).set_life);
        in.life = 8;
        in.life_max = 0;  // (not read)
        CHECK(s.Step(in).set_life.has_value() == villain);
    }
}

TEST_CASE("hv spirit: a Hero turned Villain while down is held at the hearts he is raised to, not at the down's life") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 4.0f)};
    sp::Spirit s;
    auto in = At(0, heroes);
    in.life = 1;  // downed
    in.life_owed = true;
    CHECK_FALSE(s.Step(in).set_life);
    in = At(16, heroes);  // up, the raise asked and not landed
    in.life = 1;
    in.life_owed = true;
    CHECK_FALSE(s.Step(in).set_life);
    in = At(32, heroes);
    in.life = 12;  // landed: these are his
    CHECK_FALSE(s.Step(in).set_life);
    in = At(48, heroes);
    in.life = 3;
    CHECK(s.Step(in).set_life == 12);
    in = At(64, heroes);  // the round's end, a Hero again
    in.villain = false;
    in.life = 3;
    CHECK(s.Step(in).set_life == 12);
}

TEST_CASE("hv spirit: A reaches climbs and crawls only") {
    CHECK(sp::AReachesGame(action::kClimb));
    CHECK(sp::AReachesGame(action::kCrawl));
    CHECK_FALSE(sp::AReachesGame(action::kOpenDoor));  // flown through, never opened
    CHECK_FALSE(sp::AReachesGame(action::kOpenShutter));
    CHECK_FALSE(sp::AReachesGame(action::kTalk));
    CHECK_FALSE(sp::AReachesGame(action::kOpen));      // a chest
    CHECK_FALSE(sp::AReachesGame(action::kOpenForEvent));
    CHECK_FALSE(sp::AReachesGame(action::kNone));      // a roll
}

TEST_CASE("hv spirit: the game's prompt shows only where a spirit's A reaches the game") {
    CHECK(sp::HidesPrompt(true, false, false));        // 'Pick Up' beside a player, 'Open' at a door flown through
    CHECK_FALSE(sp::HidesPrompt(true, false, true));   // a ladder, a crawlspace, a door the spirit opens
    CHECK_FALSE(sp::HidesPrompt(true, true, false));   // an event, a menu, a climb: the game's
    CHECK_FALSE(sp::HidesPrompt(false, false, false));  // no spirit: the game's
}

TEST_CASE("hv spirit: X and B move the height a step a frame from where he is") {
    sp::Rise rise;
    CHECK_FALSE(rise.Step(10.0f, 0.0f, 1000));          // no button: nothing written
    CHECK_FALSE(rise.Step(10.0f, sp::kRiseMps, 1016));  // the press starts
    CHECK(rise.Step(10.0f, sp::kRiseMps, 1036).value() == doctest::Approx(10.08f));
    // a ceiling pushed him back: the next step is from there, never further on
    CHECK(rise.Step(10.0f, sp::kRiseMps, 1056).value() == doctest::Approx(10.08f));
    CHECK(rise.Step(10.0f, -sp::kRiseMps, 1076).value() == doctest::Approx(9.92f));
    CHECK(rise.Step(10.0f, sp::kRiseMps, 9000).value() == doctest::Approx(10.2f));  // a load: one longest step
    CHECK_FALSE(rise.Step(10.2f, 0.0f, 9016));          // let go: the height stays, nothing written
    CHECK_FALSE(rise.Step(50.0f, sp::kRiseMps, 20000));  // a new press starts from nothing
}

TEST_CASE("hv spirit: a step up or down ends short of what the game's ray hits") {
    // What the ray says for a floor or ceiling at height `wall`, then where the step ends.
    const auto step = [](float y, float to, float wall) {
        const sp::RiseRay r = sp::RayOf(y, to);
        const float f = (wall - r.from) / (r.to - r.from);
        const bool hit = f >= 0.0f && f <= 1.0f;
        return sp::RiseTo(y, to, hit, hit ? f : -1.0f);
    };
    CHECK(step(10.0f, 10.2f, 50.0f).value() == doctest::Approx(10.2f));  // nothing near
    CHECK(step(10.0f, 9.8f, 0.0f).value() == doctest::Approx(9.8f));
    CHECK_FALSE(step(10.0f, 9.8f, 10.0f));  // on a floor, B: he stays
    CHECK(step(10.0f, 10.2f, 10.0f).value() == doctest::Approx(10.2f));  // and X leaves it
    CHECK_FALSE(step(10.0f, 10.2f, 11.8f));  // head at a ceiling, X: he stays
    CHECK(step(10.0f, 9.8f, 11.8f).value() == doctest::Approx(9.8f));
    CHECK_FALSE(sp::RiseTo(10.0f, 10.2f, true, -1.0f));  // a hit with no fraction: not trusted
    // held for 10 s under a ceiling and over a floor: never past either, whatever the frame's length
    for (const float ms : {8.0f, 16.7f, 50.0f}) {
        for (const float way : {1.0f, -1.0f}) {
            float y = 10.0f;
            for (float t = 0.0f; t < 10'000.0f; t += ms) {
                y = step(y, y + way * sp::kRiseMps * ms / 1000.0f, way > 0.0f ? 16.0f : 4.0f).value_or(y);
            }
            CHECK(y == doctest::Approx(way > 0.0f ? 16.0f - sp::kRayHeadM - sp::kRayGapM : 4.0f + sp::kRayGapM));
        }
    }
}

TEST_CASE("hv spirit: X and B go on beside a wall that leans into the ray, never through a floor or a roof (NEXT323)") {
    using V = std::array<float, 3>;
    struct Plane {
        V n;          // out of the solid
        float d;      // n . p == d on it
    };
    struct World {
        std::vector<Plane> planes;
        // The nearest plane from its open side, as the game's ray: its fraction and normal.
        std::optional<std::pair<float, V>> Cast(const V& a, const V& b) const {
            std::optional<std::pair<float, V>> best;
            for (const Plane& p : planes) {
                const float da = p.n[0] * a[0] + p.n[1] * a[1] + p.n[2] * a[2] - p.d;
                const float db = p.n[0] * b[0] + p.n[1] * b[1] + p.n[2] * b[2] - p.d;
                if (da < 0.0f || db >= 0.0f) continue;
                const float f = da / (da - db);
                if (!best || f < best->first) best = {f, p.n};
            }
            return best;
        }
        // One frame of X or B: the step the game runs, each ray answered at once.
        struct Io {
            sp::HeightEnd end;
            void Cast(const World& w, const V& a, const V& b, const std::function<void(const World&, const sp::RayHit&)>& then) {
                const auto h = w.Cast(a, b);
                then(w, h ? sp::RayHit{true, h->first, h->second} : sp::RayHit{});
            }
            void End(const World&, const sp::HeightEnd& e) { end = e; }
        };
        sp::HeightEnd Step(const V& at, float way, const std::optional<V>& free = {}, float sx = 0, float sz = 0,
                           float reach = sp::kWalkJumpM) const {
            Io io;
            sp::HeightStep<Io, const World>::Run(io, *this, {at, at[1] + way * sp::kRiseMps / 60.0f, free, sx, sz, reach});
            return io.end;
        }
        void Frame(V& at, float way) const {
            const auto end = Step(at, way);
            if (end.put) at = end.at;
        }
        bool Inside(const V& at) const {  // the middle of his body in something solid
            for (const Plane& p : planes) {
                if (p.n[0] * at[0] + p.n[1] * (at[1] + sp::kRayMiddleM) + p.n[2] * at[2] < p.d) return true;
            }
            return false;
        }
    };
    const auto lean = [](float x, float y, float z) {
        const float l = std::sqrt(x * x + y * y + z * z);
        return V{x / l, y / l, z / l};
    };
    const Plane floor{{0, 1, 0}, 0.0f}, roof{{0, -1, 0}, -10.0f};
    const auto hold = [](const World& w, V at, float way) {
        for (int i = 0; i < 600; ++i) {
            w.Frame(at, way);
            REQUIRE_FALSE(w.Inside(at));
        }
        return at[1];
    };
    const float top = 10.0f - sp::kRayHeadM - sp::kRayGapM;
    const Plane over_x{lean(1, -0.25f, 0), 0.0f};  // leans over him as he goes up
    // X, from the floor beside it, his head already in it
    CHECK(hold({{floor, roof, over_x}}, {0.3f, 0.05f, 0}, 1) == doctest::Approx(top));
    // a corner of two that lean, and one of a leaning and an upright wall
    CHECK(hold({{floor, roof, over_x, {lean(0, -0.25f, 1), 0.0f}}}, {0.3f, 0.05f, 0.3f}, 1) == doctest::Approx(top));
    CHECK(hold({{floor, roof, {lean(1, -0.25f, -0.6f), 0.0f}, {{0, 0, 1}, -0.4f}}}, {0.3f, 0.05f, 0}, 1) ==
          doctest::Approx(top));
    // B, over a wall that comes out under him, alone and in a corner
    const Plane under_x{lean(1, 0.25f, 0), 0.0f};
    CHECK(hold({{floor, roof, under_x}}, {-1.5f, 7.0f, 0}, -1) == doctest::Approx(sp::kRayGapM));
    CHECK(hold({{floor, roof, under_x, {lean(0, 0.25f, 1), 0.0f}}}, {-1.5f, 7.0f, -1.5f}, -1) ==
          doctest::Approx(sp::kRayGapM));
    // a gap that closes over him is a roof: he stops in it
    CHECK(hold({{floor, {lean(1, -0.25f, 0), 0.0f}, {lean(-1, -0.25f, 0), -2.0f}}}, {0.5f, 0.05f, 0}, 1) < 4.0f);
    // NEXT343: with the stick into the wall. The walk is not stopped here (the game's controller lets him be pressed in),
    // so only the step keeps him on his side.
    const auto fly = [](const World& w, V at, float way, float sx, float sz) {
        std::optional<V> free = at;
        for (int i = 0; i < 600; ++i) {
            at[0] += sx / 60.0f;
            at[2] += sz / 60.0f;
            const auto end = w.Step(at, way, free, sx, sz);
            if (end.put) at = end.at;
            free = end.at;
            REQUIRE_FALSE(w.Inside(at));
        }
        return at;
    };
    const Plane wall_x{{1, 0, 0}, 0.0f}, wall_z{{0, 0, 1}, 0.0f};
    for (const float way : {1.0f, -1.0f}) {
        const V at{1.0f, 5.0f, 1.0f};
        CHECK(fly({{floor, roof, wall_x}}, at, way, -7, 0)[0] == doctest::Approx(sp::kSlideBodyM));
        const V slid = fly({{floor, roof, wall_x}}, at, way, -5, -5);  // along it, not held
        CHECK(slid[0] == doctest::Approx(sp::kSlideBodyM));
        CHECK(slid[2] < -40.0f);
        const V corner = fly({{floor, roof, wall_x, wall_z}}, at, way, -5, -5);
        CHECK(corner[1] == doctest::Approx(way > 0 ? top : sp::kRayGapM));
        fly({{floor, roof, over_x}}, {3, 5, 1}, way, -7, 0);
        fly({{floor, roof, over_x, {lean(0, -0.25f, 1), 0.0f}}}, {3, 5, 3}, way, -5, -5);
    }
    // moved by a door or a hop: no wall between there and here
    CHECK(World{{wall_x}}.Step({-1.8f, 5, 0}, 1, V{0.4f, 5, 0}, -7, 0).at[0] == -1.8f);
    // one long frame (a hitch) walks him further than that into the wall: held at it all the same, when the walk is seen
    // in the long frame's own step or in the next one
    for (const bool late : {false, true}) {
        sp::WalkReach walk;
        walk.Step(1000);
        CHECK(walk.Step(1016) == sp::kWalkJumpM);
        float reach = walk.Step(1316);  // 0.3 s: 2.1 m
        if (late) reach = walk.Step(1332);
        const auto end = World{{wall_x}}.Step({-1.7f, 5, 0}, 1, V{0.4f, 5, 0}, -7, 0, reach);
        CHECK(end.at[0] == doctest::Approx(0.4f));  // (at the free place)
        walk.Step(1348);
        CHECK(walk.Step(1364) == sp::kWalkJumpM);  // and a door's move is one again
        CHECK(walk.Step(60'000) == doctest::Approx(sp::kFlyMps + sp::kSlideBodyM));  // a load: no more than 1 s
        walk.Reset();
        CHECK(walk.Step(90'000) == sp::kWalkJumpM);
    }
    // hit from behind he is still kept on the side he came from, and his speed goes along it
    const sp::Wall behind = sp::WallOf({{1, 0, 0}, {-1, 0, 0}}, {true, 0.5f, {-1, 0, 0}});
    CHECK(sp::HeldOff(behind, {-0.1f, 0, 2})[0] == doctest::Approx(sp::kSlideBodyM));
    CHECK(sp::AlongWall(behind, {-5, 0, 3}) == V{0, 0, 3});
    CHECK(sp::AlongWall(behind, {5, 0, 3}) == V{5, 0, 3});
    // a flat slope is a floor or a roof, not a wall: he stays at it, and does not drift
    CHECK_FALSE(sp::SlideOf(10.0f, 9.9f, 0.5f, lean(0.3f, 1, 0)));
    CHECK_FALSE(sp::SlideOf(10.0f, 10.1f, 0.5f, {0, -1, 0}));
    CHECK_FALSE(sp::SlideOf(10.0f, 10.1f, -1.0f, lean(1, -0.25f, 0)));  // no answer
    CHECK_FALSE(sp::SlideOf(10.0f, 10.1f, 0.5f, {0, 0, 0}));
}

TEST_CASE("ground ray: the bytes the game's own ground check builds, in the layer that hits the ground (A314)") {
    const std::uint64_t main = 0x80000000, at = 0x12340000;
    const auto b = CoopGroundRay::Image(main, at, {1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}, 0xc0ffu);
    const auto u64 = [&](std::size_t o) { std::uint64_t v; std::memcpy(&v, b.data() + o, 8); return v; };
    const auto f32 = [&](std::size_t o) { float v; std::memcpy(&v, b.data() + o, 4); return v; };
    CHECK(u64(0) == main + 0x497fba0);
    CHECK(f32(0x08) == 1.0f);
    CHECK(f32(0x10) == 3.0f);
    CHECK(f32(0x14) == 4.0f);
    CHECK(f32(0x1c) == 6.0f);
    CHECK(b[CoopGroundRay::kHit] == 0);
    CHECK(f32(CoopGroundRay::kFraction) == -1.0f);
    CHECK(u64(0x60) == at + 0x128);
    CHECK(u64(0x128) == main + 0x4c31470);
    CHECK(b[0x130] == 4);        // the ray's own layer (NEXT309: with 0xe no ray hits, with 4 the floor is hit)
    CHECK(u64(0x138) == 0xffu);  // the layer mask without 0xc000
}

TEST_CASE("hv spirit: flies along the camera, X up and B down") {
    // The camera looks down -Z: forward on the stick goes -Z, right goes +X.
    const CoopDbno::Vec3 ahead = sp::Velocity(0.0f, 1.0f, 0.0f, -1.0f, true, false);
    CHECK(ahead[2] == doctest::Approx(-sp::kFlyMps));
    CHECK(ahead[1] == doctest::Approx(sp::kRiseMps));
    CHECK(sp::Velocity(1.0f, 0.0f, 0.0f, -1.0f, false, false)[0] == doctest::Approx(sp::kFlyMps));
    const CoopDbno::Vec3 still = sp::Velocity(0.1f, 0.0f, 0.0f, -1.0f, true, true);
    CHECK(still[0] == 0.0f);
    CHECK(still[1] == 0.0f);
}

TEST_CASE("hv spirit: flies through a door, either way, and a boss door only after a Hero") {
    sp::Door door;
    door.foot = {10.0f, 0.0f, 20.0f};
    door.face_x = 1.0f;
    door.face_z = 0.0f;
    const CoopDbno::Vec3 at{9.0f, 1.0f, 20.5f};
    const CoopDbno::Vec3 in{5.0f, 0.0f, 0.0f};
    const auto through = sp::PassDoor(door, at, in, false);
    REQUIRE(through);
    CHECK((*through)[0] == doctest::Approx(10.0f + sp::kDoorOutM));
    CHECK((*through)[1] == 1.0f);
    CHECK((*through)[2] == doctest::Approx(20.5f));
    CHECK_FALSE(sp::PassDoor(door, *through, in, false));  // flying on: not back again
    const auto back = sp::PassDoor(door, {11.0f, 1.0f, 20.5f}, {-5.0f, 0.0f, 0.0f}, false);
    REQUIRE(back);
    CHECK((*back)[0] == doctest::Approx(10.0f - sp::kDoorOutM));
    CHECK_FALSE(sp::PassDoor(door, at, {0.0f, 0.0f, 5.0f}, false));             // along it
    CHECK_FALSE(sp::PassDoor(door, {9.0f, 1.0f, 23.0f}, in, false));            // the wall beside it
    CHECK_FALSE(sp::PassDoor(door, {9.0f, 6.0f, 20.0f}, in, false));            // the wall over it
    door.boss = true;
    CHECK_FALSE(sp::PassDoor(door, at, in, false));
    CHECK(sp::PassDoor(door, at, in, true));
}

TEST_CASE("hv spirit: in a boss room with no Hero it goes back to one") {
    const std::vector<CoopDbno::Teammate> heroes{Hero(2, 70.0f)};
    sp::Spirit s;
    CHECK(s.Step(At(0, heroes)).hop_to == 0);  // (a side pick with a Hero in the scene: nobody moves)
    auto in = At(5000, heroes);
    in.boss_room_alone = true;
    CHECK(s.Step(in).hop_to == 2);
    in.now_ms = 5016;
    CHECK(s.Step(in).hop_to == 0);  // asked once
}

TEST_CASE("heroes villains: a possessed enemy has its life in force plus the bonus, never less") {
    // Life 8 of max 8, difficulty 150%, bonus 100%.
    CHECK(CoopHvLife::FormLife(8, 8, 100, 150) == 24);
    CHECK(CoopHvLife::FormLife(8, 8, 0, 150) == 12);  // no bonus: still what the plain enemy takes
    CHECK(CoopHvLife::FormLife(4, 8, 100, 100) == 12);
    CHECK(CoopHvLife::BackLife(24, 8, 150) == 8);  // the bonus is spent first
    CHECK(CoopHvLife::BackLife(13, 8, 150) == 8);
    CHECK(CoopHvLife::BackLife(6, 8, 150) == 4);
    CHECK(CoopHvLife::BackLife(0, 8, 150) == 1);
    CHECK(CoopHvLife::BackLife(CoopHvLife::FormLife(3, 3, 0, 150), 3, 150) == 3);  // take and leave changes nothing
    CHECK(CoopHvLife::BackLife(CoopHvLife::FormLife(1, 1, 0, 50), 1, 50) == 1);
}

TEST_CASE("heroes villains: the life a take hands to the form and the enemy gets back") {
    using CoopHvLife::HandOver;
    using CoopHvLife::Pair;
    // A Stalchild (2 of 2), bonus 100 %: twice its life; one hit is the bonus's, two are its own.
    const auto stalchild = HandOver::Of({2, 2}, 100, 100);
    REQUIRE(stalchild);
    CHECK(stalchild->Form() == Pair{4, 4});
    CHECK_FALSE(stalchild->Back(4, 2));  // nothing lost: nothing written
    CHECK_FALSE(stalchild->Back(2, 2));  // the bonus paid
    CHECK(stalchild->Back(1, 2) == 1);
    // Bonus 0 %: exactly its own life, a hurt one stays hurt.
    const auto hurt = HandOver::Of({5, 9}, 0, 100);
    REQUIRE(hurt);
    CHECK(hurt->Form() == Pair{5, 9});
    CHECK(hurt->Back(3, 5) == 3);
    CHECK_FALSE(hurt->Back(9, 5));  // never a heal over its life at the take
    CHECK_FALSE(hurt->Back(4, 3));  // nor over what it has now
    // The difficulty's longer life goes in and comes back out in the enemy's own units.
    const auto hard = HandOver::Of({4, 8}, 50, 150);
    REQUIRE(hard);
    CHECK(hard->Form() == Pair{12, 18});
    CHECK(hard->Back(3, 4) == 2);
    // The form never held it, or the enemy is dead by now: nothing written.
    CHECK_FALSE(hard->Back(std::nullopt, 4));
    CHECK_FALSE(hard->Back(1, 0));
    // No live enemy's words: no hand-over.
    CHECK_FALSE(HandOver::Of({0, 8}, 100, 100));
    CHECK_FALSE(HandOver::Of({3, 0}, 100, 100));
}

// --- The spirit's glue: its pure parts (coop_hv_spirit_game.h, coop_form_copies.h) ---

TEST_CASE("hv spirit glue: the pad keeps the sticks, ZL and pause, A only when the game's A crawls or climbs") {
    namespace g = CoopHvSpiritGame;
    namespace pad = CoopEnemyFormsGame::pad;
    const std::uint64_t all = pad::a | pad::b | pad::x | pad::y | pad::l | pad::r | pad::zl | pad::zr | pad::plus |
                              pad::minus | pad::down | pad::stick_l | pad::stick_r | pad::stick_l_dirs |
                              pad::stick_r_dirs;
    const std::uint64_t passed = pad::zl | pad::plus | pad::minus | pad::stick_r | pad::stick_l_dirs | pad::stick_r_dirs;
    CHECK(g::SpiritPad(all, false) == passed);
    CHECK(g::SpiritPad(all, true) == (passed | pad::a));
    const auto asks = g::AsksOf(pad::x | pad::stick_l);
    CHECK(asks.up);
    CHECK_FALSE(asks.down);
    CHECK(asks.hop);
    CHECK(g::AsksOf(pad::b).down);
    CHECK(g::AsksOf(pad::y).raise);  // Y: the Malice raise, never the game's (SpiritPad above)
    CHECK_FALSE(asks.raise);
    // design-form-buttons-0143: with the right stick as the forms button its press is the hop, never the camera's;
    // the left stick press is then the game's nothing (not passed, not a hop).
    CHECK(g::SpiritPad(all, false, pad::stick_r) == (passed & ~pad::stick_r));
    CHECK(g::AsksOf(pad::stick_r, pad::stick_r).hop);
    CHECK_FALSE(g::AsksOf(pad::stick_l, pad::stick_r).hop);
    CHECK_FALSE(g::AsksOf(pad::stick_r).hop);  // (the default, the left stick: R3 is no hop)
    CHECK(g::SpiritPad(all, false, pad::stick_l) == passed);
}

TEST_CASE("hv spirit glue: doors from the walk's names and the actor's facing") {
    namespace g = CoopHvSpiritGame;
    CHECK(g::DoorCandidate("Obj_DoorShutter"));
    CHECK(g::DoorCandidate("Obj_SwitchShutter_A"));
    CHECK_FALSE(g::DoorCandidate("Enemy_Stalchild"));
    CHECK_FALSE(g::DoorCandidate("Obj_Do"));
    // hv-spirit-all-doors: every door, also those named after their dungeon or town; no piece of a door.
    for (const char* name : {"Obj_FireTemple_SwitchShutter_A_01", "Obj_FireTemple_Door_A_01", "Obj_Kakariko_Door_A_01",
                             "Obj_HrlCity_Shop_Door_A_01", "Obj_LakeHrl_Door_B_01", "Obj_WaterTemple_SwitchShutter_A_07"}) {
        CAPTURE(name);
        CHECK(g::DoorCandidate(name));
    }
    CHECK_FALSE(g::DoorCandidate("Obj_ForestTemple_Door_Hinge_A_01"));
    CHECK_FALSE(g::DoorCandidate("Obj_ForestTemple_ShutterFrame_A_01"));
    CHECK_FALSE(g::DoorCandidate("Obj_FireTemple_PrisonCage_A_01"));
    const std::array<float, 9> facing_x{0, 0, 2, 0, 1, 0, 0, 0, 0};
    const auto d = g::DoorOf({1, 2, 3}, facing_x);
    REQUIRE(d);
    CHECK(d->face_x == doctest::Approx(1.0f));
    CHECK(d->face_z == doctest::Approx(0.0f));
    CHECK(d->foot[1] == doctest::Approx(2.0f));
    CHECK_FALSE(g::DoorOf({0, 0, 0}, std::array<float, 9>{}));
}

namespace {

coop::protocol::Message BossRoomSaid(std::uint8_t player, const CoopBoss::Room& room, coop::protocol::BossState state) {
    coop::protocol::BossRoom m;
    m.player_number = player;
    m.scene = std::string(room.scene);
    m.room = room.index;
    m.state = state;
    return m;
}

}  // namespace

TEST_CASE("hv spirit glue: every boss door is found by its place, with the room behind it") {
    namespace g = CoopHvSpiritGame;
    for (const CoopBoss::Room& room : CoopBoss::Rooms()) {
        CAPTURE(room.scene);
        CHECK(g::DoorCandidate(CoopBossDoor::ActorName(room.index)));
        const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(room.index);
        REQUIRE(door != nullptr);
        CHECK(g::BossRoomBehind(room.scene, {door->x, door->y, door->z}) == &room);
        CHECK(g::BossRoomBehind(room.scene, {door->x, door->y + 3.0f, door->z}) == &room);  // on its way up
        CHECK(g::BossRoomBehind(room.scene, {door->x + 5.0f, door->y, door->z}) == nullptr);  // another shutter
        CHECK(g::BossRoomBehind("Field", {door->x, door->y, door->z}) == nullptr);
        // Out of the room before the door, in it past the door: the way in is held, the way out never.
        const float toward = (room.centre_x - door->x) * door->forward_x + (room.centre_z - door->z) * door->forward_z;
        REQUIRE(std::abs(toward) > 2.0f);
        const float way = toward > 0.0f ? 1.0f : -1.0f;
        const auto at = [&](float depth) {
            return CoopDbno::Vec3{door->x + way * depth * door->forward_x, door->y + 1.0f,
                                  door->z + way * depth * door->forward_z};
        };
        CHECK_FALSE(g::RoomSide(room, at(-0.5f)));
        CHECK_FALSE(g::InBossRoom(room, at(-0.5f)));
        CHECK(g::RoomSide(room, at(sp::kDoorOutM)));
        CHECK(g::InBossRoom(room, {room.centre_x, (room.y_low + room.y_high) / 2.0f, room.centre_z}));
        CHECK(g::HeroInBossRoom(room, {room.centre_x, (room.y_low + room.y_high) / 2.0f, room.centre_z}));
        CHECK_FALSE(g::HeroInBossRoom(room, at(-0.5f)));  // before the door: not in, though StillInside has slack
        // The far corner, just outside the circle (Morpha's square room): a Hero there is still in.
        const CoopDbno::Vec3 corner{room.centre_x + way * door->forward_x * (room.radius + 5.0f), room.y_low,
                                    room.centre_z + way * door->forward_z * (room.radius + 5.0f)};
        CHECK_FALSE(g::InBossRoom(room, corner));
        CHECK(g::HeroInBossRoom(room, corner));
        using Hold = g::BossDoorHold;
        CHECK(g::HoldAtBossDoor(room, at(-0.5f), false, std::nullopt) == Hold::open);  // hv-spirit-all-doors: no Hero in
        CHECK(g::HoldAtBossDoor(room, at(-0.5f), true, true) == Hold::open);
        CHECK(g::HoldAtBossDoor(room, at(0.5f), false, std::nullopt) == Hold::open);
        // Only Jabu-Jabu's door makes its boss itself.
        CHECK(g::HoldAtBossDoor(room, at(-0.5f), true, std::nullopt) ==
              (room.index == 2 ? Hold::boss_not_made : Hold::open));
    }
}

TEST_CASE("hv spirit glue: A opens the one boss door that makes its boss, at no other door (hv-spirit-boss-door)") {
    namespace g = CoopHvSpiritGame;
    using Hold = g::BossDoorHold;
    for (const CoopBoss::Room& room : CoopBoss::Rooms()) {
        CAPTURE(room.scene);
        const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(room.index);
        REQUIRE(door != nullptr);
        const float toward = (room.centre_x - door->x) * door->forward_x + (room.centre_z - door->z) * door->forward_z;
        const float out = toward > 0.0f ? -1.5f : 1.5f;
        const CoopDbno::Vec3 at{door->x + out * door->forward_x, door->y, door->z + out * door->forward_z};
        // Every held spirit has a way in: through the door once a Hero is, or by its own A where only that makes the boss.
        const Hold hold = g::HoldAtBossDoor(room, at, true, std::nullopt);
        for (const std::uint32_t a : {action::kOpenDoor, action::kOpenShutter, action::kOpenForEvent}) {
            CHECK((hold == Hold::open) != g::AOpensHeldDoor(hold, a));
            CHECK_FALSE(g::AOpensHeldDoor(g::HoldAtBossDoor(room, at, false, std::nullopt), a));  // no Hero in yet
            CHECK_FALSE(g::AOpensHeldDoor(g::HoldAtBossDoor(room, at, true, true), a));           // made: flown through
        }
        for (const std::uint32_t a : {action::kNone, action::kTalk, action::kOpen}) CHECK_FALSE(g::AOpensHeldDoor(hold, a));
        sp::Door d;
        d.foot = {door->x, door->y, door->z};
        CHECK(g::NearDoor(d, at));
        CHECK_FALSE(g::NearDoor(d, {door->x + 4.0f, door->y, door->z}));
        CHECK_FALSE(g::NearDoor(d, {door->x, door->y + 6.0f, door->z}));
    }
}

TEST_CASE("hv spirit glue: alone in a boss room until a Hero is past its door (hv-spirit-all-doors)") {
    namespace g = CoopHvSpiritGame;
    const CoopBoss::Room* forest = CoopBoss::RoomOfScene("ForestTemple");
    const CoopBoss::Room* jabu = CoopBoss::RoomByIndex(2);
    REQUIRE(forest != nullptr);
    REQUIRE(jabu != nullptr);
    g::LoneRoom l;
    CHECK_FALSE(l.Step(false, forest, true, false));  // a Hero: as ever
    CHECK_FALSE(l.Step(true, nullptr, false, false));
    CHECK(l.Step(true, forest, false, false));  // from the scene on: the room asks just past the door
    CHECK(l.Step(true, forest, true, false));
    CHECK_FALSE(l.Step(true, forest, true, true));   // the Heroes come in
    CHECK_FALSE(l.Step(true, forest, true, false));  // their win: still that fight's
    CHECK(l.Step(true, forest, false, false));
    CHECK(l.Step(true, jabu, true, false));

    // A Hero whose fight began with no intro: past the door for longer than that takes.
    g::HeroStays h;
    CHECK_FALSE(h.Step(forest, true, 1000));
    CHECK_FALSE(h.Step(forest, true, 11'000));  // (his intro may still come)
    CHECK_FALSE(h.Step(forest, false, 12'000));  // out again
    CHECK_FALSE(h.Step(forest, true, 13'000));
    CHECK(h.Step(forest, true, 25'100));
    CHECK_FALSE(h.Step(jabu, true, 25'200));
    CHECK_FALSE(h.Step(nullptr, true, 60'000));

    // Ganondorf's hall: until another game started his fight.
    CHECK(g::LoneHall(true, "InsideGanonCastle", false) == 1u << 8);
    CHECK(g::LoneHall(true, "InsideGanonCastle", true) == 0u);
    CHECK(g::LoneHall(false, "InsideGanonCastle", false) == 0u);
    CHECK(g::LoneHall(true, "ForestTemple", false) == 0u);

    // Sent back to a Hero only from a boss of a fight broken off.
    const CoopBoss::Room& gohma = *CoopBoss::RoomByIndex(0);
    CHECK_FALSE(g::FightLeftOver(*forest, std::nullopt, false, std::nullopt, std::nullopt));
    CHECK_FALSE(g::FightLeftOver(*forest, false, false, true, false));  // beaten
    CHECK_FALSE(g::FightLeftOver(*forest, true, true, true, false));    // his body gone
    CHECK(g::FightLeftOver(*forest, true, false, false, std::nullopt));
    CHECK_FALSE(g::FightLeftOver(gohma, true, false, false, true));  // her ceiling wait
    CHECK_FALSE(g::FightLeftOver(gohma, true, false, std::nullopt, std::nullopt));
    CHECK(g::FightLeftOver(gohma, true, false, true, std::nullopt));

    // Jabu-Jabu's: out in front of the door once the Heroes' fight is on and our game has no Barinade.
    g::PutOut p;
    CHECK_FALSE(p.Step(jabu, true, false, std::nullopt, true, 1000));
    CHECK_FALSE(p.Step(jabu, true, true, std::nullopt, true, 2000));
    CHECK_FALSE(p.Step(jabu, true, true, std::nullopt, false, 3000));  // an event: waits again
    CHECK_FALSE(p.Step(jabu, true, true, std::nullopt, true, 4000));
    CHECK(p.Step(jabu, true, true, std::nullopt, true, 4000 + g::kPutOutMs));
    CHECK_FALSE(p.Step(jabu, true, true, true, true, 9000));
    CHECK_FALSE(p.Step(jabu, true, true, false, true, 20000));  // dead is not "never made"
    g::PutOut q;
    CHECK_FALSE(q.Step(forest, true, true, std::nullopt, true, 0));
    CHECK_FALSE(q.Step(forest, true, true, std::nullopt, true, 60000));  // his room makes him
    const CoopDbno::Vec3 out = g::BeforeBossDoor(*jabu);
    CHECK_FALSE(g::RoomSide(*jabu, out));
    CHECK(g::HoldAtBossDoor(*jabu, out, true, std::nullopt) == g::BossDoorHold::boss_not_made);
    const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(jabu->index);
    sp::Door d;
    d.foot = {door->x, door->y, door->z};
    CHECK(g::NearDoor(d, out));  // his A works there
}

TEST_CASE("hv spirit glue: a Hero is past the boss door from his intro until he leaves, wins or goes quiet") {
    using State = coop::protocol::BossState;
    const CoopBoss::Room& gohma = *CoopBoss::RoomByIndex(0);
    const CoopBoss::Room& dodongo = *CoopBoss::RoomByIndex(1);
    const auto is_hero = [](std::uint8_t n) { return n != 1 && n != 3; };  // 1 is us, 3 a Villain
    CoopBoss::Sync s;
    const auto say = [&](std::uint8_t player, State state, std::uint64_t now) {
        s.Receive(BossRoomSaid(player, gohma, state));
        const CoopBoss::Actions out = s.Tick(CoopBoss::Local{}, now);
        CHECK(out.send.empty());  // it only listens
        CHECK_FALSE(out.pull);
    };
    CHECK_FALSE(s.AnyIn(gohma, 0, is_hero));
    say(3, State::intro_end, 1'000'000);  // a Villain in there opens nothing
    CHECK_FALSE(s.HeroPastDoor(gohma, 1'000'000, is_hero));
    CHECK_FALSE(s.AnyIn(gohma, 1'000'000, is_hero));
    say(2, State::in_room, 2'000'000);  // near the door only
    CHECK(s.AnyIn(gohma, 2'000'000, is_hero));
    CHECK_FALSE(s.HeroPastDoor(gohma, 2'000'000, is_hero));
    say(2, State::intro_start, 3'000'000);
    CHECK(s.HeroPastDoor(gohma, 3'000'000, is_hero));
    CHECK(s.HeroPastDoor(gohma, 1'000'000, is_hero));  // the server's time stepped back
    CHECK_FALSE(s.HeroPastDoor(dodongo, 3'000'000, is_hero));
    CHECK_FALSE(s.HeroPastDoor(gohma, 3'000'001 + CoopBoss::Sync::kFightQuietUs, is_hero));  // not heard since
    CHECK_FALSE(s.AnyIn(gohma, 3'000'001 + CoopBoss::Sync::kFightQuietUs, is_hero));
    say(2, State::left, 4'000'000);
    CHECK_FALSE(s.HeroPastDoor(gohma, 4'000'000, is_hero));
    say(2, State::intro_end, 5'000'000);
    CHECK(s.HeroPastDoor(gohma, 5'000'000, is_hero));
    say(2, State::defeated, 6'000'000);
    CHECK_FALSE(s.HeroPastDoor(gohma, 6'000'000, is_hero));
}

TEST_CASE("hv spirit glue: a spirit's kind shows the fairy, 1 m up, never a Foe") {
    namespace fc = CoopFormCopies;
    CHECK(fc::CopyActorFor(fc::kSpiritKind, true, {"CoopSpiritFairy"}) == std::optional<std::string>("CoopSpiritFairy"));
    // hv-night rows 1/16/R1: a pack without the fairy asks nothing (the Link copy stays shown, no create timing out).
    CHECK_FALSE(fc::CopyActorFor(fc::kSpiritKind, true, {}));
    CHECK(fc::PackCopiesIn(R"({"forms": [{"actor": "CoopSpiritFairy"}]})") == std::set<std::string>{"CoopSpiritFairy"});
    CHECK_FALSE(fc::SpiritActorFor("Enemy_Stalchild"));
    CHECK(fc::LiftFor("CoopSpiritFairy") == doctest::Approx(1.0f));
    CHECK(fc::LiftFor("CoopFormCopy_Stalchild") == doctest::Approx(0.0f));
    // The fairy has no BSA: the copy is live without one, and the director places it (the watching game did not
    // take it as made and gave up, so their Link copy stayed shown).
    CHECK_FALSE(fc::HasBsa("CoopSpiritFairy"));
    CHECK(fc::HasBsa("CoopFormCopy_Stalchild"));
    // Heroes vs Villains shows a spirit with the Enemy forms switch off (the default) too.
    CHECK(fc::CopiesOn(false, true));
    CHECK(fc::CopiesOn(true, false));
    CHECK_FALSE(fc::CopiesOn(false, false));
}

TEST_CASE("hv spirit: a Villain carried by a Hero waits for the carry's end") {
    CHECK_FALSE(sp::SpiritOn(true, false, true, false));
    CHECK(sp::SpiritOn(true, false, false, false));  // let go: the spirit starts
}

TEST_CASE("hv spirit: a Villain holding a player waits until it lets go") {
    CHECK_FALSE(sp::SpiritOn(true, false, false, true));
    CHECK_FALSE(sp::SpiritOn(false, false, false, false));
    CHECK_FALSE(sp::SpiritOn(true, true, false, false));
}

// fix-hv-reshow: /side villain, hero, villain, hero with Enemy forms off. Our fairy's PLAYER_FORM is said off when
// each spirit ends, so the other game stops hiding our Link both times (before: the second hero stayed hidden).
TEST_CASE("hv spirit: villain, hero, villain, hero: the other game shows our Link again each time") {
    namespace fc = CoopFormCopies;
    fc::Sender sender;     // our game (B)
    fc::Copies copies;     // the other game (A)
    fc::Sender::Ours ours;  // CoopFormCopiesGame::SetOurs's state: only the spirit sets it (Enemy forms off)
    const std::string scene = "FireTemple";
    const std::set<std::string> pack{std::string(fc::kSpiritActor)};
    std::uint64_t now = 1000;
    std::uint32_t spells = 0;
    std::uint32_t epoch = 0;
    bool was_active = false;
    auto frame = [&](bool villain) {
        const bool active = sp::SpiritOn(villain, false, false, false);
        if (active && !was_active) epoch = 0x40000000u + ++spells;
        switch (sp::FairyOursStep(active, was_active, false)) {
            case sp::FairyOurs::on: ours = {true, epoch, std::string(fc::kSpiritKind), scene}; break;
            case sp::FairyOurs::off: ours = {false, 0, {}, scene}; break;
            case sp::FairyOurs::leave: break;
        }
        was_active = active;
        auto out = sender.Tick(ours, false, now);
        if (out.form) {
            out.form->player_number = 2;
            copies.Form(*out.form, now);
        }
        for (const auto& w : copies.Plan(scene, pack, now, nullptr, {})) copies.Live(w.player, w.epoch, true, now);
        now += 100;
        return copies.HideLinkOf().contains(2);
    };
    for (int round = 0; round < 2; ++round) {
        CAPTURE(round);
        frame(true);
        CHECK(frame(true));    // a Villain: their Link hidden behind the fairy
        frame(false);
        // a Hero again: shown once the off's bridge (kBridgeOffMs, PR 389 R4: a next form may follow) has run out
        for (std::uint64_t waited = 0; waited < fc::Copies::kBridgeOffMs; waited += 100) frame(false);
        CHECK_FALSE(frame(false));
    }
}

TEST_CASE("hv spirit: a frame with no place keeps our fairy, only leaving the spirit clears it") {
    CHECK(sp::FairyStepOf(true, true, false) == sp::FairyStep::show);
    CHECK(sp::FairyStepOf(true, true, true) == sp::FairyStep::show);
    CHECK(sp::FairyStepOf(true, false, true) == sp::FairyStep::keep);  // a load: was "no longer a spirit" each frame
    CHECK(sp::FairyStepOf(false, true, true) == sp::FairyStep::clear);
    CHECK(sp::FairyStepOf(false, false, false) == sp::FairyStep::keep);
}

// fix-hv-barrier2 (lane NEXT2-114): pushed north into the z -85 wall, the spirit slid along it from x -3 to 4 and no
// "stuck at" line came: the old test asked for a place still within 0.1 m.
TEST_CASE("hv spirit: pushed into a wall and sliding along it is said stuck once") {
    namespace sp = CoopHvSpirit;
    sp::Stuck stuck;
    const CoopDbno::Vec3 north{0.0f, 0.0f, sp::kFlyMps};
    int said = 0;
    for (std::uint64_t t = 0; t <= 6000; t += 16) {
        const float x = -3.0f + 7.0f * static_cast<float>(t) / 6000.0f;  // along the wall, never into it
        if (stuck.Step(1000 + t, CoopDbno::Vec3{x, 114.8f, -85.5f}, north)) ++said;
    }
    CHECK(said == 1);

    // Free flight makes its way: never said.
    sp::Stuck free;
    bool any = false;
    for (std::uint64_t t = 0; t <= 6000; t += 16) {
        const float z = -100.0f + sp::kFlyMps * static_cast<float>(t) / 1000.0f;
        any = any || free.Step(1000 + t, CoopDbno::Vec3{-7.0f, 118.0f, z}, north).has_value();
    }
    CHECK_FALSE(any);

    // X held under a ceiling: the height is the way asked.
    sp::Stuck up;
    any = false;
    for (std::uint64_t t = 0; t <= 2000; t += 16) {
        any = any || up.Step(1000 + t, CoopDbno::Vec3{0.0f, 120.0f, 0.0f}, CoopDbno::Vec3{0.0f, sp::kRiseMps, 0.0f})
                         .has_value();
    }
    CHECK(any);
}

TEST_CASE("hv leave: one press of the forms button leaves a possession at once, no hold") {
    // hv-night row 6: 6- and 15-frame taps never left (the half-second hold of the strip and the toggle).
    CoopEnemyForms::PossessLeave l;
    CHECK_FALSE(l.Step(false, true).leave);
    auto o = l.Step(true, true);
    CHECK(o.leave);
    CHECK(o.eat);
    o = l.Step(true, true);  // held on: once only, still ours
    CHECK_FALSE(o.leave);
    CHECK(o.eat);
    o = l.Step(true, false);  // the possession ended under it: the press stays ours until let go
    CHECK(o.eat);
    CHECK_FALSE(l.Step(false, false).eat);
    // A press begun before the possession is not one; a plain form's press is the strip's / toggle's as before.
    CHECK_FALSE(l.Step(true, false).eat);
    o = l.Step(true, true);
    CHECK_FALSE(o.leave);
    CHECK_FALSE(o.eat);
    l.Step(false, true);
    CHECK(l.Step(true, true).leave);
}

TEST_CASE("hv spirit: held up under an event, his speed is ours for the first frames only (review of A324)") {
    // Flying: every frame ours, no count.
    int hover = 0;
    for (int i = 0; i < 30; ++i) {
        hover = sp::HoverStep(hover, true, true, false);
        CHECK(hover == 0);
        CHECK(sp::WritesSpeed(hover, true));
    }
    // An event over the spirit, and one that made him a Hero again at once: still for kHoverFrames, then the game's.
    for (const bool active : {true, false}) {
        hover = 0;
        int writes = 0;
        for (int i = 0; i < 300; ++i) {
            hover = sp::HoverStep(hover, true, active, active);
            writes += sp::WritesSpeed(hover, true) ? 1 : 0;
        }
        CHECK(writes == sp::kHoverFrames);
    }
    // A Hero again in the middle of it: the count goes on. Given back: nothing written, and the next flight is whole.
    hover = 0;
    int writes = 0;
    for (int i = 0; i < 100; ++i) {
        hover = sp::HoverStep(hover, true, i < 5, i < 5);
        writes += sp::WritesSpeed(hover, true) ? 1 : 0;
    }
    CHECK(writes == sp::kHoverFrames);
    hover = sp::HoverStep(hover, false, false, false);
    CHECK(hover == 0);
    CHECK_FALSE(sp::WritesSpeed(hover, false));
}

namespace {
// Actors' flag words by address; any other address does not read.
struct FlagGuest final : CoopPuppet::Guest {
    std::map<std::uint64_t, std::uint32_t> words;
    bool Read(std::uint64_t at, void* out, std::size_t n) override {
        const auto it = words.find(at);
        if (it == words.end() || n != sizeof it->second) return false;
        std::memcpy(out, &it->second, n);
        return true;
    }
    bool Write(std::uint64_t at, const void* in, std::size_t n) override {
        const auto it = words.find(at);
        if (it == words.end() || n != sizeof it->second) return false;
        std::memcpy(&it->second, in, n);
        return true;
    }
};
}  // namespace

TEST_CASE("hv spirit: our own Navi is not drawn beside the fairy, and comes back") {
    CHECK(sp::HidesOurNavi(true, false));
    CHECK_FALSE(sp::HidesOurNavi(true, true));    // the Navi look: she is the spirit
    CHECK_FALSE(sp::HidesOurNavi(false, false));  // a Hero, or in an enemy

    using CoopHvNavi::Hide;
    constexpr std::uint32_t bits = CoopEnemyForms::BodyHide::kBits;
    constexpr std::uint64_t flags = CoopCharColours::kActorFlags;
    constexpr std::uint64_t first = 0x1000, second = 0x9000;
    FlagGuest g;
    g.words[first + flags] = bits | 0x5u;
    g.words[second + flags] = bits | 0x5u;
    Hide h;
    CHECK(h.Frame(g, first, false) == Hide::Did::nothing);
    CHECK(g.words[first + flags] == (bits | 0x5u));
    CHECK(h.Frame(g, first, true) == Hide::Did::hidden);
    CHECK(g.words[first + flags] == 0x5u);  // (only the model bits)
    g.words[first + flags] |= bits;         // the game shows her itself: hidden again
    CHECK(h.Frame(g, first, true) == Hide::Did::nothing);
    CHECK(g.words[first + flags] == 0x5u);
    CHECK(h.Held());
    // A load: she is gone, then a new one, hidden too; the old one's word is not written again.
    CHECK(h.Frame(g, 0, true) == Hide::Did::nothing);
    CHECK_FALSE(h.Held());
    CHECK(h.Frame(g, second, true) == Hide::Did::hidden);
    CHECK(g.words[first + flags] == 0x5u);
    CHECK(h.Frame(g, second, false) == Hide::Did::shown);
    CHECK(g.words[second + flags] == (bits | 0x5u));
    CHECK_FALSE(h.Held());
    // One the game itself had off stays off.
    g.words[second + flags] = 0x5u;
    h.Frame(g, second, true);
    CHECK(h.Frame(g, second, false) == Hide::Did::shown);
    CHECK(g.words[second + flags] == 0x5u);
}

TEST_CASE("A402: only a Villain's spirit in a session starts no story scene") {
    CHECK(sp::Storyless(true, true, false));
    CHECK_FALSE(sp::Storyless(false, true, false));  // a Hero
    CHECK_FALSE(sp::Storyless(true, false, false));  // solo
    CHECK_FALSE(sp::Storyless(true, true, true));    // in an enemy
}
