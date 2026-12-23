// SPDX-License-Identifier: GPL-3.0-or-later
//
// How many of the game's physics joints an enemy takes, and how many co-op's own enemies may take together
// (design-joint-budget-0153). The game's physics world has a fixed table of 3584 constraint slots, made once with the
// world (hookshot/src/coop_joint_log.h reads its fill); each ragdoll joint takes two. The enemies co-op adds (Difficulty's
// extras, the Trial's waves) are planned so that they and the enemies the game places stay within kJointBudget; what is
// left up to the limit is for players, forms, horses and everything else the game makes.
// The costs and the 2500 are OOTRR's (GPL-3.0-or-later, THIRD_PARTY_NOTICES.md; its joint_budget.rs keeps every seed's
// enemies under the same number). Pure, the same in every game.
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string_view>

namespace CoopJoints {

inline constexpr unsigned kJointHardLimit = 3584;  // the game's own table (main 1.1.1)
inline constexpr unsigned kJointBudget = 2500;     // placed enemies and co-op's own together: the one number to tune
inline constexpr float kJointReachM = 130.0f;      // OOTRR's JOINT_RADIUS: enemies farther off are not in the world at once

// A session with a randomizer seed (owner 2026-12-22): the seed fills its own kJointBudget and which enemy stands where is
// not in our table, so co-op's extras take what is left of the hard limit less a reserve for players, forms and the rest,
// each priced as the heaviest kind (Dead Hand): 4 copies an area.
inline constexpr unsigned kSeedReserve = 600;
inline constexpr unsigned kHeaviestKind = 117;
inline constexpr unsigned kSeedCopies = (kJointHardLimit - kJointBudget - kSeedReserve) / kHeaviestKind;
static_assert(kSeedCopies == 4);

struct JointRow {
    std::string_view actor;
    std::uint16_t cost = 0;
};
#include "coop_joint_costs.inc"

// The row of an actor name; nothing for one the table lacks (tests/lichii/difficulty_test.cpp fails for a kind of ours).
inline std::optional<unsigned> FindJointCost(std::string_view actor) {
    const auto it = std::lower_bound(std::begin(kJointRows), std::end(kJointRows), actor,
                                     [](const JointRow& r, std::string_view n) { return r.actor < n; });
    if (it == std::end(kJointRows) || it->actor != actor) {
        return std::nullopt;
    }
    return it->cost;
}
// The joints one of it takes (0: none, or not an enemy of the table).
inline unsigned JointCost(std::string_view actor) { return FindJointCost(actor).value_or(0u); }

}  // namespace CoopJoints
