// SPDX-License-Identifier: GPL-3.0-or-later
//
// Enemy forms (row 342, docs/enemy-forms.md): the player turns into an enemy kind (phase 1: the Stalchild) and
// back into Link. This file is the pure part (no game memory): the switch, the game's verb and attention numbers the
// form uses, the D-pad Down hold, the pad-to-move driver and the rules that turn the player back into Link. The
// glue (making the form actor through the copy director, asking its moves through the game's "request action
// verb", carrying the hidden Link) uses it.
//
// Numbers, each from the game itself:
// - Action verbs are one enum for every actor (the BSA's table of 282 verbs, CoopBossNative::addr::kActionVerbCount).
//   Its names, in enum order, are a run of strings in the game's main (decompressed main, file offset 0x3eea566:
//   "None", "Walk", "WalkBackwards", ...). Checked against every verb number our merged code already proved in a
//   game: Walk 1, Land 32, Fall 33, Wait 40, Swim 84 (coop_dbno_body.h verb::), BasicAttack 112 (Ganondorf,
//   coop_objects_sync.h), InterruptSmallHit 134, InterruptDie 141, Crawl 234. The Stalchild's own fight AI
//   (Enemy_Stalchild_LandBattle.actionseq.root.ainb, ExecuteBSAInvokeActionVerbWithArgs) asks 1, 40, 96 and 112.
// - The attention ActionType (what the player's A press would do, the player work's do action at +0x1850,
//   coop_dbno_body.h kWorkDoAction) is the enum whose names follow in the same main ("None", "Talk", "Awake",
//   "Lift", "OpenDoor", ...): Crawl is 14 there, the value issue 337 proved in a game.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace CoopEnemyForms {

// ON by default (owner 2026-11-29, "everything that works on as default"): LICHII_COOP_ENEMY_FORMS=0 turns it off;
// unset, empty or any other value is on. The host's toggle may turn it off for a session (glue).
constexpr bool SwitchOn(const char* env_value) {
    return env_value == nullptr || std::string_view(env_value) != "0";
}

// The game's action verbs a form asks (see the top).
namespace verb {
inline constexpr std::int32_t kWalk = 1;
inline constexpr std::int32_t kRun = 4;
inline constexpr std::int32_t kTurn = 22;
inline constexpr std::int32_t kWait = 40;
inline constexpr std::int32_t kAppear = 95;
inline constexpr std::int32_t kDisappear = 96;
inline constexpr std::int32_t kBasicAttack = 112;
inline constexpr std::int32_t kInterruptSmallHit = 134;
inline constexpr std::int32_t kInterruptDie = 141;
}  // namespace verb

// The attention ActionType values (see the top). The ones that send a form back to Link (owner: doors, ladders and
// crawlspaces; the design adds talking and the game's other openings, which a form cannot do).
namespace action {
inline constexpr std::uint32_t kNone = 0;
inline constexpr std::uint32_t kTalk = 1;
inline constexpr std::uint32_t kOpenDoor = 4;
inline constexpr std::uint32_t kOpenShutter = 5;
inline constexpr std::uint32_t kCrawl = 14;
inline constexpr std::uint32_t kOpenForEvent = 20;
inline constexpr std::uint32_t kTalkOnRide = 29;
inline constexpr std::uint32_t kClimb = 30;
inline constexpr std::uint32_t kOpen = 33;
}  // namespace action
constexpr bool SendsBackToLink(std::uint32_t do_action) {
    switch (do_action) {
    case action::kTalk:
    case action::kOpenDoor:
    case action::kOpenShutter:
    case action::kCrawl:
    case action::kOpenForEvent:
    case action::kTalkOnRide:
    case action::kClimb:
    case action::kOpen:
        return true;
    default:
        return false;
    }
}

// The forms (tools/puppet_pack/enemy_forms.py FORMS: the enemy, the pack's actor made from it).
struct Form {
    std::string_view enemy;
    std::string_view actor;
};
inline constexpr std::array<Form, 1> kForms{{{"Enemy_Stalchild", "CoopForm_Stalchild"}}};
// The form actor to make for `enemy`, only when the installed pack has it (coop_puppet.json "forms"); none: the
// player stays plain Link (an old pack, a pack made with forms off, a kind with no form).
std::optional<std::string_view> FormActorFor(std::string_view enemy, const std::set<std::string>& pack_forms);
// The pack's "forms" list from the manifest text (coop_puppet.json); none or not a list of names: empty.
std::set<std::string> PackFormsIn(std::string_view manifest);

