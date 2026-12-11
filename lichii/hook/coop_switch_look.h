// SPDX-License-Identifier: GPL-3.0-or-later
//
// switch-look (A086, sync-coverage row 77): another player's press of a stay-down floor switch shows on ours.
//
// Human, in game: "Doesn't show the switch going down when p1 steps on it for p2. just the effects." The press's
// saved flag reaches us and the room follows it (the door, the web, the event), but our switch stays up. A stay-down
// step switch (romfs, every placement of 46: logic ActorLogicBootUpActorIsFirstOn, 31 of them, inputs BootUp,
// Logic_Create, Logic_Delete, RespawnTrigger, outputs FirstOn, OnState, ...; and ActorLogicStepSwitchSteppingOn, 10,
// with a FirstOn input) is pressed by physics: its AI (SwitchStepSliderConstraint, a SelectorSwitchStepOnOff) moves
// the plate on a slider and plays its AS Push and Lock (Obj_StepSwitch_Once). The room graph feeds its BootUp (or
// FirstOn input) from the switch's saved flag (HoldGameDataGetBoolSimple or the placement's autogen Bool), and the
// actor reads it only when it is created: a room loaded with the flag on brings the switch in pressed. Setting
// OnState (CoopLiftRide's stander) gives the outputs only, never the plate.
//
// So, once another player has stood on our stay-down switch and stepped off (the stander, coop_lift_ride.h, held its
// OnState meanwhile: lane NEXT2-53 saw the torch light on B, the plate's BootUp input on the live switch never moved, as
// it is read at its making only; not when our plate was already down before they stood on it), or its saved input reads 1 while its own OnState is 0, we give its unwired
// RespawnTrigger input one pulse (the set-bool's own
// store, coop_logic_set.h, as CoopEyeSwitch's unwired inputs; 0 put back the next frame): the switch is created again
// and comes in the way a room load brings it, pressed. One pulse per placement per scene visit, never more (a switch
// that does not come in pressed, or one another player keeps standing on, is not re-made again). Not when our own Link stands
// on it (our own press: the game's own way), never in race mode, LICHII_COOP_SWITCH_LOOK=0 turns it off.
// Held switches (no saved input) and the Ruto and forced-off kinds have no such input and are left alone.
// No emulator code here: the decision (Looker) is pure (tests/lichii/switch_look_test.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_logic_probe.h"
#include "coop_puppet.h"

namespace CoopSwitchLook {

inline constexpr std::uint64_t kSettleMs = 500;   // the saved input on and OnState off this long first
inline constexpr std::uint64_t kStepMs = 100;     // the calc step reads the switches' plugs at most this often
inline constexpr std::uint64_t kPulseMs = 2000;   // a pulse not put back by then is forgotten (its switch is gone)

// Plug names (Murmur3 of the name is the key, coop::protocol::flag_hash).
inline constexpr std::string_view kBootUp = "BootUp";
inline constexpr std::string_view kFirstOn = "FirstOn";
inline constexpr std::string_view kRespawn = "RespawnTrigger";
inline constexpr std::string_view kOnState = "OnState";

// What a switch's live logic says, from its plugs (CoopLogicProbe::Plug, key = name key xor 7, inputs type 0,
// bool outputs type 7). `boot`: the saved "come in pressed" input: its FirstOn input when it has one
// (ActorLogicStepSwitchSteppingOn), else its BootUp input when the logic has a FirstOn output
// (ActorLogicBootUpActorIsFirstOn); nullopt for any other kind or an unreadable value. `on`: its OnState output.
// `respawn`: its RespawnTrigger input plug (nullopt: none).
struct Plugs {
    bool stay_down = false;  // a FirstOn plug (input or output): one of the two stay-down kinds
    std::optional<bool> boot;
    std::optional<bool> on;
    std::optional<CoopLogicProbe::Plug> respawn;
};
Plugs ReadPlugs(const std::vector<CoopLogicProbe::Plug>& plugs);

// One of our step switches this step.
struct Sight {
    std::uint64_t address = 0;
    std::array<float, 3> at{};
    bool stay_down = true;
    std::optional<bool> boot;
    std::optional<bool> on;
    bool can_pulse = false;    // a RespawnTrigger input we may store into
    bool held = false;         // another player stands on it (the stander sets its OnState)
    bool ours = false;         // our own Link stands on it
};

// The decision: which switches get their RespawnTrigger pulse now. Pure.
class Looker {
public:
    std::vector<std::uint64_t> Tick(const std::vector<Sight>& seen, std::uint64_t now_ms,
                                    std::vector<std::string>& notes);
    void Clear() { places_.clear(); }

private:
    struct State {
        std::uint64_t since_ms = 0;  // the saved input on, our press not seen, since (0: not now)
        bool was_held = false;       // another player stood on it this visit
        bool holding = false;        // another player stands on it now
        std::optional<bool> free_on; // its OnState the last tick nobody else stood on it (the stander sets it to 1)
        bool down_before = false;    // the hold began with the plate already down: stepping off is no press of theirs
        std::uint64_t off_ms = 0;    // they stepped off at (0: not yet)
        bool said = false;           // its first sight said (kind, inputs), once a visit
        bool tried = false;
    };
    // By placement (decimetres): a respawned switch is a new actor at the same place. Kept while unseen (the pulse's
    // own respawn leaves a gap), so a placement gets one pulse per scene visit at most; Clear on a scene change.
    std::map<std::array<int, 3>, State> places_;
};

// The walk side: our step switches this walk (CoopLiftRide::Lift), who stands on which.
struct Want {
    std::uint64_t address = 0;
    std::array<float, 3> at{};
    bool held = false;
    bool ours = false;
};

// The calc thread: reads the wanted switches' plugs, asks the Looker, pulses (CoopCallers contract).
class Presser {
public:
    // `scene`: a new scene forgets the tries (a load brings its switches in pressed).
    void Want(std::vector<CoopSwitchLook::Want> wants, std::uint64_t main, const std::string& scene);
    std::optional<CoopPuppet::Call> Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t now_ms);
    std::vector<std::string> TakeNotes();
    void Clear();

private:
    std::mutex mutex_;
    std::vector<CoopSwitchLook::Want> wants_;
    std::uint64_t main_ = 0;
    std::string scene_;
    std::vector<std::string> notes_;
    // The calc thread's own.
    Looker looker_;
    std::uint64_t next_ms_ = 0;
    struct Pending {
        std::array<float, 3> at{};
        std::uint64_t until_ms = 0;
    };
    std::vector<Pending> pending_;  // pulses whose 0 is still to put back
};

Presser& ThePresser();

}  // namespace CoopSwitchLook
