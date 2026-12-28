// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_rings.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace CoopBossRings {

namespace proto = coop::protocol;

namespace {

bool OneOf(std::string_view name, std::span<const std::string_view> names) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

// The names are the bosses' own (their AS files), the LOD ending off.
constexpr std::string_view kSisterCalm[] = {"Wait", "Fly", "Fly_Start", "Fly_OneTime", "Move_St", "Move_Ed", "Move_Long",
                                            "Move_Lp", "Move_Lp_L", "Move_Lp_R", "Move_Lp_long", "Move_Lp_L_long",
                                            "Move_Lp_R_long"};
constexpr std::string_view kTwinrovaCalm[] = {"Wait", "Wait_02", "Wait_03", "Fly", "Fly_St", "Fly_Start", "Fly_Ed",
                                              "Fly_End", "Fly_L_St", "Fly_L_Lp", "Fly_L_Ed", "Fly_R_St", "Fly_R_Lp",
                                              "Fly_R_Ed"};
// (Fly_WaitAppear_* is not here: the way up, an attack comes.)
constexpr std::string_view kVolvagiaCalm[] = {"InGroundWait", "Fly", "Fly_Wait", "Fly_Wait_End", "Fly_Wait_L",
                                              "Fly_Wait_R", "Fly_Wait_Small", "Fly_Wait_Small_L", "Fly_Wait_Small_R"};
// Moves of theirs that are neither quiet nor an opening, besides every name with "Attack" in it.
constexpr std::string_view kDodongoBusy[] = {"Rolling", "Turn", "Stop"};
constexpr std::string_view kVolvagiaBusy[] = {"Appear", "AirDive", "Dive", "FlyTurn_", "Fly_", "FireBreath", "Breath",
                                              "JumpOut", "RockFall"};
constexpr std::string_view kSisterBusy[] = {"Fly_", "Move_", "Follow", "Provoke", "Stop", "Warp_"};
constexpr std::string_view kTwinrovaBusy[] = {"Fly_", "Provoke", "High", "Ice", "Fire", "Stop", "Turn", "WaitFixed",
                                              "Warp"};
constexpr std::string_view kGanonBusy[] = {"Run_", "Turn", "Move", "Rush", "Jump", "Provoke"};

// He is down, stunned, hurt or tired: the players' moment. The words are in the bosses' own names (Ganon's
// "RightHandWeaponAttackChanceTime_Loop", so this is asked before "Attack").
bool Opening(std::string_view name) {
    constexpr std::string_view kWords[] = {"Down", "Damage", "Chance", "WeakPoint", "Stun", "Frozen", "Tired", "tired",
                                           "GuardBreak", "Confusion", "Cower", "Fear", "GetUp", "StandUp"};
    return name == "Fall" || name.starts_with("Fall_") || std::ranges::any_of(kWords, [&](std::string_view word) {
               return name.find(word) != std::string_view::npos;
           });
}

Mood Known(std::string_view name, bool calm, std::span<const std::string_view> busy) {
    if (calm) return Mood::calm;
    if (Opening(name)) return Mood::opening;
    const bool move = name.find("Attack") != std::string_view::npos ||
                      std::ranges::any_of(busy, [&](std::string_view start) { return name.starts_with(start); });
    return move ? Mood::busy : Mood::unknown;
}

}  // namespace

std::int32_t QuartersOf(std::uint8_t boss) {
    switch (boss) {
    case 1: return 4;    // King Dodongo
    case 4: return 8;    // Volvagia
    case 7: return 12;   // Twinrova
    case 9: return 16;   // Ganon
    default: return 0;
    }
}