// Hold D-pad Down: one toggle once it has been held kHoldMs; it must be let go before the next one. A short press is
// left to the game.
class HoldToggle {
public:
    static constexpr std::uint64_t kHoldMs = 500;
    // True once per hold, at the frame the hold reaches kHoldMs.
    bool Step(bool held, std::uint64_t now_ms);
    void Reset() { since_ms_.reset(), fired_ = false; }
    bool Started() const { return since_ms_.has_value(); }

private:
    std::optional<std::uint64_t> since_ms_;
    bool fired_ = false;
};

// D-pad Down as the game gets it. Only while `armed` (DownArmed: a form could start now, or one is on) it is held back
// while it may still become the hold, so a hold never reaches the game, and a short press is handed on after it is
// let go, for kPulseReads pad reads (late by its length). Not armed (a menu, an event, adult Link, a pack without
// the form, forms off): D-pad Down is the game's as it comes, held too (a menu's scroll). One Step per pad read.
class DownButton {
public:
    static constexpr int kPulseReads = 4;
    struct Out {
        bool toggle = false;  // the hold reached HoldToggle::kHoldMs this read
        bool down = false;    // the game gets D-pad Down this read
    };
    Out Step(bool held, std::uint64_t now_ms, bool armed = true);

private:
    HoldToggle hold_;
    bool was_held_ = false;
    bool fired_ = false;  // this hold toggled: nothing for the game at its release
    int pulse_ = 0;
};

// Whether D-pad Down is ours to watch now (DownButton's `armed`), the module frame's view: a form is on, or one could
// start (forms on, the pack has the form, in play, no event, no menu, and Link a living child: from the caller's read
// once it runs, before that from the module's own reading of the player, solo too: its age and, in a session, the
// objects walk's life; unknown parts arm it, the first hold then reads him).
struct ArmWorld {
    bool form_on = false;
    bool switch_on = true;
    bool form_in_pack = false;
    bool in_play = false;
    bool event = false;
    bool menu = false;
    bool link_known = false;
    bool child = false;
    std::optional<std::int32_t> link_life;
    // Before the caller knows Link (link_known false): the player reading's age and life, when the module has them.
    std::optional<bool> reading_adult;
    std::optional<std::int32_t> reading_life;
};
bool DownArmed(const ArmWorld& w);

// One frame of the pad, as the player's own game reads it.
struct Pad {
    float stick_x = 0;  // -1 left .. 1 right
    float stick_y = 0;  // -1 back .. 1 forward
    bool attack = false;  // B, this frame's press
    bool sink = false;    // A, this frame's press
    float camera_yaw = 0;  // radians: the camera's forward on the ground, 0 = +Z, as atan2(x, z)
};
// One move for the form's main action slot.
struct Move {
    std::int32_t verb = verb::kWait;
    // The place the move goes to or faces (the request's first place); none for Wait.
    std::optional<std::array<float, 3>> place;
    bool start_over = false;  // CoopBossNative::addr::kReqStartOver: a repeated press of the same move
    bool operator==(const Move&) const = default;
};

// The pad to the form's moves. Called once a frame the form is live; gives the move to ask, or none when the slot
// is left as it is (the same walk on, an attack still playing).
class Driver {
public:
    static constexpr float kDeadZone = 0.2f;
    static constexpr float kRunAt = 0.8f;    // stick past this: Run, else Walk
    static constexpr float kStrideM = 2.0f;  // the walk's place: this far ahead along the stick
    // A move the game answered "busy" (CoopBossNative::addr::kActionSlotBusy) is asked again the next frame.
    std::optional<Move> Step(const Pad& pad, const std::array<float, 3>& form_position, std::uint64_t now_ms);
    // The game's answer to the last asked move (taken, or busy: asked again next frame), in the frame it was asked.
    // A taken attack or sink keeps the stick out for kAttackMs / kSinkMs from then.
    void Answer(bool taken, std::uint64_t now_ms);
    bool Sunk() const { return sunk_; }
    void Reset() { *this = Driver{}; }
    // An attack plays this long before the stick moves the form again (the Stalchild's swing; the game's own
    // BasicAttack ends its verb by itself, this only keeps a walk from cutting it).
    static constexpr std::uint64_t kAttackMs = 900;
    static constexpr std::uint64_t kSinkMs = 1200;
    // The same walk (or run) is asked again only when the stick turned more than kReaskTurnRad or kReaskMs went
    // by (its place is kStrideM ahead: asked again before the form gets there), not every frame.
    static constexpr std::uint64_t kReaskMs = 300;
    static constexpr float kReaskTurnRad = 0.17f;  // about 10 degrees

private:
    std::optional<Move> asked_;     // last asked, not answered yet
    std::optional<Move> retry_;     // busy: asked again
    std::int32_t moving_ = verb::kWait;  // what the slot plays now (our last taken move)
    std::uint64_t busy_until_ms_ = 0;
    bool sunk_ = false;
    float asked_yaw_ = 0;                 // the asked walk's yaw (with asked_)
    std::optional<float> walk_yaw_;       // the taken walk's yaw
    std::uint64_t walk_at_ms_ = 0;        // ... and when it was taken
};

