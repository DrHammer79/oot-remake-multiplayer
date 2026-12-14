// Tests for the stand-in's rules (lichii/hook/coop_puppet_standin.h, design-no-pack-visible-players-0143 phase 0):
// the names, CoopStandIn::Decide's whole table and the probe meter. No game.
#include <doctest/doctest.h>

#include <string>

#include "coop_puppet_standin.h"

namespace si = CoopStandIn;

TEST_CASE("stand-in: the game's pause Link of each age, and what a name shows") {
    CHECK(si::ActorFor(false) == "PouchPlayer_Child");
    CHECK(si::ActorFor(true) == "PouchPlayer_Adult");
    CHECK(si::IsStandIn("PouchPlayer_Child"));
    CHECK(si::IsStandIn("PouchPlayer_Adult"));
    CHECK_FALSE(si::IsStandIn("PouchPlayer_Adult_Pvp"));
    CHECK_FALSE(si::IsStandIn("CoopPuppet_Child"));
    CHECK(si::IsAdult("PouchPlayer_Adult"));
    CHECK_FALSE(si::IsAdult("PouchPlayer_Child"));
    CHECK(si::BodyOf("") == si::Body::name_only);
    CHECK(si::BodyOf("PouchPlayer_Child") == si::Body::standin);
    CHECK(si::BodyOf("CoopNative_Adult") == si::Body::native);
    CHECK(si::BodyOf("CoopNative_Child_C012") == si::Body::native);
    CHECK(si::BodyOf("CoopPuppet_Child_Blue") == si::Body::puppet);
    CHECK(si::BodyOf("CoopPuppet_Adult_Quiet") == si::Body::puppet);
    CHECK(std::string(si::Name(si::Body::standin)) == "stand-in");
    CHECK(std::string(si::Name(si::Body::name_only)) == "name tag only");
    // Rule (b)'s "a pack body of this age was taken": puppets and real Player copies of that age, nothing else.
    CHECK(si::IsPackBodyOf("CoopPuppet_Child", false));
    CHECK(si::IsPackBodyOf("CoopPuppet_Child_Red_Pvp", false));
    CHECK(si::IsPackBodyOf("CoopNative_Adult", true));
    CHECK_FALSE(si::IsPackBodyOf("CoopNative_Adult", false));
    CHECK_FALSE(si::IsPackBodyOf("PouchPlayer_Child", false));
    CHECK_FALSE(si::IsPackBodyOf("Dm_Npc_Navi_Look3", false));
}

TEST_CASE("stand-in: the test switch reads 1 and 0, anything else is unset") {
    CHECK(si::SwitchOf(nullptr) == si::Switch::unset);
    CHECK(si::SwitchOf("1") == si::Switch::on);
    CHECK(si::SwitchOf("0") == si::Switch::off);
    CHECK(si::SwitchOf("") == si::Switch::unset);
    CHECK(si::SwitchOf("yes") == si::Switch::unset);
}

TEST_CASE("stand-in: Decide, phase 0 (only the switch reaches it)") {
    si::In in;
    in.pack_missing = true;  // even with no pack: unset is today's rungs in phase 0
    CHECK(si::Decide(in).body == si::Body::puppet);
    CHECK(si::Decide(in).why.empty());
    in.sw = si::Switch::off;
    in.rules = true;
    CHECK(si::Decide(in).body == si::Body::puppet);  // 0: never, rules or not
    in = {};
    in.sw = si::Switch::on;
    in.plain_taken = true;  // 1: everyone, pack or not
    CHECK(si::Decide(in).body == si::Body::standin);
    CHECK(si::Decide(in).why == "test switch");
    in.standin_refused = si::kStandInRefused - 1;
    CHECK(si::Decide(in).body == si::Body::standin);
    in.standin_refused = si::kStandInRefused;
    CHECK(si::Decide(in).body == si::Body::name_only);
    CHECK(si::Decide(in).why == "PouchPlayer_Child refused 6x");
    in.standin_refused = 0;
    in.adult = true;
    in.standin_timeouts = si::kStandInTimeouts;
    CHECK(si::Decide(in).body == si::Body::name_only);
    CHECK(si::Decide(in).why == "PouchPlayer_Adult timed out 2x");
}