Mood MoodOf(std::string_view actor, std::string_view animation) {
    if (actor == "Enemy_DungeonBoss_Dodongo") {
        // (He breathes in: the moment to run up and throw a bomb into his mouth.)
        if (animation.starts_with("Inhale")) return Mood::opening;
        return Known(animation, animation == "Wait" || animation.starts_with("Walk"), kDodongoBusy);
    }
    if (actor == "Enemy_DungeonBoss_Volvagia") {
        if (animation == "Wait") return Mood::opening;   // (the head out of a hole)
        return Known(animation, OneOf(animation, kVolvagiaCalm), kVolvagiaBusy);
    }
    if (actor == "Enemy_DungeonBoss_Koume" || actor == "Enemy_DungeonBoss_Kotake") {
        return Known(animation, OneOf(animation, kSisterCalm), kSisterBusy);
    }
    if (actor == "Enemy_DungeonBoss_Twinrova") return Known(animation, OneOf(animation, kTwinrovaCalm), kTwinrovaBusy);
    if (actor == "Enemy_DungeonBoss_Ganon" || actor == "Enemy_DungeonBoss_Ganon_SecondHalfBattle") {
        constexpr std::string_view kHalf = "SecondHalfBattle_";
        if (animation.starts_with(kHalf)) animation.remove_prefix(kHalf.size());
        return Known(animation, animation == "Wait" || animation.starts_with("Walk_"), kGanonBusy);
    }
    return Mood::unknown;
}

bool Sends(std::string_view actor, Kind kind) {
    if (actor == "Enemy_DungeonBoss_Twinrova") return true;
    return (actor == "Enemy_DungeonBoss_Kotake") == (kind == Kind::ice);
}

Judged Judge(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies, Cause* cause) {
    Judged out;
    bool any = false;
    Mood mood = Mood::calm;
    for (const std::string_view body : bodies) {
        for (const CoopBossWatch::Read& r : reads) {
            if (r.actor != body || r.dead) continue;
            const auto& life = r.copy ? r.life_owner : r.life_ours;
            const auto& animation = r.copy ? r.anim_owner : r.anim_ours;
            if ((life && *life <= 0) || !animation) continue;   // (beaten, or not in the fight yet)
            const bool ours = !r.copy && r.owner != 0;
            if (!any) out.lead = ours;
            if (!out.fire.living && Sends(body, Kind::fire)) out.fire = {true, ours};
            if (!out.ice.living && Sends(body, Kind::ice)) out.ice = {true, ours};
            const Mood known = MoodOf(r.actor, *animation);
            // (`attacking` stays on after a hit he took, so the name of an opening goes before it)
            const Mood its = r.event ? Mood::unknown : r.attacking == true ? std::max(known, Mood::busy) : known;
            if (cause != nullptr) {
                const bool event = cause->event || r.event;
                if (!any || its > mood) *cause = {r.actor, *animation, known != Mood::unknown, r.attacking == true, event};
                cause->event = event;
            }
            any = true;
            mood = std::max(mood, its);
        }
    }
    out.living = any;
    if (any) out.mood = mood;
    return out;
}

void Attempt::Walk(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies,
                   std::uint64_t now_us) {
    std::map<std::string, Seen, std::less<>> here;
    bool again = false;
    for (const std::string_view body : bodies) {
        for (const CoopBossWatch::Read& r : reads) {
            if (r.actor != body) continue;
            const auto had = seen_.find(body);
            again = again || (had != seen_.end() && (had->second.key != r.key || now_us - had->second.at_us > kGoneUs));
            here.insert_or_assign(std::string(body), Seen{r.key, now_us});
        }
    }
    if (again) {
        again_ = true;
        seen_ = std::move(here);   // (his other half of the last try is no part of this one)
        return;
    }
    for (const auto& [body, seen] : here) seen_.insert_or_assign(body, seen);
}

void Attempt::Asked(const CoopEnhance::Key& key, std::uint32_t visit) {
    asked_ = key;
    visit_ = visit;
}

std::optional<CoopEnhance::Key> Attempt::Over(std::uint32_t visit) {
    const bool again = std::exchange(again_, false);
    if (!asked_ || !(asked_->kind == CoopEnhance::Kind::boss_room ? visit != visit_ : again)) return std::nullopt;
    return std::exchange(asked_, std::nullopt);
}

