// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_rings.h"

#include <algorithm>
#include <cmath>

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
constexpr std::string_view kSisterBetween[] = {"Fly_Barrelroll", "Fly_Provoke", "Fly_Smile", "Fly_Turn", "Move_Smile",
                                               "Move_Turn", "Move_Lp_provoke", "Move_Lp_L_barrelroll_long",
                                               "Move_Lp_R_barrelroll_long"};
constexpr std::string_view kTwinrovaCalm[] = {"Wait", "Wait_02", "Wait_03", "Fly", "Fly_St", "Fly_Start", "Fly_Ed",
                                              "Fly_End", "Fly_L_St", "Fly_L_Lp", "Fly_L_Ed", "Fly_R_St", "Fly_R_Lp",
                                              "Fly_R_Ed"};
// (Volvagia's "Wait" is the head out of a hole: the opening. Fly_WaitAppear_* is the way up: an attack comes.)
constexpr std::string_view kVolvagiaCalm[] = {"InGroundWait", "Fly", "Fly_Wait", "Fly_Wait_End", "Fly_Wait_L",
                                              "Fly_Wait_R", "Fly_Wait_Small", "Fly_Wait_Small_L", "Fly_Wait_Small_R"};
constexpr std::string_view kVolvagiaBetween[] = {"FlyTurn_Start", "FlyTurn_End", "Fly_Move_L_90_1", "Fly_Move_R_90_1"};

Mood Listed(std::string_view name, std::span<const std::string_view> calm, std::span<const std::string_view> between) {
    return OneOf(name, calm) ? Mood::calm : OneOf(name, between) ? Mood::between : Mood::busy;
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
        if (animation == "Wait" || animation.starts_with("Walk")) return Mood::calm;
        return animation.starts_with("Turn") ? Mood::between : Mood::busy;
    }
    if (actor == "Enemy_DungeonBoss_Volvagia") return Listed(animation, kVolvagiaCalm, kVolvagiaBetween);
    if (actor == "Enemy_DungeonBoss_Koume" || actor == "Enemy_DungeonBoss_Kotake") {
        return Listed(animation, kSisterCalm, kSisterBetween);
    }
    if (actor == "Enemy_DungeonBoss_Twinrova") return Listed(animation, kTwinrovaCalm, {});
    if (actor == "Enemy_DungeonBoss_Ganon" || actor == "Enemy_DungeonBoss_Ganon_SecondHalfBattle") {
        constexpr std::string_view kHalf = "SecondHalfBattle_";
        if (animation.starts_with(kHalf)) animation.remove_prefix(kHalf.size());
        if (animation == "Wait" || animation.starts_with("Walk_")) return Mood::calm;
        return animation.starts_with("Run_") ? Mood::between : Mood::busy;
    }
    return Mood::busy;
}

bool Sends(std::string_view actor, Kind kind) {
    if (actor == "Enemy_DungeonBoss_Twinrova") return true;
    return (actor == "Enemy_DungeonBoss_Kotake") == (kind == Kind::ice);
}

Judged Judge(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies) {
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
            any = true;
            mood = std::max(mood, r.event || r.attacking == true ? Mood::busy : MoodOf(r.actor, *animation));
        }
    }
    out.living = any;
    if (any) out.mood = mood;
    return out;
}

void Rings::Start(std::uint32_t id, Kind kind, const Vec3& at, std::uint64_t now_us) {
    ring_ = Ring{id, kind, at, now_us, std::nullopt, false, false, false};
    turn_ = kind == Kind::fire ? Kind::ice : Kind::fire;
    look_ = Look::warning;
    waited_us_ = 0;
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
    if (in.judged.mood != Mood::calm) {
        calm_since_.reset();
    } else if (!calm_since_) {
        calm_since_ = in.now_us;
    }

    // (a beaten sister's ring goes with her)
    if (ring_ && !ring_->out_us && in.judged.lead &&
        (in.judged.mood == Mood::busy || !in.judged.of(ring_->kind).living)) {
        out.send.push_back({0, proto::BossRingWhat::cancelled, ring_->kind, ring_->id, *boss_, ring_->at});
        GoOut(in.now_us, true);
    }
    if (ring_) {
        Ring& r = *ring_;
        const std::uint64_t age = in.now_us - std::min(in.now_us, r.start_us);
        if (!r.out_us && age >= kWarnUs + kBurnUs) GoOut(in.now_us, false);
        if (!r.out_us && age >= kWarnUs) look_ = Look::burning;
        if (look_ == Look::burning && age >= kWarnUs + kGraceUs && !r.touched && in.may_be_hurt && in.shown && in.ours &&
            std::hypot((*in.ours)[0] - r.at[0], (*in.ours)[2] - r.at[2]) <= kRadiusM &&
            std::abs((*in.ours)[1] - r.at[1]) <= kHeightM) {
            r.touched = true;
            out.send.push_back({0, proto::BossRingWhat::touched, r.kind, r.id, *boss_, r.at});
        }
        if (r.touched && !r.settled) {
            r.settled = true;
            if (in.may_be_hurt) out.hurt_quarters = QuartersOf(*boss_);
        }
        if (r.out_us && in.now_us - *r.out_us >= kOutUs) {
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
    const auto id = static_cast<std::uint32_t>(in.now_us / 1000);
    const Vec3 at = standing[id % standing.size()]->at;
    Start(id, kind, at, in.now_us);
    out.send.push_back({0, proto::BossRingWhat::place, kind, id, *boss_, at});
    return out;
}

}  // namespace CoopBossRings
