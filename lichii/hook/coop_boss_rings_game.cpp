// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_rings_game.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string_view>
#include <utility>
#include <variant>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop_boss.h"
#include "coop_boss_fields.h"
#include "coop_boss_one_at_a_time.h"
#include "coop_boss_rings.h"
#include "coop_dbno_game.h"
#include "coop_enhance_game.h"
#include "coop_every.h"
#include "coop_hv_side_game.h"
#include "coop_objects.h"
#include "coop_spawn.h"

namespace CoopBossRings {
namespace {

namespace proto = coop::protocol;

constexpr std::uint64_t kWalkLateUs = 500'000;    // his state not read for this long: not known, so no touch counts
constexpr std::uint64_t kWalkOldUs = 1'000'000;   // no living body read for this long: the fight is over here

struct Glue {
    std::mutex mutex;
    Rings rings;
    Judged judged;
    Cause cause;                     // of the walk's mood
    std::uint64_t judged_us = 0;     // the last walk
    std::string said;                // the last line about his mood
    Attempt attempt;                 // the fight asked for
    std::string scene;               // the walk's
    std::uint64_t living_us = 0;     // the last walk with a living body of the scene's boss
    Look shown = Look::none;
    Kind shown_kind = Kind::fire;
    std::uint32_t shown_id = 0;
    Vec3 shown_at{};
};

Glue& TheGlue() {
    static Glue glue;
    return glue;
}

// The fight's key: the boss room, or for Ganon, who has none, an id of his name (FNV-1a; the server keeps it per scene).
CoopEnhance::Key KeyOf(const CoopBoss::SceneBoss& boss) {
    if (boss.room != nullptr) return {CoopEnhance::Kind::boss_room, boss.room->index};
    std::uint64_t id = 0xcbf29ce484222325;
    for (const char c : boss.bodies.front()) {
        id = (id ^ static_cast<std::uint8_t>(c)) * 0x100000001b3;
    }
    return {CoopEnhance::Kind::enemy, id};
}

CoopBoss::Vec VecOf(const Vec3& at) { return {at[0], at[1], at[2]}; }

std::string_view KeyOfLook(Look look, Kind kind) {
    const bool ice = kind == Kind::ice;
    switch (look) {
    case Look::warning: return ice ? CoopSpawn::kIceRingWarning : CoopSpawn::kFireRingWarning;
    case Look::burning: return ice ? CoopSpawn::kIceRingBurning : CoopSpawn::kFireRingBurning;
    case Look::going_out: return ice ? CoopSpawn::kIceRingEnd : CoopSpawn::kFireRingEnd;
    default: return {};
    }
}

void Show(Glue& g) {
    const Look look = g.rings.look();
    // (nothing shown is nothing shown, also when the ring that went is forgotten a second later)
    if (look == g.shown && (look == Look::none || g.rings.id() == g.shown_id)) return;
    if (const auto old = KeyOfLook(g.shown, g.shown_kind); !old.empty()) {
        CoopSpawn::PushFieldCast({CoopSpawn::kBossRingPlayer, std::string(old), true, g.shown_at});
    }
    if (const auto now = KeyOfLook(look, g.rings.kind()); !now.empty()) {
        CoopSpawn::PushFieldCast({CoopSpawn::kBossRingPlayer, std::string(now), false, g.rings.at()});
    }
    LOG_INFO(Core, "coop: {} ring {}: {}",
             (look == Look::none ? g.shown_kind : g.rings.kind()) == Kind::ice ? "ice" : "fire",
             look == Look::none ? g.shown_id : g.rings.id(),
             look == Look::warning     ? "warning"
             : look == Look::burning   ? "burning"
             : look == Look::going_out ? "going out"
                                       : "gone");
    g.shown = look;
    g.shown_id = g.rings.id();
    g.shown_kind = g.rings.kind();
    g.shown_at = g.rings.at();
}

// While a ring is up: each change of his mood or animation, so a run's log says when a touch costs hearts (from a second
// after the last "free") and which animations are not listed.
void SayMood(Glue& g, const In& in, bool late) {
    if (g.rings.look() == Look::none) {
        g.said.clear();
        return;
    }
    const bool costs = in.judged.living && Costs(in.judged.mood) && !in.cutscene;
    const Mood known = MoodOf(g.cause.actor, g.cause.animation);
    std::string line = std::to_string(g.rings.id()) + (costs ? ": touch costs: " : ": touch free: ") + g.cause.actor +
                       " '" + g.cause.animation +
                       (known == Mood::calm      ? "' calm"
                        : known == Mood::busy    ? "' busy"
                        : known == Mood::opening ? "' opening"
                                                 : "' not listed");
    if (g.cause.attacking) line += ", attacks";
    if (in.cutscene) line += ", cutscene";
    if (CoopBossOneAtATime::combo_up) line += ", combo";
    if (late) line += ", not read lately";
    if (line == g.said) return;
    LOG_INFO(Core, "coop: ring {}", line);
    g.said = std::move(line);
}

void Hurt(std::int32_t quarters, const Vec3& ours, Vec3 from) {
    // (thrown away from the ring's middle; standing in it: any way will do)
    if (std::hypot(ours[0] - from[0], ours[2] - from[2]) < 0.1f) from[0] += 0.5f;
    // (an enemy's hit: one the game refuses in his invincible frames is dropped, never written to the life)
    CoopObjects::HurtOurLink(quarters, ours, from, CoopPvp::Refused::drop);
}

}  // namespace

void OnEvent(const coop::net::Event& event) {
    using coop::net::EventKind;
    Glue& g = TheGlue();
    if (event.kind == EventKind::welcomed || event.kind == EventKind::reconnected ||
        event.kind == EventKind::disconnected) {
        std::lock_guard lock(g.mutex);
        g.rings.Clear();
    } else if (event.kind == EventKind::message) {
        if (const auto* m = std::get_if<proto::BossRing>(&event.message)) {
            std::lock_guard lock(g.mutex);
            g.rings.Take(*m, CoopEvery::NowUs());
        }
    }
}

void NoteWalk(const std::vector<CoopBossWatch::Read>& reads, const std::optional<std::string>& scene) {
    const auto boss = scene ? CoopBoss::BossOfScene(*scene) : std::nullopt;
    if (!boss || QuartersOf(boss->row) == 0) return;
    Cause cause;
    const Judged judged = Judge(reads, CoopBoss::AllBodies(*boss), &cause);
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    g.judged = judged;
    g.cause = std::move(cause);
    g.judged_us = CoopEvery::NowUs();
    g.attempt.Walk(reads, CoopBoss::AllBodies(*boss), CoopEvery::NowUs());
    g.scene = *scene;
    if (judged.living) g.living_us = CoopEvery::NowUs();
}

void Frame(const std::optional<std::string>& scene, const std::optional<Vec3>& position, bool event_running,
           coop::host::Session* session, std::uint64_t server_now_us) {
    Glue& g = TheGlue();
    In in;
    in.now_us = CoopEvery::NowUs();
    const auto boss = session != nullptr && scene && position ? CoopBoss::BossOfScene(*scene) : std::nullopt;
    const std::uint32_t visit = CoopBoss::Visits();
    std::optional<CoopEnhance::Key> over;
    bool late = false;
    std::uint8_t self = 0;
    {
        std::lock_guard lock(g.mutex);
        over = g.attempt.Over(visit);
        const bool living = g.living_us != 0 && in.now_us - g.living_us < kWalkOldUs;
        if (boss && QuartersOf(boss->row) != 0 && living && g.scene == *scene &&
            (boss->room == nullptr || (CoopBoss::Fighting() && CoopBoss::StillInside(*boss->room, VecOf(*position))))) {
            in.boss = boss->row;
            in.judged = g.judged;
            in.cutscene = event_running || g.cause.event;
            late = in.now_us - g.judged_us >= kWalkLateUs;
        }
    }
    if (over) CoopEnhance::End(*over);   // (before the next try asks)
    if (in.boss) {
        {
            std::lock_guard lock(g.mutex);
            g.attempt.Asked(KeyOf(*boss), visit);
        }
        // Every game in the fight asks, so its values outlive the one that leads. (Open: the object walk tells his first
        // damage, Ganon's too, so a second player who comes before it still makes it the group's fight.)
        in.on = CoopEnhance::ForFight(KeyOf(*boss), proto::kMaxPlayers, true).on;
        const bool ice = std::ranges::any_of(CoopBoss::AllBodies(*boss),
                                             [](std::string_view body) { return Sends(body, Kind::ice); });
        in.shown = CoopSpawn::BossRingsHere(ice);
        in.may_be_hurt = CoopDbno::OurState() == CoopDbno::State::up && !event_running;
        in.ours = position;
        // (a combo's opening is his Wait, as its holds are: not told apart, so a touch in all of it is free)
        if (late || event_running || CoopBossOneAtATime::combo_up) in.judged.mood = Mood::unknown;
        if (in.on && (in.judged.fire.ours || in.judged.ice.ours)) {
            in.fields = CoopBossFields::TheTable().Places();
            session->with_client([&](coop::net::Client& client) { self = client.player_number(); });
            if (in.may_be_hurt) in.targets.push_back({self, *position});
            session->with_presence([&](coop::presence::Presence& p) {
                for (const std::uint8_t n : p.players()) {
                    const coop::presence::Player* who = p.player(n);
                    if (n == self || who == nullptr || !who->scene() || !proto::same_place(*who->scene(), *scene) ||
                        who->has_flag(proto::status::loading) || who->has_flag(proto::status::dead) ||
                        CoopDbno::StateOfPlayer(n) != CoopDbno::State::up) {
                        continue;
                    }
                    const auto pose = p.shown(n, server_now_us);
                    if (!pose) continue;
                    const Vec3 at{pose->position[0], pose->position[1], pose->position[2]};
                    if (boss->room == nullptr || CoopBoss::Inside(*boss->room, VecOf(at))) in.targets.push_back({n, at});
                }
            });
        }
    }
    if (in.boss) {
        LeaveOutVillains(in, self, CoopHvSideGame::MySide() == proto::HvSide::villain,
                         [](std::uint8_t n) { return CoopHvSideGame::SideOf(n) == proto::HvSide::villain; });
    }
    Out out;
    Vec3 middle{};
    Kind kind = Kind::fire;
    {
        std::lock_guard lock(g.mutex);
        middle = g.rings.at();
        kind = g.rings.kind();
        in.seen = CoopSpawn::RingBurnSeen(kind == Kind::ice, in.now_us);
        out = g.rings.Step(in);
        Show(g);
        SayMood(g, in, late);
        CoopBossOneAtATime::ring_up = g.rings.look() != Look::none;
    }
    if (out.hurt_quarters != 0 && in.ours) {
        LOG_INFO(Core, "coop: {} ring: our Link loses {} quarter hearts", kind == Kind::ice ? "ice" : "fire",
                 out.hurt_quarters);
        Hurt(out.hurt_quarters, *in.ours, middle);
    }
    if (out.field_wait) {
        LOG_INFO(Core, "coop: ring waits: the sisters' ice or fire is where it would go ({} on the floor)",
                 in.fields.size());
    }
    if (out.waited_us) {
        LOG_INFO(Core, "coop: ring starts after waiting {:.1f} s for the sisters' floors: {}", *out.waited_us / 1e6,
                 out.over_field ? "the limit, over one" : "a clear place");
    }
    if (out.passed_over != 0) {
        LOG_INFO(Core, "coop: ring passes over {} player(s) in the sisters' floors", out.passed_over);
    }
    if (out.touch_was_kept) {
        LOG_INFO(Core, "coop: ring: a touch told before ours burned counts now");
    }
    if (out.send.empty() || session == nullptr) return;
    session->with_client([&](coop::net::Client& client) {
        if (client.state() != coop::net::State::connected) return;
        for (const auto& m : out.send) client.send(m);
    });
}

}  // namespace CoopBossRings
