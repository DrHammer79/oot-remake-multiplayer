// Tests for switch-look (lichii/hook/coop_switch_look.cpp, sync-coverage row 77): another player's press of a
// stay-down floor switch shows on ours.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "coop/protocol/codec.hpp"
#include "coop_logic_set.h"
#include "coop_switch_look.h"

using namespace CoopSwitchLook;

namespace {

CoopLogicProbe::Plug Plug(std::string_view name, std::uint8_t type, std::uint8_t value) {
    CoopLogicProbe::Plug p;
    p.key = coop::protocol::flag_hash(name) ^ 7u;
    p.type = type;
    p.value = value;
    p.value_word = 0x1000 + p.key % 0x100;
    return p;
}

// ActorLogicBootUpActorIsFirstOn (Deku Tree room D's switch): BootUp in, FirstOn and OnState out.
std::vector<CoopLogicProbe::Plug> FirstOnSwitch(std::uint8_t boot, std::uint8_t on) {
    return {Plug("BootUp", CoopLogicSet::kInputType, boot), Plug("RespawnTrigger", CoopLogicSet::kInputType, 0),
            Plug("FirstOn", CoopLogicProbe::kBool, on), Plug("OnState", CoopLogicProbe::kBool, on)};
}

Sight Seen(std::uint64_t address, bool boot, bool on) {
    Sight s;
    s.address = address;
    s.at = {-10.2f, 79.4f, -9.0f};
    s.boot = boot;
    s.on = on;
    s.can_pulse = true;
    return s;
}

}  // namespace

TEST_CASE("switch look: plugs of a stay-down switch") {
    const Plugs p = ReadPlugs(FirstOnSwitch(1, 0));
    CHECK(p.boot == true);
    CHECK(p.on == false);
    REQUIRE(p.respawn);
    // SteppingOn: the FirstOn input is the saved press.
    const Plugs q = ReadPlugs({Plug("BootUp", CoopLogicSet::kInputType, 0), Plug("FirstOn", CoopLogicSet::kInputType, 1),
                               Plug("OnState", CoopLogicProbe::kBool, 0)});
    CHECK(q.boot == true);
    CHECK_FALSE(q.respawn);
    // A held switch (no FirstOn at all): not ours to touch.
    CHECK_FALSE(ReadPlugs({Plug("BootUp", CoopLogicSet::kInputType, 1), Plug("OnState", CoopLogicProbe::kBool, 0)}).boot);
}

TEST_CASE("switch look: another player's press shows on ours once") {
    Looker looker;
    std::vector<std::string> notes;
    // Before the press: flag off, switch up. Nothing.
    CHECK(looker.Tick({Seen(0xa0, false, false)}, 1000, notes).empty());
    // The other player's press arrives: our flag on, our switch still up. Settles first.
    CHECK(looker.Tick({Seen(0xa0, true, false)}, 1100, notes).empty());
    CHECK(looker.Tick({Seen(0xa0, true, false)}, 1100 + kSettleMs - 1, notes).empty());
    const auto pulse = looker.Tick({Seen(0xa0, true, false)}, 1100 + kSettleMs, notes);
    REQUIRE(pulse.size() == 1);
    CHECK(pulse[0] == 0xa0);
    CHECK(notes.size() == 2);  // its first sight, then the pulse
    // Once per placement, even as a new actor after the respawn.
    CHECK(looker.Tick({Seen(0xb0, true, false)}, 5000, notes).empty());
    CHECK(looker.Tick({Seen(0xb0, true, false)}, 9000, notes).empty());
}

TEST_CASE("switch look: our own press and a switch already down are left alone") {
    Looker looker;
    std::vector<std::string> notes;
    Sight ours = Seen(0xa0, true, false);
    ours.ours = true;
    CHECK(looker.Tick({ours}, 0, notes).empty());
    CHECK(looker.Tick({ours}, 5000, notes).empty());
    CHECK(looker.Tick({Seen(0xa0, true, true)}, 6000, notes).empty());
    CHECK(looker.Tick({Seen(0xa0, true, true)}, 9000, notes).empty());
}