TEST_CASE("stand-in: Decide's rules (a), (b) and rung 4 (written now, on from phase 1)") {
    si::In in;
    in.rules = true;
    CHECK(si::Decide(in).body == si::Body::puppet);  // a pack, nothing refused: today
    // (a) no pack known at start: the stand-in at the first create, with the reason.
    in.pack_missing = true;
    in.missing_why = "no puppet pack at <profile>/mods/coop-puppet";
    CHECK(si::Decide(in).body == si::Body::standin);
    CHECK(si::Decide(in).why == "no puppet pack (no puppet pack at <profile>/mods/coop-puppet)");
    // Once this age's pack body was taken in this run, rung 3 is closed (a later refusal is a load's).
    in.plain_taken = true;
    CHECK(si::Decide(in).body == si::Body::puppet);
    CHECK(si::Decide(in).why == "CoopPuppet_Child made: the pack works");
    // (b) only at the chain's last name, with the player's streak at kPlainRefused.
    in = {};
    in.rules = true;
    in.refused_streak = si::kPlainRefused;
    CHECK(si::Decide(in).body == si::Body::puppet);  // not the last name: today's fallbacks first
    in.last_name = true;
    in.refused_streak = si::kPlainRefused - 1;
    CHECK(si::Decide(in).body == si::Body::puppet);
    in.refused_streak = si::kPlainRefused;
    CHECK(si::Decide(in).body == si::Body::standin);
    CHECK(si::Decide(in).why == "CoopPuppet_Child refused 6x, never made");
    in.refused_streak = 0;
    in.adult = true;
    in.last_timeouts = si::kPlainTimeouts - 1;
    CHECK(si::Decide(in).body == si::Body::puppet);
    in.last_timeouts = si::kPlainTimeouts;
    CHECK(si::Decide(in).body == si::Body::standin);
    CHECK(si::Decide(in).why == "CoopPuppet_Adult timed out 2x, never made");
    // 4: the stand-in failed too: the name tag only.
    in.standin_refused = si::kStandInRefused;
    CHECK(si::Decide(in).body == si::Body::name_only);
    // The switch off overrides every rule.
    in.sw = si::Switch::off;
    CHECK(si::Decide(in).body == si::Body::puppet);
}

TEST_CASE("stand-in: an age's counts end it at 6 refusals or 2 timeouts in a row") {
    si::Age a;
    CHECK_FALSE(a.Ended());
    a.refused = si::kStandInRefused - 1;
    CHECK_FALSE(a.Ended());
    a.refused = si::kStandInRefused;
    CHECK(a.Ended());
    a = {};
    a.timeouts = si::kStandInTimeouts;
    CHECK(a.Ended());
}