// The stick on the ground as the game's camera sees it: the world yaw (atan2(x, z), as Pad::camera_yaw) the stick
// points to and its length (0..1). `clip_from_world` is the drawn frame's matrix (CoopCamera::Frame, row-major):
// forward is where clip w grows (row 3), right where clip x grows (row 0), the same axes the play-test bridge's
// `move` turns a world yaw into the stick with (hookshot/src/coop_playtest_core.cpp MoveAxes, proven in game), so
// the stick's sides are the screen's. None: no usable camera.
struct Stick {
    float yaw = 0;
    float length = 0;
};
std::optional<Stick> StickOnGround(const std::array<float, 16>& clip_from_world, float stick_x, float stick_y);

// Why a form ends (always back to Link, at the form's place).
enum class Leave : std::uint8_t {
    none,
    not_made,     // the form actor was not made in time (Session::kMakeMs), or the game refused it
    no_driver,    // the form is there but its AI never named a node to ask moves with (Session::kNodeMs)
    button,       // the D-pad Down hold again
    link_dead,    // Link's life 0 (his own death and game over play)
    form_gone,    // the form actor went (deleted by the game, fell out of the world)
    do_action,    // a door, a ladder or ivy, a crawlspace, a talk (SendsBackToLink)
    event,        // an event or cutscene started
    scene,        // a loading zone or any scene change
    void_out,     // Link's own void respawn
    switch_off,   // the host turned forms off, or the switch
};
std::string_view LeaveName(Leave l);
struct World {
    bool toggle = false;
    std::optional<std::int32_t> link_life;
    bool form_live = true;
    std::uint32_t do_action = action::kNone;
    bool event = false;
    bool scene_changed = false;
    bool void_out = false;
    bool switch_on = true;
};
Leave LeaveFor(const World& w);

// The starting rules: a form starts only from plain play (no event, no menu, alive, on the ground, a child for the
// Stalchild: the game's Stalchild is the child's night enemy; an adult keeps Link until a later phase picks forms
// for him).
struct StartWorld {
    bool switch_on = true;
    bool form_in_pack = false;
    bool event = false;
    bool menu = false;
    bool on_ground = true;
    bool child = true;
    std::optional<std::int32_t> link_life;
};
enum class NoStart : std::uint8_t { none, switch_off, not_in_pack, event, menu, in_air, adult, dead };
NoStart CanStart(const StartWorld& w);
std::string_view NoStartName(NoStart n);

// Owner (B #184): while in a form the player keeps Link's hearts. The form's own Life component takes the game's hits
// (its hit reactions play); each frame what it lost is taken off Link's life instead (Life components count in the
// same units, quarter hearts for Link) and the form's life is put back, so the form never dies of its own life:
// Link at 0 ends the form (Leave::link_dead) and the game's own death (or down but not out) runs for Link. The form's
// life is first raised to kFormLife, and the value the game keeps after that (a clamp to its max) is the base.
class Hearts {
public:
    static constexpr std::int32_t kFormLife = 1000;
    struct Out {
        std::optional<std::int32_t> write_form;  // the form's life to write now
        std::int32_t hurt_link = 0;              // quarter hearts to take off Link now
    };
    // One frame's read of the form's life (none: not read).
    Out Step(std::optional<std::int32_t> form_life);
    void Reset() { *this = Hearts{}; }

private:
    bool raised_ = false;
    std::optional<std::int32_t> base_;
};

