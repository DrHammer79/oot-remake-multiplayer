// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains (docs/heroes-villains.md): the pure rules, no game. A Villain's spirit takes an enemy by running
// into it (touch to possess, human answer 1): its place within the enemy's touch reach (flat distance at most the
// kind's museum radius CoopEnemyForms::Kind::camera_radius_m + kTouchExtraM, height within kTouchHeightM) for
// kTouchHoldMs in a row. A possession ends when the form goes over kLeashM from where the enemy was taken (the
// enemy never leaves its room, "Dungeons and room waits"). The taken enemy waits hidden in the game's own
// "hidden during an event" brain verb, EventAIAndHidden (the BrainVerb enum, coop_enemy_forms.h kFightBrainVerb's
// list: 62).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace CoopHeroesVillains {

using Place = std::array<float, 3>;  // x, y (up), z: the actor's +0x31c place

inline constexpr float kTouchExtraM = 0.5f;
inline constexpr float kTouchHeightM = 2.0f;
inline constexpr std::uint64_t kTouchHoldMs = 200;
inline constexpr float kLeashM = 20.0f;
inline constexpr std::int32_t kHiddenBrainVerb = 62;  // EventAIAndHidden

constexpr bool Finite(const Place& p) {
    return p[0] == p[0] && p[1] == p[1] && p[2] == p[2] && p[0] - p[0] == 0.0f && p[1] - p[1] == 0.0f &&
           p[2] - p[2] == 0.0f;
}

// `link` is within the touch reach of an enemy at `enemy` whose museum radius is `radius_m` (0 or less: the reach
// is kTouchExtraM alone).
inline bool Touching(const Place& link, const Place& enemy, float radius_m) {
    if (!Finite(link) || !Finite(enemy)) {
        return false;
    }
    const float reach = (radius_m > 0.0f ? radius_m : 0.0f) + kTouchExtraM;
    const float dx = link[0] - enemy[0];
    const float dz = link[2] - enemy[2];
    return std::fabs(link[1] - enemy[1]) <= kTouchHeightM && dx * dx + dz * dz <= reach * reach;
}

// The form is over the leash from the take place (3D distance; a place not finite: over, so it is released).
inline bool OverLeash(const Place& taken_at, const Place& now) {
    if (!Finite(taken_at) || !Finite(now)) {
        return true;
    }
    float d2 = 0.0f;
    for (std::size_t i = 0; i < 3; ++i) {
        const float d = now[i] - taken_at[i];
        d2 += d * d;
    }
    return d2 > kLeashM * kLeashM;
}

// The touch hold: the same enemy (its key: the actor, or the object id's hash) touched every step for kTouchHoldMs.
// Step answers the key once when the hold is done; a step touching another enemy or none starts again. After a take
// the same key never fires again until a step without it.
class TouchHold {
public:
    std::optional<std::uint64_t> Step(std::optional<std::uint64_t> touching, std::uint64_t now_ms) {
        if (!touching || *touching == 0) {
            key_ = 0;
            fired_ = false;
            return std::nullopt;
        }
        if (*touching != key_) {
            key_ = *touching;
            since_ms_ = now_ms;
            fired_ = false;
        }
        if (!fired_ && now_ms - since_ms_ >= kTouchHoldMs) {
            fired_ = true;
            return key_;
        }
        return std::nullopt;
    }
    void Reset() {
        key_ = 0;
        fired_ = false;
    }

private:
    std::uint64_t key_ = 0;
    std::uint64_t since_ms_ = 0;
    bool fired_ = false;
};

}  // namespace CoopHeroesVillains
