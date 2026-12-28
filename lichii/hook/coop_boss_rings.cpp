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

Rules RulesOf(std::uint8_t boss) {
    if (boss == 9) return {30'000'000, 3, 5'000'000, 5'000'000};
    return {};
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

Rings::Ring* Rings::Find(std::uint32_t id) {
    const auto it = std::ranges::find(rings_, id, &Ring::id);
    return it == rings_.end() ? nullptr : &*it;
}

std::size_t Rings::Live() const {
    return static_cast<std::size_t>(std::ranges::count_if(rings_, [](const Ring& r) { return !r.out_us; }));
}

namespace {
// (splitmix64: the owner's picks. Only its game rolls, the others are told.)
std::uint64_t Mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9;
    x = (x ^ (x >> 27)) * 0x94d049bb133111eb;
    return x ^ (x >> 31);
}
}  // namespace

void Rings::Start(std::uint32_t id, Kind kind, const Vec3& at, std::uint64_t now_us) {
    Ring r;
    r.id = id;
    r.kind = kind;
    r.at = at;
    r.start_us = r.placed_us = now_us;
    rings_.push_back(r);
    turn_ = kind == Kind::fire ? Kind::ice : Kind::fire;
    waited_us_ = 0;
    // Every game keeps the time, so a new owner of the boss keeps to it too.
    const Rules rules = RulesOf(boss_.value_or(0));
    if (rules.every_us != 0) next_us_ = now_us + rules.every_us + Mix(id) % (rules.random_us + 1);
}

void Rings::GoOut(Ring& r, std::uint64_t now_us, bool cancelled) {
    if (r.out_us) return;
    r.out_us = now_us;
    r.cancelled = cancelled;
    r.look = r.look == Look::burning ? Look::going_out : Look::none;   // (a cancelled warning just goes)
    if (cancelled) {
        next_us_ = std::max(next_us_, now_us + kAfterCancelUs);
    } else if (RulesOf(boss_.value_or(0)).every_us == 0) {
        next_us_ = now_us + kPauseUs;
    }
}

std::vector<Rings::View> Rings::views() const {
    std::vector<View> out;
    for (const Ring& r : rings_) out.push_back({r.id, r.kind, r.at, r.look});
    return out;
}

std::optional<Vec3> Rings::Place(const std::vector<const Target*>& standing, std::uint64_t now_us) const {
    const std::uint64_t id = now_us / 1000;
    if (RulesOf(boss_.value_or(0)).every_us == 0) return standing[id % standing.size()]->at;
    for (std::uint64_t i = 0; i < 16; ++i) {
        const std::uint64_t h = Mix(now_us * 16 + i);
        Vec3 at = standing[h % standing.size()]->at;
        const float angle = 6.2831853f * static_cast<float>((h >> 16) & 0xffff) / 65536.0f;
        const float far = kPlaceSpreadM * static_cast<float>((h >> 32) & 0xffff) / 65536.0f;
        at[0] += far * std::cos(angle);
        at[2] += far * std::sin(angle);
        const bool clear = std::ranges::none_of(rings_, [&at](const Ring& r) {
            return !r.out_us && std::hypot(at[0] - r.at[0], at[2] - r.at[2]) < 2.0f * kRadiusM;
        });
        if (clear) return at;
    }
    return std::nullopt;
}

void Rings::Clear() {
    *this = Rings{};
}

