// SPDX-License-Identifier: GPL-3.0-or-later
//
// fix/barinade-arm-return-0153 (NEXT2-215): Barinade's arm that is off in its owner's game is cut here by her own cut.
//
// Her cut (OneshotBarinadeCutArm, main+0x295d8a0) does more than the arm's 'Break': it unbinds the Arm actor from her bone
// (its ModelBind), throws it, and turns that arm's two targets and its hit off. A player who was there has all of it: the
// owner's cut verb runs on their copy. One who comes back later gets a new, bound arm and only the owner's resting 'Break'
// played on it: it stayed tied to her mouth and hung to the floor. So an arm whose owner shows 'Break' while ours is still
// bound gets the two calls her cut makes for one arm:
//   - main+0x295e4e0 (Barinade, node, part 4/5/6, item 0/1/2, &bone name): the arm's Break, unbind and throw. The node only
//     goes into the play request (0 in ours, as in every play the Mover asks for);
//   - main+0x295e7b0 (node, &upper target, &target, item): the targets and the hit off. It reads only the actor of the
//     node ([[[node + 8] + 8] + 0x1f0]); the node block is ours.
// Which of the three an Arm actor is comes from her own ActorHolder "Arm", asked as the cut asks it (the entry's slot
// 0xa8). Her body's moves (the hanging stump) are her slots' animations, shared as before.
//
// On the visit of the cut itself her own cut comes a few frames after the first 'Break': ours waits (kRestFrames,
// kWaitMs) and does nothing on an arm that is unbound by then. Solo: no copies, nothing asked. LICHII_COOP_ARM_CUT=0 asks
// nothing. Read from main 1.1.1; tests/lichii/arm_cut_test.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "coop_puppet.h"

namespace CoopArmCut {

inline constexpr std::string_view kBoss = "Enemy_DungeonBoss_Barinade";
inline constexpr std::string_view kArm = "Enemy_DungeonBoss_Barinade_Arm";
inline constexpr std::string_view kBreak = "Break";

namespace addr {
inline constexpr std::uint64_t kCut = 0x295e4e0;      // one arm's Break, unbind and throw
inline constexpr std::uint64_t kTargets = 0x295e7b0;  // its targets and its hit off
inline constexpr std::uint64_t kActorComponents = 0x270;
inline constexpr std::uint64_t kModelBind = 0x18;     // components: the ModelBind (main+0xf55ee0), 0 after her cut
inline constexpr std::uint64_t kHolder = 0x110;       // components: the ActorHolder (main+0x93f170)
inline constexpr std::uint64_t kPhysics = 0x50;       // components: -> +0x20 the part list the cut looks in
inline constexpr std::uint64_t kPhysicsParts = 0x20;
inline constexpr std::uint64_t kPartCount = 0x148;    // part list (main+0x380b5f0): s32
inline constexpr std::uint64_t kPartRows = 0x150;     // -> rows of 0x10, +0 the part
inline constexpr std::uint64_t kPartIndex = 0x15f;    // u8 by part: its row
// ActorHolder (main+0x942c00): a table of 0x20 rows by name hash: +0 hash, +0x10 items, +0x18 -> their entries.
inline constexpr std::uint64_t kHolderRows = 0x28;
inline constexpr std::uint64_t kHolderSize = 0x34;
inline constexpr std::uint64_t kRowStride = 0x20;
inline constexpr std::uint64_t kRowCount = 0x10;
inline constexpr std::uint64_t kRowEntries = 0x18;
inline constexpr std::uint64_t kEntryActor = 0xa8;    // an entry's vtable: (entry, holder's actor) -> the held actor
// ModelBind: bound to something, as its unbind asks (main+0x960340).
inline constexpr std::uint64_t kBindActorBone = 0x80;  // s32, -1 none
inline constexpr std::uint64_t kBindLink = 0x20;
inline constexpr std::uint64_t kBindIdA = 0x38;        // u16, 0xffff none
inline constexpr std::uint64_t kBindIdB = 0x3a;
// Our block: the node, its owner and holder, and the name pointers.
inline constexpr std::uint64_t kNodeOwner = 0x08;
inline constexpr std::uint64_t kNames = 0x80;
inline constexpr std::uint64_t kOwner = 0xc0;
inline constexpr std::uint64_t kNodeHolder = 0x100;
inline constexpr std::uint64_t kNodeHolderActor = 0x1f0;
inline constexpr std::uint64_t kBlockSize = kNodeHolder + kNodeHolderActor + 0x10;
}  // namespace addr

inline constexpr std::uint32_t kArmHolder = 0xb0aee05f;  // Murmur3("Arm"), coop_holders.inc
struct Item {
    std::uint32_t part;           // the damage component's bit, the part list's name
    std::uint64_t bone;           // main+: 'Up_Arm_7_C' / '_L' / '_R'
    std::uint64_t upper, target;  // main+: 'TgtUpperArm1'.., 'TgtArm1'..
};
inline constexpr std::array<Item, 3> kItems{Item{4, 0x3d0a511, 0x3cfd1f6, 0x3d714b5},
                                            Item{5, 0x3ce450f, 0x3d579e4, 0x3cfd203},
                                            Item{6, 0x3dcb450, 0x3d4a6dd, 0x3dbec26}};

inline constexpr float kRestFrames = 30.0f;       // the owner's Break this far in: cut before we came
inline constexpr std::uint64_t kWaitMs = 1000;    // else our copy's own cut has this long
inline constexpr std::uint64_t kStaleMs = 2000;   // no walk this long (a load): nothing is asked

struct Off {
    std::uint64_t arm = 0;
    std::uint64_t boss = 0;
    float frame = 0.0f;  // of the owner's Break
};

class Cutter {
public:
    // Present thread, each objects walk: the arm copies whose owner shows them off.
    void Want(std::vector<Off> arms, std::uint64_t main, std::uint64_t now_ms);
    // The svc caller (CoopCallers contract, as CoopObstacleEnd::Ender).
    std::optional<CoopPuppet::Call> Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t now_ms);

private:
    enum class Asked : std::uint8_t { none, block, item, cut };
    std::optional<CoopPuppet::Call> NextArm(CoopPuppet::Guest& guest, std::uint64_t now_ms);
    std::optional<CoopPuppet::Call> AskItem(CoopPuppet::Guest& guest);
    std::optional<CoopPuppet::Call> Cut(CoopPuppet::Guest& guest);
    std::optional<CoopPuppet::Call> Targets(CoopPuppet::Guest& guest);

    std::mutex mutex_;  // everything
    std::vector<Off> arms_;
    std::map<std::uint64_t, std::uint64_t> since_ms_;  // by arm: its Break first wanted
    std::set<std::uint64_t> done_;                     // cut here, or not to be (said once)
    std::uint64_t main_ = 0;
    std::uint64_t wanted_ms_ = 0;
    std::uint64_t block_ = 0;
    Asked asked_ = Asked::none;
    bool failed_ = false;
    Off now_{};              // the arm looked at
    std::uint32_t item_ = 0;  // the holder item asked for it
};

Cutter& TheCutter();

}  // namespace CoopArmCut
