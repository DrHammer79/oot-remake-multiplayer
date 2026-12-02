// Squadala co-op: row 342 P-ANCHOR (reports/forms-design-342.md section 3): our real Link while the player is in an
// enemy form. He stays in the world (hearts, items, the save, "the player" for scenes, the camera and Navi) but:
// - hidden (his model bits, ef::BodyHide, and his gear pieces, CoopCharColours::HideGear),
// - taking no hit on his sensor bodies (the game's no-hit state, ef::NoHit),
// - his BODY out of the world: every ENTITY body's layer mask to 0 by the game's own layer-mask setter, kept masks
//   given back on leave (EntityOff); his SENSOR bodies are kept, so loading zones, exits and doors still see him,
// - his character controller in the game's own "Free" move state (MoveState), so it neither falls nor snaps,
// - put on the form's place each frame (the form's actor place = its ground point; no height added) by the
//   physics-aware setter (CoopPuppet::addr::kSetMatrix).
// Why: with his entity bodies on, his body and the form's overlap on one spot and push each other every physics step;
// he was put back the next frame and the camera, which follows him, shook (design section 3, case A).
//
// Every address below cites the game function it was read from (dump/generated/main, lifted main.plain).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop_char_colours.h"
#include "coop_enemy_forms.h"
#include "coop_puppet.h"

namespace CoopFormAnchor {

namespace addr {
// Link's physics: [[actor+0x270]+0x50]+0x20 = his body lists, as the game's OneshotChangeForceNoHitMode
// (main+0x295f0d0) walks them: entities s32 n +0x18, list +0x20; sensors s32 n +0x38, list +0x40; each entry [+8] a
// group of s32 n at +0x10, 0x18-byte items at +0x18, the body at item +8 (cited in f876719d1, review-c123-27 OK).
inline constexpr std::uint64_t kComponentPhysics = 0x50;
inline constexpr std::uint64_t kPhysicsBodies = 0x20;
inline constexpr std::uint64_t kEntityCount = 0x18, kEntityList = 0x20;
inline constexpr std::uint64_t kSensorCount = 0x38, kSensorList = 0x40;
inline constexpr std::int32_t kMaxBodyList = 64;  // (a sanity bound for the read)
// Exits / areas see Link by his SENSOR Player_ForArea (Player_Base.pack Phive/RigidBodySensorParam/Player_ForArea,
// LayerSensor Player); his entity bodies are Player_ElasticBody* / CharacterMatterRigidBodyParam Player*
// (LayerEntity Player): reports/native-player-0121-4.md "Where the rest really lives". Only entities go off.

// The game's layer-mask setter main+0x15b3a0(body, u64 mask): for each layer bit 0..22, set in the mask = enabled
// (body+0x98 |= bit, body+0xa0 &= ~bit), clear = disabled (the other way), then body+0x100 |= 0x4000 (a change
// pending, applied by the physics step). Mask 0 = no layer on: the body touches nothing.
// The node ExecutePhysicsChangeRigidBodyEnableLayerMaskByLayerHitMaskEntity (name main+0x3da2fd0, GetName
// main+0x278c990) enter main+0xdccd70 keeps the body's mask u64 body+0x120, read so only when body+0x68 is 0 and no
// change is pending ([body+0x60] 0, or [[body+0x60]+0x100] bit 14 clear), and its leave main+0xc64250 gives it back.
inline constexpr std::uint64_t kLayerMaskSetter = 0x15b3a0;
inline constexpr std::uint64_t kBodyMask = 0x120;
inline constexpr std::uint64_t kBodyPendingA = 0x68;
inline constexpr std::uint64_t kBodyPendingB = 0x60;
inline constexpr std::uint64_t kBodyPendingFlags = 0x100;
inline constexpr std::uint64_t kBodyPendingBit = 1ull << 14;

// The game's no-hit setter main+0x158d40(body, flag) (ef::NoHit has the citations).
inline constexpr std::uint64_t kNoHitSetter = 0x158d40;

// The node ExecutePhysicsSetCharacterMoveStateFree: name main+0x3ccb64f, GetName main+0x2791340 (vtable slot at
// main+0x49bb608; file 0x49b9958), enter (GetName slot +0x50) main+0x2791100, leave (+0x60) main+0x27912a0, which
// calls main+0x2791210 when its param byte [[node+0x20]] is 1. Both take the node's actor [[[node+8]+8]+0x1f0] and
// its controller [[[[actor+0x270]+0x50]+0x20]+0x10]+8 (0: nothing done), the controller's move-state machine
// m = [controller+0x48]: the state now s32 m+0x58 (3 states, at m+0x40), the one before s32 m+0x5c.
// enter: state now not 2 -> the old state's exit (its vtable +0x38), its s32 +0x14 and byte +0x18 cleared,
//        m+0x5c = old, m+0x58 = 2 (Free). Writes the node's own result word node+0x18 and byte node+0x1f.
// leave (main+0x2791210): state now not 0 -> the same exit, m+0x58 = 0 (on the ground).
inline constexpr std::uint64_t kFreeEnter = 0x2791100;
inline constexpr std::uint64_t kFreeLeave = 0x2791210;
inline constexpr std::uint64_t kNodeActor = 0x1f0;
inline constexpr std::uint64_t kCct = 0x10, kCctController = 0x8;
inline constexpr std::uint64_t kControllerStates = 0x48, kStateNow = 0x58;
inline constexpr std::int32_t kStateGround = 0, kStateFree = 2;
}  // namespace addr

// Link's entity bodies off (layer mask 0) and back: f876719d1's reviewed BodyOff rules, on the entity list only.
class EntityOff {
public:
    struct Body {
        std::uint64_t body = 0;
        std::uint64_t mask = 0;  // body+0x120
        bool settled = false;    // no pending change (the node's own read rule)
    };
    using Set = std::pair<std::uint64_t, std::uint64_t>;  // (body, mask): one setter call
    // A frame in the form: the bodies read now; the calls to make now (each settled body with a layer on: its mask
    // kept and set to 0; a body the game turned on again in between keeps its newer mask as the one given back).
    std::vector<Set> Off(const std::vector<Body>& now);
    // Leaving: the bodies read now; the calls giving back each kept mask to a body still listed and still at 0 (one
    // the game set itself in between keeps the game's). Nothing kept afterwards.
    std::vector<Set> Back(const std::vector<Body>& now);
    std::size_t Kept() const { return kept_.size(); }
    void Reset() { kept_.clear(); }

private:
    std::vector<Set> kept_;
};

// The controller's Free move state: the call to make this frame.
class MoveState {
public:
    enum class Do : std::uint8_t { none, free, back };
    // `in_form`: the form is live; `now`: the state read now (none: unread, nothing done).
    // In the form: Free asked while the state is not Free (asked again if the game changes it back). A state that was
    // Free before our first ask is the game's: never given back by us. Leaving: back to the ground only when we set
    // Free and it is still Free (a state the game changed itself is left as it is).
    Do Step(bool in_form, std::optional<std::int32_t> now);
    bool Ours() const { return ours_; }
    void Reset() {
        ours_ = false;
        seen_ = false;
    }

private:
    bool ours_ = false;  // we set Free in this spell
    bool seen_ = false;  // the first state of this spell was read
};

// A node for the Free node's functions: they read only [[[node+8]+8]+0x1f0] (the actor) and write node+0x18 (u32)
// and node+0x1f (byte). Laid out in one game block at `at`: node at +0, its +8 -> at+0x40, whose +8 -> at+0x80,
// whose +0x1f0 = the actor.
struct FakeNode {
    static constexpr std::size_t kSize = 0x280;
    static std::array<std::uint8_t, kSize> Build(std::uint64_t at, std::uint64_t actor);
};

// The whole anchor, driven by the forms caller one game call at a time (as CoopEnemyFormsGame's Caller::Next):
// Begin once a frame, then Next until it gives none, Answer after each call it gave.
class Anchor {
public:
    using SayFn = std::function<void(const std::string&)>;
    explicit Anchor(SayFn say) : say_(std::move(say)) {}

