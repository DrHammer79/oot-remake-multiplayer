// SPDX-License-Identifier: GPL-3.0-or-later
// fix-ganon-tail-arm-phase-0153: the arms and the third eye of Ganon's second half are broken for everyone.
//
// Each has a life of its own on his blackboard, and the game takes a hit off it only as that hit is made (his damage
// calculator's extension, main+0x2f79350, once per hit, before the hit is added up in his Life). Another player's hit
// replayed in his owner's game is written into the Life already added up, so the extension never sees it: every game
// counted only its own player's hits, and one player's broken arm stayed whole in all other games, his owner's too.
//
// So a copy whose arm or eye broke says so to its owner: a DAMAGE of 0 (as a stun's) whose hit record names that one
// part (Claim). The owner's game breaks it on its own blackboard and plays the hit; the owner's values then bring it to
// every copy (coop_brain_state.h, kOneWayRows). Pure: tested in tests/lichii/brain_state_test.cpp, objects_test.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "coop_hit_replay.h"

namespace CoopGanonParts {

inline constexpr std::string_view kBody = "Enemy_DungeonBoss_Ganon_SecondHalfBattle";

// A part, by its bit in a hit's body-part word (CoopHitReplay::kRecPart, low half).
inline constexpr std::uint32_t kLeftHand = 1u << 0;
inline constexpr std::uint32_t kRightHand = 1u << 1;
inline constexpr std::uint32_t kThirdEye = 1u << 5;
inline constexpr std::array kParts{kLeftHand, kRightHand, kThirdEye};

// The place of a part in kParts.
constexpr std::size_t IndexOf(std::uint32_t part) { return part == kLeftHand ? 0 : part == kRightHand ? 1 : 2; }
// How often a part was made whole again, out of the one word for all three.
constexpr std::uint32_t HealedOf(std::uint32_t word, std::uint32_t part) { return word >> (8 * IndexOf(part)) & 0xffu; }
constexpr std::uint32_t HealedOnce(std::uint32_t word, std::uint32_t part) {
    return HealedOf(word, part) == 0xffu ? word : word + (1u << (8 * IndexOf(part)));
}
constexpr std::string_view LifeKeyOf(std::uint32_t part) {
    return part == kLeftHand    ? "DungeonBossGanon_LeftHandWeakPointLife"
           : part == kRightHand ? "DungeonBossGanon_RightHandWeakPointLife"
           : part == kThirdEye  ? "DungeonBossGanon_ThirdEyeWeakPointLife"
                                : "";
}

constexpr std::string_view NameOf(std::uint32_t part) {
    return part == kLeftHand ? "left arm" : part == kRightHand ? "right arm" : part == kThirdEye ? "third eye" : "?";
}

// What the extension writes into a hit that breaks a part: this bit of the hit's attributes, this damage intensity.
inline constexpr std::uint32_t kBreakBit = 0x200;
inline constexpr std::uint32_t kBreakIntensity = 4;

// The hit record that says "this part broke in my game": the stand-in sword hit, at that part, as its breaking hit.
constexpr CoopHitReplay::Record Claim(std::uint32_t part) {
    CoopHitReplay::Record rec = CoopHitReplay::kHitTemplate;
    rec[CoopHitReplay::kRecKind] |= kBreakBit;
    rec[CoopHitReplay::kRecPart] = (rec[CoopHitReplay::kRecPart] & 0xffff0000u) | part;
    rec[CoopHitReplay::kRecStrength] = (rec[CoopHitReplay::kRecStrength] & ~0xff00u) | kBreakIntensity << 8;
    return rec;
}

// The part such a record names; 0: any other hit (a real hit never equals the stand-in: its places are its own).
constexpr std::uint32_t ClaimOf(std::string_view actor, const CoopHitReplay::Record& rec) {
    if (actor != kBody) return 0;
    for (const std::uint32_t part : kParts) {
        if (rec == Claim(part)) return part;
    }
    return 0;
}

// The sequence (CurrentSequenceType) each part can be broken in: the arms in the first, the eye in his last phase.
inline constexpr std::int32_t kArmSequence = 0;
inline constexpr std::int32_t kEyeSequence = 4;
constexpr std::int32_t SequenceOf(std::uint32_t part) { return part == kThirdEye ? kEyeSequence : kArmSequence; }

// Log only: how long the first half's Ganon of ours has made no attack ("he just stood there", tail phase). The cause is
// not known; the line this times says what he was doing and at whom.
class IdleWatch {
public:
    static constexpr std::uint64_t kSayMs = 10'000;
    // One walk. A time: say it now (every kSayMs while it goes on).
    std::optional<std::uint64_t> Walk(bool fighting, bool attacking, std::uint64_t now_ms) {
        if (!fighting || attacking || !since_) {
            since_ = fighting ? std::optional<std::uint64_t>(now_ms) : std::nullopt;
            said_ = now_ms;
            return std::nullopt;
        }
        if (now_ms < said_ + kSayMs) return std::nullopt;
        said_ = now_ms;
        return now_ms - *since_;
    }

private:
    std::optional<std::uint64_t> since_;
    std::uint64_t said_ = 0;
};

}  // namespace CoopGanonParts