void Rings::Take(const proto::BossRing& m, std::uint64_t now_us) {
    if (!boss_ || m.boss != *boss_) return;
    if (m.what == proto::BossRingWhat::place) {
        if (Find(m.id) != nullptr) return;
        // No more than the fight's rings. Games that both started one (a hand-over between them) end with the same: the
        // lower ids.
        // (one of ours about to go out does not count: the owner's went out first, and its next one is on the way)
        const std::uint64_t ends = kWarnUs + RulesOf(*boss_).burn_us;
        const auto holds = std::ranges::count_if(rings_, [now_us, ends](const Ring& r) {
            return !r.out_us && now_us + kLateUs < r.start_us + ends;
        });
        if (static_cast<std::size_t>(holds) >= RulesOf(*boss_).most) {
            auto worst = rings_.end();
            for (auto it = rings_.begin(); it != rings_.end(); ++it) {
                if (!it->out_us && it->look == Look::warning && it->id > m.id && (worst == rings_.end() || it->id > worst->id)) {
                    worst = it;
                }
            }
            if (worst == rings_.end()) return;
            rings_.erase(worst);
        }
        Start(m.id, m.kind, m.at, now_us);
        return;
    }
    Ring* const r = Find(m.id);
    if (r == nullptr) return;   // (we came in after it started and were not told of it yet: not ours)
    if (m.what == proto::BossRingWhat::touched) {
        r->touched = true;
        if (RulesOf(*boss_).every_us != 0 && r->settled) r->settled = r->judged_whose = r->kept = false;
    } else if (m.what == proto::BossRingWhat::ask) {
        r->asked = true;
    } else {
        GoOut(*r, now_us, true);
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
    const Rules rules = RulesOf(*boss_);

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

    const auto in_ring = [&in](const Ring& r) {
        return in.ours && std::hypot((*in.ours)[0] - r.at[0], (*in.ours)[2] - r.at[2]) <= kRadiusM &&
               std::abs((*in.ours)[1] - r.at[1]) <= kHeightM;
    };
    // Our Link is in a ring's fire, this one or another: who stands in one pays in full whoever's touch is counted.
    const bool in_fire = std::ranges::any_of(rings_, [&](const Ring& r) {
        return !r.out_us && in.now_us >= r.start_us + kWarnUs && in_ring(r) && in.seen &&
               std::ranges::find(in.not_seen, r.id) == in.not_seen.end();
    });
    std::int32_t quarters = 0;
    for (Ring& r : rings_) {
        // His attacks do not end it. (A beaten sister's ring goes with her.) A game whose own fight is the game's own
        // shows no ring and is not hurt by one, whoever placed it: only the game that leads calls it off for the others.
        if (!r.out_us && (!in.on || (in.judged.lead && (in.cutscene || !in.judged.of(r.kind).living)))) {
            if (in.judged.lead) {
                out.send.push_back({0, proto::BossRingWhat::cancelled, r.kind, r.id, *boss_, r.at});
            }
            GoOut(r, in.now_us, true);
        }
        const std::uint64_t age = in.now_us - std::min(in.now_us, r.start_us);
        const bool seen = in.seen && std::ranges::find(in.not_seen, r.id) == in.not_seen.end();
        if (!r.out_us && age >= kWarnUs + rules.burn_us) {
            GoOut(r, in.now_us, false);
            // (a game that was told of it late would burn it on: it ends with ours)
            if (in.judged.lead && r.told_again) {
                out.send.push_back({0, proto::BossRingWhat::cancelled, r.kind, r.id, *boss_, r.at});
            }
        }
        if (rules.every_us != 0 && in.judged.lead && !r.out_us && in.now_us - std::min(in.now_us, r.placed_us) >= kTellAgainUs &&
            age + kTellLastUs <= kWarnUs + rules.burn_us) {
            r.placed_us = in.now_us;
            r.told_again = true;
            out.send.push_back({0, proto::BossRingWhat::place, r.kind, r.id, *boss_, r.at});
        }
        if (!r.out_us && age >= kWarnUs + (in.judged.lead ? 0 : kFollowUs)) r.look = Look::burning;
        const bool inside = in_ring(r);
        const bool may_again = !r.touched || (rules.every_us != 0 && r.settled);
        if (r.look == Look::burning && age >= kWarnUs + kGraceUs && may_again && in.may_be_hurt && in.shown && seen &&
            inside && touch_counts(in.now_us)) {
            // Ours is late where another game leads (his opening may have begun there): that game says whether it counts.
            if (in.judged.lead) {
                r.asked = true;
            } else if (!r.we_asked_us || in.now_us - *r.we_asked_us >= kAskAgainUs) {
                r.we_asked_us = in.now_us;
                out.send.push_back({0, proto::BossRingWhat::ask, r.kind, r.id, *boss_, r.at});
            }
        }
        const bool tell = rules.every_us == 0 ? !r.touched : !r.told_us || in.now_us - *r.told_us >= kTouchAgainUs;
        if (std::exchange(r.asked, false) && in.judged.lead && tell && !r.cancelled && age >= kWarnUs &&
            touch_counts(in.now_us)) {
            r.touched = true;
            r.told_us = in.now_us;
            if (rules.every_us != 0 && r.settled) r.settled = r.judged_whose = r.kept = false;
            out.send.push_back({0, proto::BossRingWhat::touched, r.kind, r.id, *boss_, r.at});
        }
        // Whose touch: ours when our Link is in the fire as we hear of it, or asked a moment ago. The player field of the
        // message cannot say (the server writes the sender there, the game that leads).
        if (r.touched && !std::exchange(r.judged_whose, true)) {
            r.ours = (inside && age >= kWarnUs) || in_fire || (r.we_asked_us && in.now_us - *r.we_asked_us < kOursUs);
        }
        // The games light up to half a second apart: a touch told before ours burns waits for it. One never seen here
        // goes with the ring and hurts nobody.
        if (r.touched && !r.settled && !seen) r.kept = true;
        if (r.touched && !r.settled && seen) {
            r.settled = true;
            const std::int32_t its = r.ours ? QuartersOf(*boss_) : kOthersQuarters;
            if (in.on && in.may_be_hurt && in.now_us >= free_until_us_ && its > quarters) {
                quarters = its;
                out.from = r.at;
                out.touch_was_kept = r.kept;
            }
        }
    }
    if (quarters != 0) {
        out.hurt_quarters = quarters;
        free_until_us_ = in.now_us + kHurtEveryUs;
    }
    // (a call-off the network thread took may be newer than this step's clock)
    std::erase_if(rings_, [&in](const Ring& r) { return r.out_us && in.now_us >= *r.out_us + kOutUs; });

    // Both kinds: in turn, each placed by the game that owns its sender. One kind: always that one.
    const Kind other = turn_ == Kind::fire ? Kind::ice : Kind::fire;
    // (one at a time: also not while the last one goes out)
    const bool full = rules.every_us == 0 ? !rings_.empty() : Live() >= rules.most;
    if (full || !in.on || !in.shown || !calm_since_ || in.now_us - *calm_since_ < kCalmUs || in.now_us < next_us_) {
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
    const auto at = Place(standing, in.now_us);
    if (!at) return out;   // (no clear floor near anybody: the next step looks again)
    Start(id, kind, *at, in.now_us);
    out.send.push_back({0, proto::BossRingWhat::place, kind, id, *boss_, *at});
    return out;
}

}  // namespace CoopBossRings