    // A new frame. `main` 0: no game (all ours dropped). `link`: our Link's actor (0 none: his bodies went with him,
    // nothing of ours is called on them). `form`: the live form's actor (0: none, Link given back), `form_at` its
    // place (actor +0x31c).
    void Begin(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t form,
               const std::array<float, 3>& form_at);
    // The next game call this frame (none: nothing more this frame).
    std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest);
    void Answer(std::uint64_t result);
    bool Hidden() const { return hidden_; }

private:
    enum class Pending : std::uint8_t { none, malloc, call };
    struct Slot {
        std::uint64_t body = 0;
        std::uint64_t value_at = 0;
    };
    std::vector<Slot> NoHitSlots(CoopPuppet::Guest& guest) const;
    std::vector<EntityOff::Body> Entities(CoopPuppet::Guest& guest) const;
    std::optional<std::int32_t> StateNow(CoopPuppet::Guest& guest) const;
    void Hide(CoopPuppet::Guest& guest);
    void Show(CoopPuppet::Guest& guest);
    void Drop();
    CoopCharColours::Game GameOf(CoopPuppet::Guest& guest) const;
    std::optional<CoopPuppet::Call> FreeCall(CoopPuppet::Guest& guest, std::uint64_t function);

    SayFn say_;
    std::uint64_t main_ = 0, link_ = 0, form_ = 0;
    std::array<float, 3> form_at_{};
    std::uint64_t block_ = 0;  // the fake node's game block (kept: freed with the game)
    Pending pending_ = Pending::none;
    bool malloc_tried_ = false, placed_ = false, state_done_ = false;
    bool hidden_ = false;
    int frees_ = 0;  // Free asks made (logged: the first few; more than one a spell = the game set it back)
    CoopEnemyForms::BodyHide body_;
    CoopEnemyForms::NoHit no_hit_;
    EntityOff entities_;
    MoveState state_;
    std::vector<CoopCharColours::GearPiece> gear_;
    std::vector<CoopPuppet::Call> calls_;  // the setter calls still to make this frame
};

}  // namespace CoopFormAnchor