void Rings::Start(std::uint32_t id, Kind kind, const Vec3& at, std::uint64_t now_us) {
    ring_ = Ring{};
    ring_->id = id;
    ring_->kind = kind;
    ring_->at = at;
    ring_->start_us = now_us;
    turn_ = kind == Kind::fire ? Kind::ice : Kind::fire;
    look_ = Look::warning;
    waited_us_ = 0;
    field_wait_us_ = 0;
}

void Rings::GoOut(std::uint64_t now_us, bool cancelled) {
    if (!ring_ || ring_->out_us) return;
    ring_->out_us = now_us;
    ring_->cancelled = cancelled;
    look_ = look_ == Look::burning ? Look::going_out : Look::none;   // (a cancelled warning just goes)
    next_us_ = now_us + (cancelled ? kAfterCancelUs : kPauseUs);
}

void Rings::Clear() {
    *this = Rings{};
}

void Rings::Take(const proto::BossRing& m, std::uint64_t now_us) {
    if (!boss_ || m.boss != *boss_) return;
    if (m.what == proto::BossRingWhat::place) {
        // One at a time. Two games that both started one (a hand-over between them) end with the same: the lower id.
        const bool crossed = ring_ && look_ == Look::warning && m.id < ring_->id;
        if (!ring_ || ring_->out_us || crossed) Start(m.id, m.kind, m.at, now_us);
        return;
    }
    if (!ring_ || ring_->id != m.id) return;   // (we came in after it started: not ours)
    if (m.what == proto::BossRingWhat::touched) {
        ring_->touched = true;
    } else if (m.what == proto::BossRingWhat::ask) {
        ring_->asked = true;
    } else {
        GoOut(now_us, true);
    }
}

