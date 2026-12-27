// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_hv_spirit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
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
    // Another save was loaded meanwhile: never more hearts than its Link can have.
    if (held_life_ && in.life_max && *in.life_max > 0) held_life_ = std::min(*held_life_, *in.life_max);
    if (!in.villain) {
        was_villain_ = false;
        to_nearest_ = asked_auto_ = last_auto_ = false;
        pause_until_ = 0;
        hold_since_.reset();
        hopped_at_.reset();
        if (held_life_ && in.life && *in.life != *held_life_) out.set_life = held_life_;  // (a Hero: his hearts again)
        held_life_.reset();
        at_ = 0;
        return out;
    }
    if (!was_villain_ || in.thrown_out) {
        pick_ = !was_villain_ && !in.thrown_out;
        was_villain_ = true;
        to_nearest_ = true;
        retry_at_ = 0;
    }
    // A fall, a void-out, lava, water: no life is lost, in an enemy or not, and a spirit goes back to a Hero.
    bool hurt = in.void_out && !in.formed;
    if (in.life) {
        if (!held_life_) {
            if (*in.life > 0 && !in.life_owed) held_life_ = in.life;
        } else if (*in.life != *held_life_) {
            out.set_life = held_life_;
            hurt = hurt || (*in.life < *held_life_ && !in.formed);
        }
    }
    if (hurt) {
        to_nearest_ = true;
        pick_ = false;
        retry_at_ = 0;
    }
    // In a boss room before any Hero: out again. (A refused move keeps its wait.)
    if (in.boss_room_alone && !in.formed && !asked_auto_) {
        to_nearest_ = true;
        pick_ = false;
    }
    if (in.moved) {
        if (!*in.moved && asked_auto_) {
            to_nearest_ = true;
            retry_at_ = in.now_ms + kRetryMs;
        }
        asked_auto_ = false;
    }
    if (in.gave_up) {
        pause_until_ = in.now_ms + kGaveUpMs;
        if (std::exchange(last_auto_, false)) to_nearest_ = true;  // (an owed move is still owed)
    }
    // The button. In an enemy: one press leaves it at once; held on, we then hop to the nearest Hero.
    if (pressed && in.formed) {
        if (in.hit_at_ms && in.now_ms - *in.hit_at_ms < kLeaveHitMs) {
            out.wait_ms = std::uint32_t(kLeaveHitMs - (in.now_ms - *in.hit_at_ms));
        } else {
            out.release = true;
            hold_since_ = in.now_ms;
        }
    }
    if (!in.button) {
        hold_since_.reset();
    } else if (hold_since_ && in.now_ms - *hold_since_ >= kHoldMs && !in.formed) {
        hold_since_.reset();
        to_nearest_ = true;
        pick_ = false;
        retry_at_ = 0;
    }
    if (in.formed) {
        to_nearest_ = pick_ = false;  // (taken another enemy, or still leaving this one: nothing owed from before)
        return out;
    }

    const std::uint64_t waited = hopped_at_ ? in.now_ms - *hopped_at_ : in.hop_wait_ms;
    const std::uint32_t paused = in.now_ms >= pause_until_ ? 0 : std::uint32_t(pause_until_ - in.now_ms);
    const std::uint32_t wait_left =
        std::max(paused, waited >= in.hop_wait_ms ? 0 : std::uint32_t(in.hop_wait_ms - waited));
    const std::vector<const CoopDbno::Teammate*> heroes = Reachable(in);

    if (pressed && !out.release) {
        // A spirit's press: the next Hero by player number. The wait after leaving an enemy does not count here.
        if (wait_left > 0) {
            out.wait_ms = wait_left;
            out.refused = HopRefused::wait;
        } else if (in.free && heroes.empty()) {
            out.refused = HopRefused::no_hero;
        } else if (in.free) {
            auto next = std::find_if(heroes.begin(), heroes.end(), [&](const auto* t) { return t->number > at_; });
            at_ = (next == heroes.end() ? heroes.front() : *next)->number;
            out.hop_to = at_;
            hopped_at_ = in.now_ms;
            to_nearest_ = asked_auto_ = last_auto_ = pick_ = false;
            return out;
        }
    }
    if (!to_nearest_ || !in.free || in.now_ms < retry_at_ || paused > 0 || heroes.empty()) {
        return out;
    }
    // Starting beside a Hero. Beside one already: nothing to move. Alone in a boss room, a Hero that near is the other
    // side of the boss door (same scene): move all the same.
    for (const CoopDbno::Teammate* t : heroes) {
        if (!in.boss_room_alone && Beside(in, *t)) {
            at_ = t->number;
            to_nearest_ = pick_ = false;
            return out;
        }
    }
    // A side pick with a Hero in our scene (any Hero, downed or not): the new spirit stays where it is (Q3).
    if (pick_ && in.scene) {
        const CoopDbno::Teammate* near = nullptr;
        float near_d2 = 0.0f;
        for (const CoopDbno::Teammate& t : in.heroes) {
            if (t.number == 0 || !t.scene || !coop::protocol::same_place(*t.scene, *in.scene)) continue;
            const float dx = t.position ? (*t.position)[0] - in.position[0] : 0.0f;
            const float dz = t.position ? (*t.position)[2] - in.position[2] : 0.0f;
            if (near == nullptr || dx * dx + dz * dz < near_d2) {
                near = &t;
                near_d2 = dx * dx + dz * dz;
            }
        }
        if (near != nullptr) {
            at_ = near->number;
            to_nearest_ = pick_ = false;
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
    out.refused = HopRefused::none;  // (moved all the same)
    to_nearest_ = pick_ = false;
    asked_auto_ = last_auto_ = true;
    return out;
}

std::string HopLine(const Output& out) {
    switch (out.refused) {
    case HopRefused::wait:
        return "Hop: wait " + std::to_string((out.wait_ms + 999) / 1000) + " s";
    case HopRefused::no_hero:
        return "Hop: no Hero to go to right now";
    case HopRefused::none:
        break;
    }
    return {};
}

std::string_view YieldName(YieldWhy why) {
    switch (why) {
    case YieldWhy::event_or_menu:
        return "event_or_menu";
    case YieldWhy::act:
        return "act";
    case YieldWhy::arrival:
        return "arrival";
    case YieldWhy::none:
        break;
    }
    return "none";
}

void Yield::StepArrival(const YieldInput& in) {
    if (in.scene.empty()) {
        if (!blank_from_ms_) blank_from_ms_ = in.now_ms;
        return;
    }
    const bool blank = blank_from_ms_ && in.now_ms - *blank_from_ms_ >= kArrivalBlankMs;
    blank_from_ms_.reset();
    if (blank || in.scene != scene_) {
        scene_ = in.scene;
        arrival_ = Arrival::loading;
        ++arrivals_;
    }
    if (in.void_out) arrival_ = Arrival::none;
    switch (arrival_) {
    case Arrival::none:
        break;
    case Arrival::loading:
        if (in.free) {
            arrival_ = Arrival::landed;
            landed_ms_ = in.now_ms;
        }
        break;
    case Arrival::landed:
        if (!in.free) {
            arrival_ = Arrival::event;
        } else if (in.now_ms - landed_ms_ >= kArrivalMs) {
            arrival_ = Arrival::none;  // (no event on this arrival)
        }
        break;
    case Arrival::event:
        if (in.free) arrival_ = Arrival::none;
        break;
    }
}

YieldWhy Yield::Step(const YieldInput& in) {
    StepArrival(in);
    if (!in.spirit) {
        act_ = left_ground_ = climbed_ = false;
        ground_frames_ = 0;
        act_from_ms_ = 0;
        return YieldWhy::none;
    }
    if ((in.a_act || (in.climbing && !in.void_out)) && !act_) {
        act_ = true;
        left_ground_ = climbed_ = false;
        ground_frames_ = 0;
        act_from_ms_ = in.now_ms;
    }
    if (act_) {
        climbed_ = climbed_ || in.climbing;
        if (in.void_out) {
            act_ = false;  // (fell out: flight again, the fall costs nothing as ever)
        } else if (climbed_ && in.in_air) {
            act_ = false;  // (let go: he hovers where he is)
        } else if (!in.movable) {
            left_ground_ = true;
            ground_frames_ = 0;
        } else if (left_ground_) {
            if (++ground_frames_ >= kActGroundFrames) act_ = false;
        } else if (in.now_ms - std::min(in.now_ms, act_from_ms_) >= kActNeverMs) {
            act_ = false;  // (the climb or crawl never started)
        }
    }
    if (!in.free) return YieldWhy::event_or_menu;
    if (act_) return YieldWhy::act;
    return arrival_ != Arrival::none ? YieldWhy::arrival : YieldWhy::none;
}

CoopLiftPlayer::HeldAsk ClimbAsk(bool refuses, std::int32_t asked, std::int32_t main_now) {
    if (!refuses || CoopEnemyForms::LinkStateOf(asked) != CoopEnemyForms::LinkAt::climb) {
        return CoopLiftPlayer::HeldAsk::pass;
    }
    return CoopLiftPlayer::HeldVerb(asked, main_now);
}

std::string SideLine(bool villain, const std::optional<SideMove>& moved, std::size_t count_before,
                     std::size_t count_after, std::size_t enemies_before, std::size_t enemies_after) {
    std::string line = std::string("hv side: now ") + (villain ? "villain" : "hero") + "; moved ";
    if (moved) {
        char d[32];
        std::snprintf(d, sizeof d, "%.1f", moved->distance_m);
        line += "beside player " + std::to_string(moved->player) + ", " + d + " m, same scene " +
                (moved->same_scene ? "y" : "n");
    } else {
        line += "no";
    }
    line += "; difficulty count " + std::to_string(count_before) + " -> " + std::to_string(count_after) +
            "; enemies live " + std::to_string(enemies_before) + " / " + std::to_string(enemies_after);
    return line;
}

CoopDbno::Vec3 Velocity(float stick_x, float stick_y, float forward_x, float forward_z, bool up, bool down) {
    const float push = std::sqrt(stick_x * stick_x + stick_y * stick_y);
    CoopDbno::Vec3 v{};
    if (push >= kStickDead) {
        const float scale = kFlyMps / std::max(push, 1.0f);
        // (right of the camera: forward turned a quarter, Y up)
        v[0] = (forward_x * stick_y - forward_z * stick_x) * scale;
        v[2] = (forward_z * stick_y + forward_x * stick_x) * scale;
    }
    v[1] = (up ? kRiseMps : 0.0f) - (down ? kRiseMps : 0.0f);
    return v;
}

std::optional<CoopDbno::Vec3> PassDoor(const Door& door, const CoopDbno::Vec3& at, const CoopDbno::Vec3& asked,
                                       bool hero_in_boss_room) {
    const float dx = at[0] - door.foot[0];
    const float dy = at[1] - door.foot[1];
    const float dz = at[2] - door.foot[2];
    const float depth = dx * door.face_x + dz * door.face_z;
    const float side = dz * door.face_x - dx * door.face_z;
    const float into = asked[0] * door.face_x + asked[2] * door.face_z;
    if (std::abs(depth) > kDoorReachM || std::abs(side) > kDoorHalfM || dy < -1.0f || dy > kDoorHighM) {
        return std::nullopt;
    }
    // Flying at the doorway, not along it or away.
    if (std::abs(into) < 0.5f || depth * into > 0.0f) {
        return std::nullopt;
    }
    if (door.boss && !hero_in_boss_room) {
        return std::nullopt;
    }
    const float out = into > 0.0f ? kDoorOutM : -kDoorOutM;
    return CoopDbno::Vec3{door.foot[0] - side * door.face_z + out * door.face_x, at[1],
                          door.foot[2] + side * door.face_x + out * door.face_z};
}

std::optional<float> Rise::Step(float y, float speed, std::uint64_t now_ms) {
    if (speed == 0.0f) {
        last_ms_.reset();
        return std::nullopt;
    }
    const std::uint64_t last = last_ms_.value_or(now_ms);
    last_ms_ = now_ms;
    const std::uint64_t dt = now_ms > last ? std::min(now_ms - last, kRiseStepMaxMs) : 0;
    if (dt == 0) return std::nullopt;  // (the first frame of a press)
    return y + speed * static_cast<float>(dt) / 1000.0f;
}

RiseRay RayOf(float y, float to) {
    return {y + kRayMiddleM, to > y ? to + kRayHeadM + kRayGapM : to - kRayGapM};
}

std::optional<float> RiseTo(float y, float to, bool hit, float fraction) {
    if (!hit) return to;
    if (!(fraction >= 0.0f && fraction <= 1.0f)) return std::nullopt;  // (not an answer: stay)
    const RiseRay ray = RayOf(y, to);
    const float at = ray.from + (ray.to - ray.from) * fraction;
    const float end = to > y ? std::min(to, at - kRayHeadM - kRayGapM) : std::max(to, at + kRayGapM);
    if (to > y ? end <= y : end >= y) return std::nullopt;
    return end;
}

std::optional<Slide> SlideOf(float y, float to, float fraction, const CoopDbno::Vec3& normal) {
    if (!(fraction >= 0.0f && fraction <= 1.0f)) return std::nullopt;
    const float flat = std::sqrt(normal[0] * normal[0] + normal[2] * normal[2]);
    const float length = std::sqrt(flat * flat + normal[1] * normal[1]);
    if (!(length > 0.9f && length < 1.1f) || std::abs(normal[1]) > kSteepNormalY) return std::nullopt;
    const RiseRay ray = RayOf(y, to);
    const float at = ray.from + (ray.to - ray.from) * fraction;
    const float end = to > y ? at - kRayHeadM - kRayGapM : at + kRayGapM;
    const float need = std::abs(to + (to - y) - end);  // (height the next step must have free)
    const float far = std::clamp(need * std::abs(normal[1]) / flat, kSlideMinM, kSlideMaxM);
    return Slide{normal[0] / flat * far, normal[2] / flat * far};
}

Slide SlideReach(const Slide& s) {
    const float far = std::sqrt(s.x * s.x + s.z * s.z);
    const float k = far > 0.0f ? (far + kSlideBodyM) / far : 0.0f;
    return {s.x * k, s.z * k};
}

std::optional<Slide> SlideAlong(const Slide& s, const CoopDbno::Vec3& normal) {
    const float flat = std::sqrt(normal[0] * normal[0] + normal[2] * normal[2]);
    if (!(flat > 0.1f)) return std::nullopt;
    const float nx = normal[0] / flat, nz = normal[2] / flat;
    const float into = s.x * nx + s.z * nz;
    if (into >= 0.0f) return std::nullopt;  // (hit from behind: no way we know)
    const Slide along{s.x - into * nx, s.z - into * nz};
    if (std::sqrt(along.x * along.x + along.z * along.z) < 0.002f) return std::nullopt;
    return along;
}

float WalkReach::Step(std::uint64_t now_ms) {
    const std::uint64_t last = last_ms_.value_or(now_ms);
    const std::uint64_t length = now_ms > last ? now_ms - last : 0;
    const std::uint64_t walked = std::min(length + before_ms_, kWalkHitchMaxMs);
    last_ms_ = now_ms;
    before_ms_ = std::min(length, kWalkHitchMaxMs);
    return std::max(kWalkJumpM, kFlyMps * static_cast<float>(walked) / 1000.0f + kSlideBodyM);
}

std::optional<WalkRay> WalkRayOf(const HeightAsk& ask) {
    CoopDbno::Vec3 from = ask.free.value_or(ask.at);
    const float dx = ask.at[0] - from[0], dz = ask.at[2] - from[2];
    if (dx * dx + dz * dz > ask.reach * ask.reach || std::abs(ask.at[1] - from[1]) > kWalkJumpM) from = ask.at;
    WalkRay ray{from, ask.at};
    ray.from[1] += kRayMiddleM;
    ray.to[1] += kRayMiddleM;
    const float push = std::sqrt(ask.stick_x * ask.stick_x + ask.stick_z * ask.stick_z);
    if (push > 0.01f) {
        ray.to[0] += ask.stick_x / push * kSlideBodyM;
        ray.to[2] += ask.stick_z / push * kSlideBodyM;
    }
    const float x = ray.to[0] - ray.from[0], z = ray.to[2] - ray.from[2];
    if (x * x + z * z < 1e-6f) return std::nullopt;
    return ray;
}

Wall WallOf(const WalkRay& ray, const RayHit& hit) {
    Wall wall;
    const float f = std::clamp(hit.fraction, 0.0f, 1.0f);  // (-1, no answer: at the free place)
    for (std::size_t i = 0; i < 3; ++i) wall.at[i] = ray.from[i] + (ray.to[i] - ray.from[i]) * f;
    wall.normal = hit.normal;
    const float flat = std::sqrt(hit.normal[0] * hit.normal[0] + hit.normal[2] * hit.normal[2]);
    if (flat > 0.1f) {
        // (the game's rays hit a wall from behind too: out is where he came from)
        const float into = hit.normal[0] * (ray.to[0] - ray.from[0]) + hit.normal[2] * (ray.to[2] - ray.from[2]);
        const float k = (into > 0.0f ? -1.0f : 1.0f) / flat;
        wall.out_x = hit.normal[0] * k;
        wall.out_z = hit.normal[2] * k;
    }
    return wall;
}

CoopDbno::Vec3 HeldOff(const Wall& wall, const CoopDbno::Vec3& at) {
    const float off = (at[0] - wall.at[0]) * wall.out_x + (at[2] - wall.at[2]) * wall.out_z;
    const float push = std::max(0.0f, kSlideBodyM - off);
    return {at[0] + wall.out_x * push, at[1], at[2] + wall.out_z * push};
}

CoopDbno::Vec3 AlongWall(const Wall& wall, const CoopDbno::Vec3& speed) {
    const float into = std::min(0.0f, speed[0] * wall.out_x + speed[2] * wall.out_z);
    return {speed[0] - into * wall.out_x, speed[1], speed[2] - into * wall.out_z};
}

bool AReachesGame(std::uint32_t do_action) {
    namespace action = CoopEnemyForms::action;
    return do_action == action::kCrawl || do_action == action::kClimb;
}

std::optional<std::uint64_t> Stuck::Step(std::uint64_t now_ms, const CoopDbno::Vec3& at, const CoopDbno::Vec3& asked) {
    const float speed = std::sqrt(asked[0] * asked[0] + asked[1] * asked[1] + asked[2] * asked[2]);
    if (speed < 0.01f) {
        Reset();
        return std::nullopt;
    }
    const CoopDbno::Vec3 way{asked[0] / speed, asked[1] / speed, asked[2] / speed};
    if (!from_ || way[0] * way_[0] + way[1] * way_[1] + way[2] * way_[2] < kStuckTurn) {
        if (from_) said_ = false;  // (another way: a new question)
        from_ = at;
        way_ = way;
        speed_ = speed;
        since_ms_ = now_ms;
        return std::nullopt;
    }
    const std::uint64_t held = now_ms - std::min(now_ms, since_ms_);
    if (held < kStuckMs) return std::nullopt;
    const float made = (at[0] - (*from_)[0]) * way_[0] + (at[1] - (*from_)[1]) * way_[1] + (at[2] - (*from_)[2]) * way_[2];
    const bool stuck = made < kStuckShare * speed_ * static_cast<float>(held) / 1000.0f;
    from_ = at;
    speed_ = speed;
    since_ms_ = now_ms;
    if (!stuck) {
        said_ = false;
        return std::nullopt;
    }
    if (said_) return std::nullopt;
    said_ = true;
    return held;
}

}  // namespace CoopHvSpirit
