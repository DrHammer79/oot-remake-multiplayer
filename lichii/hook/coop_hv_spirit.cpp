// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_hv_spirit.h"

#include <algorithm>
#include <vector>

#include "coop_enemy_forms.h"
#include "coop_teleport.h"
#include "coop/protocol/scene_place.hpp"

namespace CoopHvSpirit {
namespace {

// A Hero a spirit can be moved to: up, in the game, and not in a scene of the other age (/teleport refuses that).
std::vector<const CoopDbno::Teammate*> Reachable(const Input& in) {
    std::vector<const CoopDbno::Teammate*> out;
    for (const CoopDbno::Teammate& t : in.heroes) {
        if (t.number == 0 || t.state != CoopDbno::State::up || !t.in_game) {
            continue;
        }
        const auto theirs = t.scene ? CoopTeleport::AgeOfScene(*t.scene) : std::nullopt;
        if (theirs && in.age && *theirs != *in.age) {
            continue;
        }
        out.push_back(&t);
    }
    std::sort(out.begin(), out.end(), [](const auto* a, const auto* b) { return a->number < b->number; });
    return out;
}

bool Beside(const Input& in, const CoopDbno::Teammate& t) {
    if (!t.scene || !in.scene || !coop::protocol::same_place(*t.scene, *in.scene) || !t.position) {
        return false;
    }
    const float dx = (*t.position)[0] - in.position[0];
    const float dy = (*t.position)[1] - in.position[1];
    const float dz = (*t.position)[2] - in.position[2];
    return dx * dx + dy * dy + dz * dz <= kBesideM * kBesideM;
}

}  // namespace

Output Spirit::Step(const Input& in) {
    Output out;
    const bool pressed = in.button && !was_button_;
    was_button_ = in.button;
    if (!in.villain) {
        was_villain_ = false;
        to_nearest_ = asked_auto_ = false;
        hold_since_.reset();
        hopped_at_.reset();
        held_life_.reset();
        at_ = 0;
        return out;
    }
    if (!was_villain_ || in.thrown_out) {
        was_villain_ = true;
        to_nearest_ = true;
        retry_at_ = 0;
    }
    // A fall, a void-out, lava, water: a spirit loses no life and goes back to a Hero.
    bool hurt = in.void_out && !in.formed;
    if (in.formed) {
        held_life_.reset();  // (in the enemy, our Link's life is the form's rules')
    } else if (in.life) {
        if (held_life_ && *in.life < *held_life_) {
            out.set_life = held_life_;
            hurt = true;
        } else {
            held_life_ = in.life;
        }
    }
    if (hurt) {
        to_nearest_ = true;
        retry_at_ = 0;
    }
    if (in.moved) {
        if (!*in.moved && asked_auto_) {
            to_nearest_ = true;
            retry_at_ = in.now_ms + kRetryMs;
        }
        asked_auto_ = false;
    }
    // The button. In an enemy: one press leaves it at once; held on, we then hop to the nearest Hero.
    if (pressed && in.formed) {
        out.release = true;
        hold_since_ = in.now_ms;
    }
    if (!in.button) {
        hold_since_.reset();
    } else if (hold_since_ && in.now_ms - *hold_since_ >= kHoldMs && !in.formed) {
        hold_since_.reset();
        to_nearest_ = true;
        retry_at_ = 0;
    }
    if (in.formed) {
        to_nearest_ = false;  // (taken another enemy, or still leaving this one: nothing owed from before)
        return out;
    }

    const std::uint64_t waited = hopped_at_ ? in.now_ms - *hopped_at_ : in.hop_wait_ms;
    const std::uint32_t wait_left =
        waited >= in.hop_wait_ms ? 0 : std::uint32_t(in.hop_wait_ms - waited);
    const std::vector<const CoopDbno::Teammate*> heroes = Reachable(in);

    if (pressed && !out.release) {
        // A spirit's press: the next Hero by player number. The wait after leaving an enemy does not count here.
        if (wait_left > 0) {
            out.wait_ms = wait_left;
        } else if (in.free && !heroes.empty()) {
            auto next = std::find_if(heroes.begin(), heroes.end(), [&](const auto* t) { return t->number > at_; });
            at_ = (next == heroes.end() ? heroes.front() : *next)->number;
            out.hop_to = at_;
            hopped_at_ = in.now_ms;
            to_nearest_ = asked_auto_ = false;
            return out;
        }
    }
    if (!to_nearest_ || !in.free || in.now_ms < retry_at_ || heroes.empty()) {
        return out;
    }
    // Starting beside a Hero. Beside one already: nothing to move.
    for (const CoopDbno::Teammate* t : heroes) {
        if (Beside(in, *t)) {
            at_ = t->number;
            to_nearest_ = false;
            return out;
        }
    }
    const CoopDbno::Teammate* best = nullptr;
    float best_d2 = 0.0f;
    for (const CoopDbno::Teammate* t : heroes) {
        if (!t->scene || !in.scene || !coop::protocol::same_place(*t->scene, *in.scene) || !t->position) {
            continue;
        }
        const float dx = (*t->position)[0] - in.position[0];
        const float dz = (*t->position)[2] - in.position[2];
        if (best == nullptr || dx * dx + dz * dz < best_d2) {
            best = t;
            best_d2 = dx * dx + dz * dz;
        }
    }
    at_ = (best != nullptr ? best : heroes.front())->number;
    out.hop_to = at_;
    to_nearest_ = false;
    asked_auto_ = true;
    return out;
}

bool AReachesGame(std::uint32_t do_action, bool locked, bool boss_door) {
    namespace action = CoopEnemyForms::action;
    switch (do_action) {
    case action::kOpenDoor:
    case action::kOpenShutter:
        return !locked && !boss_door;
    case action::kCrawl:
    case action::kClimb:
        return true;
    default:
        return false;
    }
}

}  // namespace CoopHvSpirit
