// Tests for the module's dev-line and summary marking (lichii/hook/coop_log_quiet.h, log-quiet phase 2).
#include <doctest/doctest.h>

#include <string>

#include "coop_log_quiet.h"

using CoopLogQuiet::Classify;
using CoopLogQuiet::Kind;

TEST_CASE("log quiet: dev lines are debug, summaries gated, the rest info") {
    CHECK(Classify("coop: digest: t=1 scene=S self=1 room objects=0 h=0") == Kind::debug);
    CHECK(Classify("coop: event: member: our Link 0x1: x") == Kind::debug);
    CHECK(Classify("coop: grass: cut at 1.00 2.00 3.00 radius 1.00 flags 0x0 sent") == Kind::debug);
    CHECK(Classify("coop: grass: got cut from P2 in S at 1 2 3 radius 1") == Kind::debug);
    CHECK(Classify("coop: objects: share gone 00 Land owner 1") == Kind::debug);
    CHECK(Classify("coop: objects: share away Npc_Fairy: off our walk") == Kind::debug);
    CHECK(Classify("fairy coop: puppet: P2 steps: 5 frames (5 moving)") == Kind::debug);
    CHECK(Classify("coop: puppet: P12 body: a teleport still waits") == Kind::debug);
    CHECK(Classify("coop: puppet: P2 native player: second 0x1 state 4") == Kind::debug);
    CHECK(Classify("coop: grass: 1 cuts of the others made here") == Kind::summary);
    CHECK(Classify("coop: drops: 1 lying, 0 own rolls deleted") == Kind::summary);
    CHECK(Classify("coop: pose: P2 limbs: uneven 0.53") == Kind::summary);
    CHECK(Classify("coop: frame: 1 of 277 calls") == Kind::summary);
    // Never touched: warnings/errors, other "share" lines, puppet lines not listed, lines of other writers.
    CHECK(Classify("warning: coop: digest: t=1") == Kind::info);
    CHECK(Classify("coop: objects: share remove 0x1 reason 2") == Kind::info);
    CHECK(Classify("coop: puppet: P2 show at 1 2 3") == Kind::info);
    CHECK(Classify("coop: puppet: Pa steps: 1") == Kind::info);
    CHECK(Classify("coop voice: dauro joined") == Kind::info);
    CHECK(Classify("vk: 120 presents") == Kind::info);
}

TEST_CASE("log quiet: a summary shape is written once per 60 s and only when changed") {
    CoopLogQuiet::SummaryGate gate;
    const std::string a = "coop: drops: 1 lying, 0 own rolls deleted";
    const std::string b = "coop: drops: 2 lying, 0 own rolls deleted";
    CHECK(gate.Write(a, 0));
    CHECK_FALSE(gate.Write(b, 10'000));   // changed but inside 60 s
    CHECK_FALSE(gate.Write(a, 70'000));   // 60 s on but the same text as the written one
    CHECK(gate.Write(b, 70'000));         // 60 s on and changed
    CHECK_FALSE(gate.Write(a, 100'000));
    // Player numbers and NPC names are kept apart; counters are not.
    CHECK(gate.Write("coop: pose: P2 limbs: uneven 0.5", 0));
    CHECK(gate.Write("coop: pose: P3 limbs: uneven 0.5", 0));
    CHECK_FALSE(gate.Write("coop: pose: P3 limbs: uneven 0.7", 1));
    CHECK(CoopLogQuiet::Shape("coop: pose: P23 limbs: uneven 0.75") == "coop: pose: P23 limbs: uneven #.#");
    CHECK(gate.Write("coop: npc-anim: Npc_A copied from P2", 0));
    CHECK(gate.Write("coop: npc-anim: Npc_B copied from P2", 0));  // another name: another shape
}

TEST_CASE("log quiet: Mark puts \"debug: \" on dev lines and held summaries only") {
    CoopLogQuiet::SummaryGate gate;
    CHECK(CoopLogQuiet::Mark(gate, "coop: digest: t=1", 0) == "debug: coop: digest: t=1");
    CHECK(CoopLogQuiet::Mark(gate, "coop: player joined", 0) == "coop: player joined");
    CHECK(CoopLogQuiet::Mark(gate, "debug: coop: native ui: x", 0) == "debug: coop: native ui: x");
    CHECK(CoopLogQuiet::Mark(gate, "coop: frame: 1 of 2", 0) == "coop: frame: 1 of 2");
    CHECK(CoopLogQuiet::Mark(gate, "coop: frame: 3 of 4", 5) == "debug: coop: frame: 3 of 4");
    CHECK(CoopLogQuiet::Mark(gate, "error: coop: frame: 3 of 4", 5) == "error: coop: frame: 3 of 4");
}

TEST_CASE("log quiet: the gate fails open past its shape table") {
    CoopLogQuiet::SummaryGate gate;
    for (std::size_t i = 0; i < CoopLogQuiet::kMaxShapes; ++i)
        CHECK(gate.Write("coop: npc-anim: Npc_" + std::string(1, char('a' + i % 26)) + std::string(1, char('a' + (i / 26) % 26)) +
                             std::string(1, char('a' + (i / 676) % 26)),
                         0));
    CHECK(gate.Write("coop: npc-anim: Npc_new", 0));
    CHECK(gate.Write("coop: npc-anim: Npc_new", 1));  // not tracked: written
}