TEST_CASE("switch look: another player steps on and off ours (lane NEXT2-53: the live BootUp stays 0)") {
    Looker looker;
    std::vector<std::string> notes;
    // The stander holds OnState while they stand on it: nothing yet, however long.
    Sight held = Seen(0xa0, false, true);
    held.held = true;
    CHECK(looker.Tick({held}, 1000, notes).empty());
    CHECK(looker.Tick({held}, 9000, notes).empty());
    // Stepped off: their press. One pulse once it settles, though our live BootUp still reads 0.
    CHECK(looker.Tick({Seen(0xa0, false, false)}, 9100, notes).empty());
    const auto pulse = looker.Tick({Seen(0xa0, false, false)}, 9100 + kSettleMs, notes);
    REQUIRE(pulse.size() == 1);
    CHECK(pulse[0] == 0xa0);
    CHECK(looker.Tick({Seen(0xb0, false, false)}, 20000, notes).empty());
    // A held (timed) switch, not a stay-down kind: never.
    Looker other;
    Sight timed = Seen(0xc0, false, true);
    timed.held = true;
    timed.stay_down = false;
    other.Tick({timed}, 1, notes);
    timed.held = false;
    other.Tick({timed}, 2, notes);
    CHECK(other.Tick({timed}, 2 + kSettleMs, notes).empty());
    CHECK(ReadPlugs({Plug("BootUp", CoopLogicSet::kInputType, 1), Plug("OnState", CoopLogicProbe::kBool, 0)}).stay_down == false);
    CHECK(ReadPlugs(FirstOnSwitch(0, 0)).stay_down);
}

TEST_CASE("switch look: another player walks over our plate already down: no pulse (review-2)") {
    Looker looker;
    std::vector<std::string> notes;
    // Our plate is down (our own press, or the room brought it in pressed); its live saved input reads 0.
    CHECK(looker.Tick({Seen(0xa0, false, true)}, 1000, notes).empty());
    Sight held = Seen(0xa0, false, true);
    held.held = true;
    CHECK(looker.Tick({held}, 2000, notes).empty());
    CHECK(looker.Tick({held}, 3000, notes).empty());
    // They step off: the plate stays as it was, nothing re-made.
    for (std::uint64_t t = 3100; t < 3100 + 3 * kSettleMs; t += 100) {
        CHECK(looker.Tick({Seen(0xa0, false, true)}, t, notes).empty());
    }
}

TEST_CASE("switch look: one pulse per visit, even when the respawn leaves a gap or it stays up") {
    Looker looker;
    std::vector<std::string> notes;
    CHECK(looker.Tick({Seen(0xa0, true, false)}, 0 + 1, notes).empty());
    CHECK(looker.Tick({Seen(0xa0, true, false)}, kSettleMs + 1, notes).size() == 1);
    // The pulse's own respawn: a tick without it, then a new actor at the same place, still up (review-0141).
    CHECK(looker.Tick({}, 2000, notes).empty());
    for (std::uint64_t t = 3000; t < 20000; t += 100) {
        CHECK(looker.Tick({Seen(0xc0, true, false)}, t, notes).empty());
    }
    // Another player keeps standing on it: no loop either.
    Sight held = Seen(0xd0, true, true);
    held.held = true;
    for (std::uint64_t t = 20000; t < 30000; t += 100) {
        CHECK(looker.Tick({held}, t, notes).empty());
    }
    // A new scene (Clear): the switch gets its try again.
    looker.Clear();
    CHECK(looker.Tick({Seen(0xe0, true, false)}, 40000, notes).empty());
    CHECK(looker.Tick({Seen(0xe0, true, false)}, 40000 + kSettleMs, notes).size() == 1);
    // No RespawnTrigger to set: said, nothing pulsed.
    Looker other;
    Sight no = Seen(0xd0, true, false);
    no.can_pulse = false;
    other.Tick({no}, 1, notes);
    CHECK(other.Tick({no}, 1 + kSettleMs, notes).empty());
}