// Link's body hidden while in a form, by the bit the game's own AI setter changes: ExecuteModelSetVisible's execute
// (main+0x2737e50; its twin main+0x28ddf10) takes the node's actor [[[node+8]+8]+0x1f0] and, for its input IsVisible
// (string main+0x3d7070b, the node's only input), ldset (true) / ldclr (false) 0x800000 on the word actor+0x4ac. The
// old shown bit 0x10000 (proven on gear pieces, coop_char_colours.h) is cleared with it. Only the bits WE cleared are
// set again on leave: a bit the game itself had off (an event hid him) stays as the game left it. The word is changed
// with an atomic set/clear (Guest::Fetch32), as the game's ldset/ldclr, so a game bit set in between is never lost.
class BodyHide {
public:
    static constexpr std::uint32_t kModelVisibleBit = 0x800000;  // ExecuteModelSetVisible's IsVisible
    static constexpr std::uint32_t kShownBit = 0x10000;          // CoopCharColours::kShownBit
    static constexpr std::uint32_t kBits = kModelVisibleBit | kShownBit;
    // Each frame of hiding kBits are cleared; `before` is the word just before that clear (our bits: those it had on).
    void Hidden(std::uint32_t before) { ours_ |= before & kBits; }
    // Leaving: the bits to set again (only ours), and nothing of ours left.
    std::uint32_t Back() { return std::exchange(ours_, 0u); }
    std::uint32_t Ours() const { return ours_; }
    void Reset() { ours_ = 0; }

private:
    std::uint32_t ours_ = 0;
};

// Link's body (collision) off while in a form, as the game's own ExecutePhysicsChangeRigidBodyEnableLayerMask-
// ByLayerHitMaskEntity node does it (string main+0x3da2fd0, GetName main+0x278c990, vtable main+0x49b9408): its
// enter (slot 10, main+0xdccd70) keeps the body's current layer mask (u64 body+0x120, read so only when body+0x68 is 0
// and no pending change: [body+0x60]+0x100 bit 14) and calls the game's layer-mask setter main+0x15b3a0(body, mask);
// its leave (slot 12, main+0xc64250) calls the setter with the kept mask. We set mask 0 (no layer) on every body of
// Link's physics lists (as the game's OneshotChangeForceNoHitMode, main+0x295f0d0, walks them: [[actor+0x270]+0x50]
// +0x20: entities s32 n +0x18, list +0x20; sensors s32 n +0x38, list +0x40; each entry [+8] a group of s32 n at +0x10,
// 0x18-byte items at +0x18, the body at item +8) and on leave give each body still Link's its kept mask back.
class BodyOff {
public:
    struct Body {
        std::uint64_t body = 0;
        std::uint64_t mask = 0;  // body+0x120
        bool settled = false;    // no pending change (the node's own read rule)
    };
    using Set = std::pair<std::uint64_t, std::uint64_t>;  // (body, mask): one setter call
    // A frame in the form: Link's bodies read now; the setter calls to make now (each body with a layer on: kept and
    // set to 0; a body the game turned on again in between keeps its newer mask as the one given back).
    std::vector<Set> Off(const std::vector<Body>& now);
    // Leaving: Link's bodies read now; the calls giving back each kept mask to a body still listed and still at 0
    // (one the game set itself in between keeps the game's). Nothing kept afterwards.
    std::vector<Set> Back(const std::vector<Body>& now);
    std::size_t Kept() const { return kept_.size(); }
    void Reset() { kept_.clear(); }

private:
    std::vector<Set> kept_;
};

// The present thread's rules, one Step a module frame: when the form is wanted (the copy director makes it at Link's
// place) and when the player is back to Link. Every part missing ends in plain Link: a form not made within kMakeMs,
// a form whose own AI named no node to ask with within kNodeMs (no move could be asked: the boss copies' rule, a
// move with no node is dropped), the form gone, the switch off.
class Session {
public:
    static constexpr std::uint64_t kMakeMs = 4000;
    static constexpr std::uint64_t kNodeMs = 3000;
    struct In {
        bool toggle = false;            // DownButton's toggle since the last Step
        StartWorld start;               // (its link_life, event, menu, child also used to leave)
        std::optional<std::string> scene;
        std::array<float, 3> link{};    // Link's place (the form is made there)
        bool link_known = false;        // Link read this frame (false: a load, the title: nothing starts)
        bool form_live = false;         // the director made the form and it is on the actor list
        bool node = false;              // a node of the form's own AI is known
        std::uint32_t do_action = action::kNone;
    };
    struct Out {
        bool want = false;              // the form copy is wanted (keep it / make it)
        std::uint64_t epoch = 0;        // a new one for each form made (the copy's key)
        std::array<float, 3> at{};      // where it is made
        Leave left = Leave::none;       // this Step ended the form
        NoStart refused = NoStart::none;  // this Step's toggle was refused
    };
    Out Step(const In& in, std::uint64_t now_ms);
    bool On() const { return state_ != State::off; }

private:
    enum class State : std::uint8_t { off, making, live };
    State state_ = State::off;
    std::uint64_t since_ms_ = 0;
    std::uint64_t epoch_ = 0;
    std::array<float, 3> at_{};
    std::optional<std::string> scene_;
};

}  // namespace CoopEnemyForms