TEST_CASE("stand-in meter: what the game did between our frames, creates per minute, the line") {
    si::Meter m;
    m.Created(1000);
    // Nothing written yet: nothing counted.
    m.Read(si::Meter::Vec3{0, 0, 0}, si::Meter::Mat3{1, 0, 0, 0, 1, 0, 0, 0, 1}, 0x810000u);
    CHECK(m.moved() == 0);
    m.Wrote({1, 2, 3}, si::Meter::Mat3{1, 0, 0, 0, 1, 0, 0, 0, 1}, true);
    // Left as we wrote it: nothing.
    m.Read(si::Meter::Vec3{1, 2, 3}, si::Meter::Mat3{1, 0, 0, 0, 1, 0, 0, 0, 1}, 0x810000u);
    CHECK(m.moved() == 0);
    CHECK(m.turned() == 0);
    CHECK(m.hidden() == 0);
    // The game moved, turned and hid it.
    m.Wrote({1, 2, 3}, si::Meter::Mat3{1, 0, 0, 0, 1, 0, 0, 0, 1}, true);
    m.Read(si::Meter::Vec3{1, 2.5f, 3}, si::Meter::Mat3{0, 0, 1, 0, 1, 0, -1, 0, 0}, 0x10000u);
    CHECK(m.moved() == 1);
    CHECK(m.turned() == 1);
    CHECK(m.hidden() == 1);
    // A park (ours) is no hide of the game's.
    m.Wrote({1, -498, 3}, std::nullopt, false);
    m.Read(si::Meter::Vec3{1, -498, 3}, std::nullopt, 0x810000u);
    m.Read(si::Meter::Vec3{1, -498, 3}, std::nullopt, 0x0u);
    CHECK(m.hidden() == 1);
    // Creates per minute: those of the last 60 s (a new actor: its read-back starts again, drawn bits "-").
    m.Created(30000);
    m.Created(50000);
    CHECK(m.CreatesPerMinute(55000) == 3);
    CHECK(m.CreatesPerMinute(61000) == 2);
    // One line each kLineMs.
    CHECK(m.Due(61000));
    CHECK_FALSE(m.Due(61000 + si::kLineMs - 1));
    CHECK(m.Due(61000 + si::kLineMs));
    const std::string line = m.Line(2, "PouchPlayer_Child", 4u, std::nullopt, 61000);
    CHECK(line == "standin: P2 PouchPlayer_Child state 4 drawn bits - hidden by the game x1 turned by the game x1 "
                  "moved by the game x1 creates per minute 2 alive after load: - in menu list: n/a");
    // The menu (Hookshot only): no, then the slot that held it.
    m.MenuKnown();
    CHECK(m.Line(2, "PouchPlayer_Child", 4u, true, 61000).find("alive after load: yes in menu list: no") !=
          std::string::npos);
    m.InMenu(1);
    m.InMenu(3);  // (the first slot seen is kept)
    CHECK(m.Line(2, "PouchPlayer_Child", 4u, false, 61000).find("alive after load: no in menu list: slot 1") !=
          std::string::npos);
}

TEST_CASE("stand-in: the chain's last name per age (rule (b)) and its twins, never a colour or a character") {
    using CoopStandIn::LastNameAge;
    CHECK(LastNameAge("CoopPuppet_Child") == std::optional<bool>(false));
    CHECK(LastNameAge("CoopPuppet_AdultQuiet") == std::optional<bool>(true));
    CHECK(LastNameAge("CoopPuppet_Child_NoLift_Pvp") == std::optional<bool>(false));
    CHECK(LastNameAge("CoopPuppet_Adult_Carry") == std::optional<bool>(true));
    CHECK(LastNameAge("CoopNative_Adult") == std::optional<bool>(true));
    CHECK_FALSE(LastNameAge("CoopNative_Adult", true));  // (its timeouts fall back to the puppet: not last)
    CHECK(LastNameAge("CoopPuppet_Adult", true) == std::optional<bool>(true));
    CHECK_FALSE(LastNameAge("CoopPuppet_Child_Red"));
    CHECK_FALSE(LastNameAge("CoopPuppet_Child_Green"));
    CHECK_FALSE(LastNameAge("CoopNative_Child_C012"));
    CHECK_FALSE(LastNameAge("PouchPlayer_Child"));
    CoopStandIn::Age a;
    a.LastRefused(5);
    CHECK_FALSE(a.Opened());
    a.LastRefused(2);  // (a new streak after a leave: the latest, not the most)
    CHECK(a.last_streak == 2);
    a.LastRefused(6);
    CHECK(a.Opened());
    a.LastRefused(1);  // kept once open
    CHECK(a.last_streak == 6);
    CoopStandIn::Age b;
    b.LastTimedOut();
    CHECK_FALSE(b.Opened());
    b.LastTimedOut();
    CHECK(b.Opened());
}
