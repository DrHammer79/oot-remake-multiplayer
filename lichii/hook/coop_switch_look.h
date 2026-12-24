// SPDX-License-Identifier: GPL-3.0-or-later
// switch-look: a switch another player pressed looks pressed on our screen too.
//
// Root cause (one for all kinds): another player's press reaches our room as its result only. The room's event is
// never replayed (coop_event_result.h sets our asker's outputs, the flags land) and a timed switch's output plug is
// held from outside (coop_switch_share.h). Neither tells the switch itself, so its plate stays up, its eye open, its
// crystal dark. Here the switch's own AI is told, by the value it keeps for "I am on", and it does the rest as after a
// local press: the plate goes down with its sound, the eye shuts, the crystal lights, the rusty switch sinks.
//
//   latch_plate  Obj_StepSwitch_A_01, A_04, A_05, Obj_DiveSwitch_A_01: board bool IsOn. Its AI graph writes IsOn in two
//                places only: from BootUp once when the AI starts, and 1 in the selector's On branch; nothing writes 0
//                after that, and IsOn is one of the selector's ForceOn inputs. So a pressed plate stays down when its
//                player steps off, until its room unloads, and there is no let-go. (Kept logs of two-game runs agree:
//                OnState went off only with the plate's actor. In the game with the look on it is not proven yet.)
//   timed_plate  Obj_StepSwitch_A_02: its unwired input BootUp while the other's press lasts, then board bool ForceOff
//                (its Off branch clears it first thing; cleared here too if it did not). Not when our own player
//                pressed or stood on it too (Look::ours): then BootUp only, and its own time runs out.
//   weight_plate Obj_InsideJabu_Jabu_StepSwitch_A_03: its unwired input BootUp while the other's press lasts.
//   eye          Obj_EyeSwitch_A_02, A_03, GlassTruth_A_02: board bools isActive and isInitActive (writes no output).
//   timed_eye    Obj_EyeSwitch_A_05: its own animation commands OnWait and OffWait (writes no output).
//   hammer       Obj_HammerSwitch_A_01: board IsFirstOn 0, then CurrentState 1 (its press animation, then 2 itself).
//   crystal      the SwitchHitOnce ones: board bool Active.
//
// Two sources: the lines the switch share holds (they are held only when no asker of ours can fire), and the room
// events of coop_eye_switch.h's table once our game has them played. latch_plate, hammer and crystal write OnState
// themselves, so an event's switch of those kinds waits until our asker is gone or its guard flag is on: no replay.
// An event played before we came to the switch changes nothing: the room's own load decides then, as in solo.
//
// Not told: switches that arm themselves again (Obj_InsideJabu_Jabu_StepSwitch_A_04, Obj_SwitchHit_A_04 and A_06),
// Obj_LakeHrl_SwitchHit_A_01 (in neither table) and the sun switches (Obj_SolarSwitch_*).
//
// The value names are read from the switches' AI graphs; in the game they are not proven yet. LICHII_COOP_SWITCH_LOOK=0
// turns it off. No emulator code (tests/lichii/switch_look_test.cpp).
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_puppet.h"

namespace CoopSwitchLook {

enum class Kind : std::uint8_t { none, latch_plate, timed_plate, weight_plate, eye, timed_eye, hammer, crystal };
Kind KindOf(std::string_view actor);
// Once told, the switch stays on by itself and writes its OnState: what its plug says then is not our player's press.
bool Latches(Kind kind);
// Whether an event's switch of this kind is told at all, and whether it must wait for our asker (it writes OnState).
bool ForEvent(Kind kind);
inline bool WaitsForAsker(Kind kind) { return Latches(kind); }

inline constexpr std::uint64_t kFindMs = 1000;    // a value not found this long is given up
inline constexpr std::uint64_t kSettleMs = 300;   // after a let-go: the switch's AI puts its own output back
inline constexpr std::uint64_t kWantMs = 2000;    // no walk this long (a load): the holds are over

struct Look {
    std::uint64_t address = 0;
    std::string_view name;  // the actor's, of a static table
    bool ours = false;      // our own player pressed it too, or stands on it
    bool operator==(const Look&) const = default;
};

// Which events of the table were played while we looked at their switch, with another player here.
class Events {
public:
    void Begin() { ++walk_; }
    // One switch of this walk. True from the walk on where its event turned played in front of us.
    bool Rose(std::uint64_t address, std::string_view event, bool played, bool others_here);
    void End();  // forgets the switches this walk did not see (their room went)

private:
    struct State {
        bool played = false;
        bool rose = false;
        std::uint64_t walk = 0;
    };
    std::map<std::pair<std::uint64_t, std::string_view>, State> states_;
    std::uint64_t walk_ = 0;
};

class Looker {
public:
    // Present thread, each objects walk: every switch that is on for another player now. `here`: every switch of this
    // walk (names read during the call only): an input is stored only when no other switch of its kind shares it.
    void Want(const std::vector<Look>& on, const std::vector<Look>& here, std::uint64_t main, std::uint64_t now_ms);
    // The svc caller (CoopCallers contract, as CoopTorchFlame::Flame).
    std::optional<CoopPuppet::Call> Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t now_ms);
    std::vector<std::string> TakeNotes();

private:
    struct State {
        std::string_view name;
        Kind kind = Kind::none;
        bool held = false;
        bool let_go = false;           // the release has begun
        bool ours = false;             // Look::ours at any walk of this hold
        std::size_t step = 0;          // of the kind's steps, done so far
        bool told = false;             // we changed something
        bool noted = false;
        std::uint64_t since_ms = 0;    // the hold or the let-go began
    };
    struct Result {
        std::optional<CoopPuppet::Call> call;
        bool forget = false;
    };
    Result Look1(CoopPuppet::Guest& guest, std::uint64_t actor, State& s, std::uint64_t now_ms);
    std::optional<CoopPuppet::Call> SetBoard(CoopPuppet::Guest& guest, std::uint64_t actor, State& s,
                                             std::string_view key, bool is_s32, std::uint32_t value,
                                             std::uint64_t now_ms);
    void SetBootUp(CoopPuppet::Guest& guest, std::uint64_t actor, State& s, std::uint8_t value, std::uint64_t now_ms);
    std::optional<CoopPuppet::Call> Play(CoopPuppet::Guest& guest, std::uint64_t actor, std::string_view command);
    void Release(State& s, std::uint64_t now_ms);
    void Note(const State& s, const std::string& what);

    std::mutex mutex_;  // everything
    std::map<std::uint64_t, State> states_;  // by actor
    std::vector<std::pair<Kind, std::uint64_t>> plates_;  // the last walk's switches told by an input
    std::uint64_t main_ = 0;
    std::uint64_t wanted_ms_ = 0;
    std::vector<std::string> notes_;
    std::deque<std::uint64_t> frame_;  // still to look at this frame
    std::uint64_t block_ = 0;          // for the animation call only
    bool asked_malloc_ = false;
    bool failed_ = false;
};

Looker& TheLooker();
Events& TheEvents();  // the present thread's

}  // namespace CoopSwitchLook