Out Rings::Step(const In& in) {
    Out out;
    if (in.boss != boss_) {
        Clear();
        boss_ = in.boss;
        next_us_ = in.now_us + kFirstUs;
        step_us_ = in.now_us;
    }
    const std::uint64_t step = in.now_us - std::min(in.now_us, step_us_);
    step_us_ = in.now_us;
    if (!boss_ || QuartersOf(*boss_) == 0) return out;

    std::map<std::uint8_t, Height> heights;
    for (const Target& t : in.targets) {
        const auto old = heights_.find(t.player);
        const bool same = old != heights_.end() && std::abs(old->second.y - t.at[1]) <= kSteadyM;
        heights[t.player] = same ? old->second : Height{t.at[1], in.now_us};
    }
    heights_ = std::move(heights);
    if (in.judged.mood != Mood::calm || in.cutscene) {
        calm_since_.reset();
    } else if (!calm_since_) {
        calm_since_ = in.now_us;
    }

    if (!in.judged.living || !Costs(in.judged.mood) || in.cutscene) {
        costs_since_.reset();
    } else if (!costs_since_) {
        costs_since_ = in.now_us;
    }

    // His attacks do not end it. (A beaten sister's ring goes with her.) A game whose own fight is the game's own shows
    // no ring and is not hurt by one, whoever placed it: only the game that leads calls it off for the others.
    if (ring_ && !ring_->out_us &&
        (!in.on || (in.judged.lead && (in.cutscene || !in.judged.of(ring_->kind).living)))) {
        if (in.judged.lead) {
            out.send.push_back({0, proto::BossRingWhat::cancelled, ring_->kind, ring_->id, *boss_, ring_->at});
        }
        GoOut(in.now_us, true);
    }
    if (ring_) {
        Ring& r = *ring_;
        const std::uint64_t age = in.now_us - std::min(in.now_us, r.start_us);
        if (!r.out_us && age >= kWarnUs + kBurnUs) GoOut(in.now_us, false);
        if (!r.out_us && age >= kWarnUs + (in.judged.lead ? 0 : kFollowUs)) look_ = Look::burning;
        if (look_ == Look::burning && age >= kWarnUs + kGraceUs && !r.touched && in.may_be_hurt && in.shown &&
            in.seen && in.ours &&
            std::hypot((*in.ours)[0] - r.at[0], (*in.ours)[2] - r.at[2]) <= kRadiusM &&
            std::abs((*in.ours)[1] - r.at[1]) <= kHeightM && touch_counts(in.now_us)) {
            // Ours is late where another game leads (his opening may have begun there): that game says whether it counts.
            if (in.judged.lead) {
                r.asked = true;
            } else if (!r.we_asked_us || in.now_us - *r.we_asked_us >= kAskAgainUs) {
                r.we_asked_us = in.now_us;
                out.send.push_back({0, proto::BossRingWhat::ask, r.kind, r.id, *boss_, r.at});
            }
        }
        if (std::exchange(r.asked, false) && in.judged.lead && !r.touched && !r.cancelled && age >= kWarnUs &&
            touch_counts(in.now_us)) {
            r.touched = true;
            out.send.push_back({0, proto::BossRingWhat::touched, r.kind, r.id, *boss_, r.at});
        }
        // The games light up to half a second apart: a touch told before ours burns waits for it. One never seen here
        // goes with the ring and hurts nobody.
        if (r.touched && !r.settled && !in.seen) r.kept = true;
        if (r.touched && !r.settled && in.seen) {
            r.settled = true;
            out.touch_was_kept = r.kept;
            if (in.on && in.may_be_hurt) out.hurt_quarters = QuartersOf(*boss_);
        }
        // (a call-off the network thread took may be newer than this step's clock)
        if (r.out_us && in.now_us >= *r.out_us + kOutUs) {
            ring_.reset();
            look_ = Look::none;
        }
    }

    // Both kinds: in turn, each placed by the game that owns its sender. One kind: always that one.
    const Kind other = turn_ == Kind::fire ? Kind::ice : Kind::fire;
    if (ring_ || !in.on || !in.shown || !calm_since_ || in.now_us - *calm_since_ < kCalmUs || in.now_us < next_us_) {
        return out;
    }
    // The turn is each game's own memory (one that came in later starts at fire), and the other sister's game may be unable
    // to show a ring. So a turn that does not come is passed over; two rings at once end as one (Take).
    waited_us_ += step;
    Kind kind = in.judged.of(turn_).living ? turn_ : other;
    if (!in.judged.of(kind).ours && waited_us_ >= kTurnWaitUs) kind = other;
    if (!in.judged.of(kind).ours) return out;
    std::vector<const Target*> standing;
    for (const Target& t : in.targets) {
        if (in.now_us - heights_[t.player].since_us >= kSteadyUs) standing.push_back(&t);
    }
    if (standing.empty()) return out;
    // A player whose place is clear of the sisters' floors, when there is one; else wait, up to kFieldWaitUs.
    std::vector<const Target*> clear;
    for (const Target* t : standing) {
        if (std::ranges::none_of(in.fields, [&](const Vec3& f) {
                return std::hypot(f[0] - t->at[0], f[2] - t->at[2]) <= kCoverM;
            })) {
            clear.push_back(t);
        }
    }
    if (clear.empty()) {
        out.field_wait = field_wait_us_ == 0;
        field_wait_us_ += step;
        if (field_wait_us_ < kFieldWaitUs) return out;
        out.over_field = true;
    } else {
        out.passed_over = standing.size() - clear.size();
        standing = std::move(clear);
    }
    if (field_wait_us_ != 0) out.waited_us = field_wait_us_;
    const auto id = static_cast<std::uint32_t>(in.now_us / 1000);
    const Vec3 at = standing[id % standing.size()]->at;
    Start(id, kind, at, in.now_us);
    out.send.push_back({0, proto::BossRingWhat::place, kind, id, *boss_, at});
    return out;
}

}  // namespace CoopBossRings
