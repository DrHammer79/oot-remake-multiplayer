// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_wolfos_pack.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace CoopWolfosPack {
namespace {

constexpr std::size_t kGroundPoints = 160;
constexpr float kGroundStepM = 0.7f;

float Flat(const Point& a, const Point& b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

}  // namespace

bool Is(std::string_view name) { return name == "Enemy_Wolfos" || name == "Enemy_Wolfos_White"; }

bool Replaces(std::int32_t verb) {
    // Walk, Run, BackStep, BackFlip, Jump, Turn, Search, Wait, Provoke, BasicAttack and the moves round its target, as
    // its LandBattle asks them (coop_enemy_forms_kinds.h).
    constexpr std::array<std::int32_t, 13> own{1, 4, 9, 10, 13, 22, 31, 40, 80, 112, 174, 188, 202};
    return std::find(own.begin(), own.end(), verb) != own.end();
}

std::string_view SaidName(Said s) {
    switch (s) {
    case Said::none: break;
    case Said::howl: return "one howls";
    case Said::flank: return "another jumps behind the player";
    case Said::hit: return "the howler was hit: no flank";
    case Said::no_howl: return "no howl came";
    case Said::no_flank: return "none can jump there";
    case Said::over: return "called off";
    }
    return "";
}

void Pack::End(Said why, std::uint64_t now_ms) {
    if (why != Said::none) said_.push_back(why);
    phase_ = Phase::idle;
    next_ms_ = now_ms + kGapMs;
    howler_ = jumper_ = howl_ms_ = 0;
    landing_.reset();
    asked_ = howled_ = jumped_ = jumping_ = false;
}

void Pack::Stood(std::uint64_t who, const Point& at, std::uint64_t now_ms) {
    const auto [f, fresh] = feet_.try_emplace(who, Feet{at, now_ms, now_ms});
    if (fresh || now_ms <= f->second.ms) return;
    const float climb = std::fabs(at[1] - f->second.at[1]) / (static_cast<float>(now_ms - f->second.ms) / 1000.0f);
    f->second.at = at;
    f->second.ms = now_ms;
    if (climb > kMaxClimbMps) f->second.since_ms = now_ms;  // a jump, a fall
    if (now_ms - f->second.since_ms < kSteadyMs) return;
    for (const Point& p : ground_) {
        if (Flat(p, at) < kGroundStepM && std::fabs(p[1] - at[1]) < kStepM) return;
    }
    ground_.push_back(at);
    if (ground_.size() > kGroundPoints) ground_.pop_front();
}

std::optional<Point> Pack::Landing(const Point& howler, const Point& player) const {
    const float away = Flat(howler, player);
    if (away < 0.1f) return std::nullopt;
    const Point want{player[0] + (player[0] - howler[0]) / away * kBehindM, player[1],
                     player[2] + (player[2] - howler[2]) / away * kBehindM};
    std::optional<Point> best;
    float best_m = kGroundM;
    for (const Point& p : ground_) {
        const float m = Flat(p, want);
        if (m <= best_m && std::fabs(p[1] - player[1]) <= kStepM) {
            best = p;
            best_m = m;
        }
    }
    return best;
}

void Pack::Walk(bool on, const std::vector<Wolf>& wolves, const std::optional<Point>& player, std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (wolves.empty()) {
        if (phase_ != Phase::idle) End(Said::over, now_ms);
        wolves_.clear();
        feet_.clear();
        ground_.clear();
        next_ms_ = 0;
        any_.store(false, std::memory_order_release);
        return;
    }
    if (next_ms_ == 0) next_ms_ = now_ms + kFirstMs;
    if (phase_ != Phase::idle && !jumped_) {
        const auto h = std::find_if(wolves.begin(), wolves.end(), [this](const Wolf& w) { return w.id == howler_; });
        if (h == wolves.end() || h->life < howler_life_) {
            End(h == wolves.end() ? Said::over : Said::hit, now_ms);  // (gone: another game's now, or far off)
        }
    }
    wolves_ = wolves;
    std::erase_if(wolves_, [](const Wolf& w) { return w.life <= 0; });
    std::erase_if(feet_, [this](const auto& f) {
        return f.first != 0 &&
               std::none_of(wolves_.begin(), wolves_.end(), [&f](const Wolf& w) { return w.id == f.first; });
    });
    for (const Wolf& w : wolves_) Stood(w.id, w.at, now_ms);
    const auto find = [this](std::uint64_t id) -> const Wolf* {
        const auto w = std::find_if(wolves_.begin(), wolves_.end(), [id](const Wolf& x) { return x.id == id; });
        return w == wolves_.end() ? nullptr : &*w;
    };
    if (!player) feet_.erase(0);  // (his steady time starts again)
    if (!on || !player || wolves_.size() < 2) {
        if (phase_ != Phase::idle) End(Said::over, now_ms);
        any_.store(false, std::memory_order_release);
        return;
    }
    player_ = *player;
    Stood(0, player_, now_ms);
    if (phase_ == Phase::idle) {
        if (now_ms >= next_ms_) {
            const Wolf* pick = nullptr;
            for (const Wolf& w : wolves_) {
                const float m = Flat(w.at, player_);
                if (w.attacking || m > kReachM || m < kJumpLeastM) continue;
                if (pick == nullptr || m > Flat(pick->at, player_)) pick = &w;  // (the one that is not at him)
            }
            if (pick != nullptr) {
                phase_ = Phase::howl;
                since_ms_ = now_ms;
                howler_ = pick->id;
                howler_life_ = pick->life;
            }
        }
    } else if (phase_ == Phase::howl) {
        const Wolf* h = find(howler_);
        if (howl_ms_ == 0) {
            if (h->howling && asked_) {
                howl_ms_ = now_ms;
                said_.push_back(Said::howl);
            } else if (now_ms - since_ms_ > kHowlWaitMs) {
                End(Said::no_howl, now_ms);
            }
        } else if (now_ms - howl_ms_ >= kTellMs) {
            landing_ = Landing(h->at, player_);
            const Wolf* pick = nullptr;
            if (landing_) {
                for (const Wolf& w : wolves_) {
                    const float m = Flat(w.at, *landing_);
                    if (w.id == howler_ || w.attacking || m < kJumpLeastM || m > kJumpMostM ||
                        std::fabs(w.at[1] - player_[1]) > kStepM) {
                        continue;
                    }
                    if (pick == nullptr || m < Flat(pick->at, *landing_)) pick = &w;
                }
            }
            if (pick != nullptr) {
                jumper_ = pick->id;
                phase_ = Phase::flank;
                since_ms_ = now_ms;
            } else if (now_ms - howl_ms_ > kTellMs + kFindMs) {
                End(Said::no_flank, now_ms);
            }
        }
    } else if (find(jumper_) == nullptr || now_ms - since_ms_ > kJumpMs) {
        End(jumping_ ? Said::none : Said::no_flank, now_ms);
    }
    any_.store(phase_ != Phase::idle, std::memory_order_release);
}

Pack::Answer Pack::On(std::uint64_t bsa, std::int32_t verb, bool reaction, std::int32_t running, bool finished,
                      std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (phase_ == Phase::idle || bsa == 0) return {};
    const auto w = std::find_if(wolves_.begin(), wolves_.end(), [bsa](const Wolf& x) { return x.bsa == bsa; });
    if (w == wolves_.end()) return {};
    if (w->id == howler_ && !(phase_ == Phase::flank && jumped_)) {
        if (reaction || !Replaces(verb)) {
            End(reaction ? Said::hit : Said::over, now_ms);
            return {};
        }
        if (howl_ms_ != 0 && (now_ms - howl_ms_ > kHowlMs || (finished && running == verb::kProvoke))) howled_ = true;
        if (howled_) return {};
        const bool start = !std::exchange(asked_, true);
        return {true, start, verb::kProvoke, player_};
    }
    if (phase_ == Phase::flank && w->id == jumper_) {
        if (jumped_ && running == verb::kJump && !std::exchange(jumping_, true)) said_.push_back(Said::flank);
        if (reaction || !Replaces(verb)) {
            End(jumping_ ? Said::none : Said::no_flank, now_ms);
            return {};
        }
        if (!jumped_) {
            jumped_ = true;
            return {true, true, verb::kJump, *landing_};
        }
        if (running != verb::kJump || finished) {
            End(jumping_ ? Said::none : Said::no_flank, now_ms);  // landed, or the game did not take it
            return {};
        }
        return {true, false, verb::kJump, *landing_};
    }
    return {};
}

Said Pack::Take() {
    std::lock_guard lock(mutex_);
    if (said_.empty()) return Said::none;
    const Said s = said_.front();
    said_.pop_front();
    return s;
}

std::uint64_t Pack::Howler() const {
    std::lock_guard lock(mutex_);
    return howler_;
}

std::uint64_t Pack::Jumper() const {
    std::lock_guard lock(mutex_);
    return jumper_;
}

void Pack::Reset() { Walk(false, {}, std::nullopt, 0); }

Pack& ThePack() {
    static Pack pack;
    return pack;
}

}  // namespace CoopWolfosPack
