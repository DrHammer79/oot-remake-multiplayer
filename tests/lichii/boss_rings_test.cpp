// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss.h"
#include "coop_boss_rings.h"
#include "coop_spawn.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

using namespace CoopBossRings;
namespace proto = coop::protocol;
using What = proto::BossRingWhat;

namespace {

CoopBossWatch::Read read_of(std::string actor, std::string animation, bool copy = false) {
    CoopBossWatch::Read r;
    r.actor = std::move(actor);
    r.owner = copy ? 2 : 1;
    r.copy = copy;
    (copy ? r.anim_owner : r.anim_ours) = std::move(animation);
    (copy ? r.life_owner : r.life_ours) = 10;
    return r;
}

constexpr std::uint64_t kStart = 100'000'000;

// Two games of one fight; what one sends the other takes.
struct Party {
    Rings a, b;
    In in_a, in_b;
    int hurt_a = 0, hurt_b = 0;
    std::vector<proto::BossRing> sent;

    Party() {
        in_a.boss = in_b.boss = std::uint8_t{1};
        in_a.on = in_b.on = in_a.may_be_hurt = in_b.may_be_hurt = in_a.shown = in_b.shown =
            in_a.seen = in_b.seen = true;
        in_a.judged = {Mood::calm, true, true, {true, true}, {}};
        in_b.judged = {Mood::calm, true, false, {true, false}, {}};
        in_a.ours = Vec3{0, 70, 0};
        in_b.ours = Vec3{30, 70, 0};
        in_a.targets = in_b.targets = {{1, {0, 70, 0}}};
        in_a.now_us = in_b.now_us = kStart;
    }
    void run(std::uint64_t us) {
        for (const std::uint64_t end = in_a.now_us + us; in_a.now_us < end;) {
            in_a.now_us += 50'000;
            in_b.now_us += 50'000;
            const Out oa = a.Step(in_a);
            for (const auto& m : oa.send) { sent.push_back(m); b.Take(m, in_b.now_us); }
            const Out ob = b.Step(in_b);
            for (const auto& m : ob.send) { sent.push_back(m); a.Take(m, in_a.now_us); }
            hurt_a += oa.hurt_quarters;
            hurt_b += ob.hurt_quarters;
        }
    }
    // Up to the first ring's warning.
    void to_ring() {
        run(kFirstUs + 100'000);
        REQUIRE(sent.size() == 1);
        REQUIRE(sent[0].what == What::place);
    }
};

}  // namespace

TEST_CASE("boss rings: hearts by boss, no ring in the other fights") {
    CHECK(QuartersOf(1) == 4);
    CHECK(QuartersOf(4) == 8);
    CHECK(QuartersOf(7) == 12);
    CHECK(QuartersOf(9) == 16);
    for (const std::uint8_t other : {0, 2, 3, 5, 6, 8, 10}) CHECK(QuartersOf(other) == 0);
}

TEST_CASE("boss rings: each boss's calm moves, attacks and openings, an unknown one is none of them") {
    const auto all = [](std::string_view actor, Mood mood, std::initializer_list<std::string_view> names) {
        for (const std::string_view name : names) {
            CAPTURE(std::string(actor));
            CAPTURE(std::string(name));
            CHECK(MoodOf(actor, name) == mood);
        }
    };
    const std::string_view dodongo = "Enemy_DungeonBoss_Dodongo";
    all(dodongo, Mood::calm, {"Wait", "Walk_Loop"});
    all(dodongo, Mood::busy, {"Attack_Fire_Start", "Rolling_Loop", "Rolling_End_Turn", "Turn"});
    all(dodongo, Mood::opening, {"Inhale_Start", "Inhale_Loop", "Down", "Damage", "Damage_End", "Stun_Lp"});
    const std::string_view volvagia = "Enemy_DungeonBoss_Volvagia";
    all(volvagia, Mood::calm, {"InGroundWait", "Fly_Wait"});
    all(volvagia, Mood::busy, {"AttackSignLoop", "Appear", "GroundAttackStart", "GroundAttackEnd", "Dive", "FlyTurn_End",
                               "Fly_WaitAppear_L", "FallLockAttackLoop", "FireAttackLoop"});
    all(volvagia, Mood::opening, {"Wait", "ChanceTimeDamageStart_Ice", "ChanceTimeDamageLoop", "DownDamage", "Stun_St"});
    for (const std::string_view sister : {"Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Kotake"}) {
        all(sister, Mood::calm, {"Fly_Start", "Move_Lp"});
        all(sister, Mood::busy, {"Move_Attack_Charge", "BeamAttack_Loop", "Stop", "Fly_Turn"});
        all(sister, Mood::opening, {"Move_tired_Lp", "Tired_Loop", "Confusion", "Escape_Cower_Loop", "Stun_Lp"});
    }
    const std::string_view twinrova = "Enemy_DungeonBoss_Twinrova";
    all(twinrova, Mood::calm, {"Wait", "Fly_L_Lp"});
    all(twinrova, Mood::busy, {"PreAttack", "Attack_R", "RushAttack_Loop", "Fly_AfterRush"});
    all(twinrova, Mood::opening, {"Fall", "Down_Fall_Land", "Down_Loop", "Down_Damage", "Stun_Ed"});
    for (const std::string_view ganon : {"Enemy_DungeonBoss_Ganon", "Enemy_DungeonBoss_Ganon_SecondHalfBattle"}) {
        all(ganon, Mood::calm, {"Walk_Lp_L30", "SecondHalfBattle_Wait"});
        all(ganon, Mood::busy, {"Run_Lp", "JumpAttack_Start", "LeftHandWeaponAttack", "SecondHalfBattle_RushAttack"});
        all(ganon, Mood::opening, {"RightHandWeaponAttackChanceTime_Loop", "LightArrowDown_Loop", "LightArrowDamage_End",
                                   "HeadWeakPointDamageReaction", "SecondHalfBattle_SmallDamage", "Down_Loop"});
        all(ganon, Mood::unknown, {"SomeMove"});
    }
    all("Enemy_DungeonBoss_Gohma", Mood::unknown, {"Wait"});
}

TEST_CASE("boss rings: every body of a fight with rings is known by the game's own name") {
    int fights = 0;
    for (const std::string_view scene : {"InsideTheDekuTree", "DodongoCavern", "InsideJabuJabusBelly", "ForestTemple",
                                         "FireTemple", "WaterTemple", "ShadowTemple", "SpiritTemple", "InsideGanonCastle",
                                         "FinalBattleField"}) {
        const auto boss = CoopBoss::BossOfScene(scene);
        if (!boss || QuartersOf(boss->row) == 0) continue;
        ++fights;
        for (const std::string_view body : CoopBoss::AllBodies(*boss)) {
            CAPTURE(std::string(body));
            // (Volvagia's "Wait" is her opening; "Fly" is her calm one.)
            CHECK((MoodOf(body, "Wait") == Mood::calm || MoodOf(body, "Fly") == Mood::calm));
        }
    }
    CHECK(fights == 4);
}

TEST_CASE("boss rings: every living body must be calm, and one game leads") {
    const std::string_view bodies[] = {"Enemy_DungeonBoss_Twinrova", "Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Kotake"};
    std::vector reads{read_of("Enemy_DungeonBoss_Kotake", "Fly", true), read_of("Enemy_DungeonBoss_Koume", "Wait")};
    CHECK(Judge(reads, bodies).mood == Mood::calm);
    CHECK(Judge(reads, bodies).lead);   // (Koume comes first, whatever the order of the reads)
    reads[0].anim_owner = "BeamAttack_Start";
    CHECK(Judge(reads, bodies).mood == Mood::busy);
    reads[0].life_owner = 0;            // beaten: no longer asked
    CHECK(Judge(reads, bodies).mood == Mood::calm);
    reads[1].attacking = true;
    CHECK(Judge(reads, bodies).mood == Mood::busy);
    reads[1].anim_ours = "Move_tired_Lp";   // (still on after the hit that tired her)
    CHECK(Judge(reads, bodies).mood == Mood::opening);
    reads[1].attacking = false;
    reads[1].event = true;
    CHECK(Judge(reads, bodies).mood == Mood::unknown);
    reads[1].dead = true;
    CHECK(Judge(reads, bodies).mood == Mood::unknown);   // nobody left
    CHECK_FALSE(Judge(reads, bodies).lead);
    CHECK_FALSE(Judge(reads, bodies).living);
}

TEST_CASE("boss rings: Koume sends fire, Kotake ice, the joined Twinrova both, the others fire only") {
    for (const std::string_view actor : {"Enemy_DungeonBoss_Dodongo", "Enemy_DungeonBoss_Volvagia",
                                         "Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Ganon",
                                         "Enemy_DungeonBoss_Ganon_SecondHalfBattle"}) {
        CAPTURE(std::string(actor));
        CHECK(Sends(actor, Kind::fire));
        CHECK_FALSE(Sends(actor, Kind::ice));
    }
    CHECK(Sends("Enemy_DungeonBoss_Kotake", Kind::ice));
    CHECK_FALSE(Sends("Enemy_DungeonBoss_Kotake", Kind::fire));
    CHECK(Sends("Enemy_DungeonBoss_Twinrova", Kind::fire));
    CHECK(Sends("Enemy_DungeonBoss_Twinrova", Kind::ice));

    // Koume ours, Kotake the other game's: each places her own.
    const std::string_view bodies[] = {"Enemy_DungeonBoss_Twinrova", "Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Kotake"};
    std::vector reads{read_of("Enemy_DungeonBoss_Koume", "Wait"), read_of("Enemy_DungeonBoss_Kotake", "Fly", true)};
    Judged j = Judge(reads, bodies);
    CHECK((j.fire.living && j.fire.ours && j.ice.living && !j.ice.ours));
    reads[0].life_ours = 0;   // Koume beaten: no fire any more
    j = Judge(reads, bodies);
    CHECK((!j.fire.living && !j.fire.ours && j.ice.living && !j.ice.ours));
    reads = {read_of("Enemy_DungeonBoss_Twinrova", "Fly")};
    j = Judge(reads, bodies);
    CHECK((j.fire.ours && j.ice.ours));
}

TEST_CASE("boss rings: two sisters in two games take turns, a beaten one's ring goes with her") {
    Party p;
    p.in_a.boss = p.in_b.boss = std::uint8_t{7};
    p.in_a.may_be_hurt = p.in_b.may_be_hurt = false;
    p.in_b.targets = p.in_a.targets;
    p.in_a.judged = {Mood::calm, true, true, {true, true}, {true, false}};    // Koume is a's
    p.in_b.judged = {Mood::calm, true, false, {true, false}, {true, true}};   // Kotake is b's
    p.run(kFirstUs + 3 * (kWarnUs + kBurnUs + kPauseUs));
    REQUIRE(p.sent.size() >= 3);
    CHECK(p.sent[0].kind == Kind::fire);
    CHECK(p.sent[1].kind == Kind::ice);
    CHECK(p.sent[2].kind == Kind::fire);
    CHECK(p.a.kind() == p.b.kind());

    Party q;   // the joined Twinrova: one game sends both, in turn
    q.in_a.boss = q.in_b.boss = std::uint8_t{7};
    q.in_a.judged.ice = {true, true};
    q.in_b.judged.ice = {true, false};
    q.in_a.may_be_hurt = q.in_b.may_be_hurt = false;
    q.run(kFirstUs + kWarnUs + kBurnUs + kPauseUs + 200'000);
    REQUIRE(q.sent.size() == 2);
    CHECK(q.sent[0].kind == Kind::fire);
    CHECK(q.sent[1].kind == Kind::ice);
    CHECK(q.b.kind() == Kind::ice);
    // Only fire is left: the ice goes out, and the next one is fire though it was not its turn otherwise.
    q.in_a.judged.ice = q.in_b.judged.ice = {};
    q.run(kAfterCancelUs + kOutUs + 200'000);
    REQUIRE(q.sent.size() == 4);
    CHECK(q.sent[2].what == What::cancelled);
    CHECK(q.sent[2].kind == Kind::ice);
    CHECK(q.sent[3].kind == Kind::fire);

    Party r;   // Twinrova's hearts, the same for ice
    r.in_a.boss = r.in_b.boss = std::uint8_t{7};
    r.in_a.judged = {Mood::calm, true, true, {}, {true, true}};
    r.in_b.judged = {Mood::calm, true, false, {}, {true, false}};
    r.run(kFirstUs + kWarnUs + 1'000'000);
    REQUIRE_FALSE(r.sent.empty());
    CHECK(r.sent[0].kind == Kind::ice);
    CHECK(r.hurt_a == 12);
    CHECK(r.hurt_b == kOthersQuarters);
}

TEST_CASE("boss rings: the sisters' games never wait for each other for good") {
    const auto sisters = [](Party& p) {
        p.in_a.boss = p.in_b.boss = std::uint8_t{7};
        p.in_a.may_be_hurt = p.in_b.may_be_hurt = false;
        p.in_a.judged = {Mood::calm, true, true, {true, true}, {true, false}};    // Koume is a's
        p.in_b.judged = {Mood::calm, true, false, {true, false}, {true, true}};   // Kotake is b's
    };
    // Kotake's game comes back after the first fire ring: it waits for fire, Koume's for ice.
    Party p;
    sisters(p);
    p.to_ring();
    p.run(kWarnUs + kBurnUs + kOutUs + 200'000);
    p.b.Clear();
    // Only short calm moments, each under the wait: they add up.
    for (int i = 0; i < 20; ++i) {
        p.in_a.judged.mood = p.in_b.judged.mood = Mood::busy;
        p.run(500'000);
        p.in_a.judged.mood = p.in_b.judged.mood = Mood::calm;
        p.run(2'000'000);
        if (p.sent.size() > 1) break;
    }
    REQUIRE(p.sent.size() >= 2);
    CHECK(p.sent[1].what == What::place);
    CHECK(p.a.id() == p.b.id());
    CHECK(p.a.kind() == p.b.kind());

    // Koume's game cannot show a ring: Kotake's still come.
    Party q;
    sisters(q);
    q.in_a.shown = false;
    q.run(kFirstUs + kTurnWaitUs - 200'000);
    CHECK(q.sent.empty());   // (fire's turn is waited for first)
    q.run(1'000'000);
    REQUIRE(q.sent.size() == 1);
    CHECK(q.sent[0].kind == Kind::ice);
}

TEST_CASE("boss rings: the warning hurts nobody, then a touch hurts everyone once") {
    Party p;
    p.to_ring();
    CHECK(p.a.look() == Look::warning);
    CHECK(p.b.look() == Look::warning);
    CHECK(p.b.at() == Vec3{0, 70, 0});
    p.run(kWarnUs - 200'000);
    CHECK(p.hurt_a + p.hurt_b == 0);
    p.run(1'000'000);
    CHECK(p.b.look() == Look::burning);
    CHECK(p.hurt_a == 4);   // it stood in it
    CHECK(p.hurt_b == kOthersQuarters);   // it did not
    p.in_b.ours = Vec3{1, 70, 0};
    p.run(kBurnUs - 1'200'000);
    CHECK(p.a.look() == Look::burning);
    p.run(1'000'000);
    CHECK(p.a.look() == Look::going_out);
    p.run(kOutUs);
    CHECK(p.a.look() == Look::none);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == kOthersQuarters);
    CHECK(p.sent.size() == 2);   // the place and one touch, no second ring yet
}

TEST_CASE("boss rings: walking out of it, being down or in a cutscene costs nothing") {
    Party p;
    p.to_ring();
    p.in_a.ours = Vec3{kRadiusM + 0.5f, 70, 0};
    p.run(3'000'000);
    CHECK(p.hurt_a + p.hurt_b == 0);
    p.in_b.may_be_hurt = false;
    p.in_a.ours = Vec3{0, 70, 0};
    p.run(1'000'000);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == 0);
    p.in_b.may_be_hurt = true;   // up again while it still burns: not hurt afterwards
    p.run(500'000);
    CHECK(p.hurt_b == 0);
}

TEST_CASE("boss rings: a touch while he attacks, or just after, costs both players once") {
    for (const bool after : {false, true}) {
        CAPTURE(after);
        Party p;
        p.in_a.ours = Vec3{20, 70, 0};
        p.to_ring();
        p.in_a.judged.mood = p.in_b.judged.mood = Mood::busy;
        p.run(kWarnUs + 1'000'000);
        CHECK(p.a.look() == Look::burning);
        CHECK(p.b.look() == Look::burning);
        CHECK(p.hurt_a + p.hurt_b == 0);   // (nobody in it)
        if (after) p.in_a.judged.mood = p.in_b.judged.mood = Mood::calm;
        p.in_b.ours = Vec3{0, 70, 0};      // the one that does not lead
        p.run(200'000);
        CHECK(p.hurt_a == kOthersQuarters);
        CHECK(p.hurt_b == 4);
        p.in_a.ours = Vec3{0, 70, 0};
        p.run(kBurnUs - 1'000'000);
        CHECK(p.hurt_a == kOthersQuarters);
        CHECK(p.hurt_b == 4);
    }
}

TEST_CASE("boss rings: a touch in an opening, in an unknown move, or within a second after is free") {
    for (const Mood free : {Mood::opening, Mood::unknown}) {
        Party p;
        p.to_ring();
        p.in_a.judged.mood = p.in_b.judged.mood = free;
        p.run(kWarnUs + 1'000'000);   // (a stands in the fire)
        CHECK(p.a.look() == Look::burning);
        CHECK(p.b.look() == Look::burning);
        CHECK(p.sent.size() == 1);
        p.in_a.judged.mood = p.in_b.judged.mood = Mood::busy;
        p.run(kAfterFreeUs - 100'000);
        CHECK(p.hurt_a + p.hurt_b == 0);
        p.run(300'000);
        CHECK(p.hurt_a == 4);
        CHECK(p.hurt_b == kOthersQuarters);
    }
}

TEST_CASE("boss rings: the game that leads says whether another's touch counts") {
    Party p;
    p.in_a.ours = Vec3{20, 70, 0};
    p.to_ring();
    p.run(kWarnUs + 500'000);
    // His opening has begun, and b does not know it yet: b asks, and it costs nobody anything.
    p.in_a.judged.mood = Mood::opening;
    p.in_b.judged.mood = Mood::busy;
    p.in_b.ours = Vec3{0, 70, 0};
    p.run(1'000'000);
    CHECK(p.sent.back().what == What::ask);
    CHECK(p.hurt_a + p.hurt_b == 0);
    // Over for the one that leads, not (or not known) for b: not asked.
    p.in_a.judged.mood = Mood::busy;
    p.in_b.judged.mood = Mood::opening;
    const auto asked = p.sent.size();
    p.run(kAfterFreeUs + 100'000);
    CHECK(p.sent.size() == asked);
    // Over for both: it counts, for both, once.
    p.in_b.judged.mood = Mood::busy;
    p.run(kAfterFreeUs + 200'000);
    CHECK(p.hurt_a == kOthersQuarters);
    CHECK(p.hurt_b == 4);
    CHECK(p.sent.back().what == What::touched);
}

TEST_CASE("boss rings: a cutscene, the option off or its sender gone ends the ring in every game") {
    for (const int how : {0, 1, 2}) {
        CAPTURE(how);
        Party p;
        p.to_ring();
        if (how == 0) p.in_a.cutscene = true;
        if (how == 1) p.in_a.on = false;
        if (how == 2) p.in_a.judged.fire = {};
        p.run(100'000);
        CHECK(p.a.look() == Look::none);
        CHECK(p.b.look() == Look::none);
        CHECK(p.sent.back().what == What::cancelled);
    }
}

TEST_CASE("boss rings: the cause of a mood names its animation and whether it is listed") {
    const std::string_view bodies[] = {"Enemy_DungeonBoss_Koume", "Enemy_DungeonBoss_Kotake"};
    std::vector reads{read_of("Enemy_DungeonBoss_Koume", "Wait"), read_of("Enemy_DungeonBoss_Kotake", "SomeMove")};
    Cause c;
    CHECK(Judge(reads, bodies, &c).mood == Mood::unknown);
    CHECK(c.actor == "Enemy_DungeonBoss_Kotake");
    CHECK(c.animation == "SomeMove");
    CHECK_FALSE(c.listed);
    CHECK_FALSE(c.event);
    reads[0].event = true;
    reads[1].anim_ours = "Fly";
    Judge(reads, bodies, &c);
    CHECK(c.listed);
    CHECK(c.event);
    reads[0].event = false;
    reads[1].anim_ours = "Move_Attack_Charge";
    CHECK(Judge(reads, bodies, &c).mood == Mood::busy);
    CHECK(c.listed);
}

TEST_CASE("boss rings: a call-off that comes a little late starts no fire in the other game") {
    Party p;
    p.to_ring();
    const proto::BossRing off{1, What::cancelled, Kind::fire, p.b.id(), 1, {}};
    In in = p.in_b;
    while (p.b.look() == Look::warning && in.now_us < p.in_b.now_us + kWarnUs + 100'000) {
        in.now_us += 10'000;
        p.b.Step(in);
    }
    CHECK(p.b.look() == Look::warning);   // (the warning is over in the game that leads)
    p.b.Take(off, in.now_us);
    p.b.Step(in);
    CHECK(p.b.look() == Look::none);
}

TEST_CASE("boss rings: none with the option off, unseen, for a player in the air, or before a calm moment") {
    Party off;
    off.in_a.on = false;
    off.run(30'000'000);
    CHECK(off.sent.empty());
    Party unseen;
    unseen.in_a.shown = false;
    unseen.run(30'000'000);
    CHECK(unseen.sent.empty());
    Party air;
    for (int i = 0; i < 400; ++i) {
        air.in_a.targets[0].at[1] += 0.5f;
        air.run(50'000);
    }
    CHECK(air.sent.empty());
    Party other;
    other.in_a.boss = other.in_b.boss = std::uint8_t{0};
    other.run(30'000'000);
    CHECK(other.sent.empty());
}

TEST_CASE("boss rings: a ring whose effect does not run hurts nobody in that game, and its touch does not count") {
    Party neither;
    neither.in_a.seen = neither.in_b.seen = false;
    neither.to_ring();
    neither.run(kWarnUs + kBurnUs);
    CHECK(neither.hurt_a == 0);
    CHECK(neither.hurt_b == 0);
    CHECK(neither.sent.size() == 1);
    Party one;   // (the game that sees it still has its fire)
    one.in_b.seen = false;
    one.to_ring();
    one.run(kWarnUs + kBurnUs);
    CHECK(one.hurt_a == QuartersOf(1));
    CHECK(one.hurt_b == 0);
}

TEST_CASE("boss rings: a warning that was seen does not make a burn that is not seen hurt") {
    for (const bool ice : {false, true}) {
        const std::string warning(ice ? CoopSpawn::kIceRingWarning : CoopSpawn::kFireRingWarning);
        const std::string burning(ice ? CoopSpawn::kIceRingBurning : CoopSpawn::kFireRingBurning);
        for (const bool burn_runs : {false, true}) {
            Party p;
            p.in_b.ours = p.in_a.ours;  // (both stand in it)
            p.to_ring();
            // As the glue asks each frame; the effects run as long as their looks are up.
            const std::uint64_t from = 10'000'000ull * (1 + ice * 2 + burn_runs);  // (long past for the tests after this one)
            for (std::uint64_t t = 0; t < kWarnUs + kBurnUs; t += 50'000) {
                if (p.a.look() == Look::warning) CoopSpawn::NoteFieldSeen(warning, from + t);
                if (p.a.look() == Look::burning && burn_runs) CoopSpawn::NoteFieldSeen(burning, from + t);
                p.in_a.seen = p.in_b.seen = CoopSpawn::RingBurnSeen(ice, from + t);
                p.run(50'000);
            }
            CHECK((p.hurt_a != 0) == burn_runs);
            CHECK((p.hurt_b != 0) == burn_runs);
            if (!burn_runs) CHECK(p.sent.size() == 1);  // (only the ring itself: no ask)
        }
    }
}

TEST_CASE("boss rings: a hand-over keeps the ring, a joiner is not hurt by it, a wipe forgets it") {
    Party p;
    p.to_ring();
    std::swap(p.in_a.judged, p.in_b.judged);   // the other game owns him now
    p.run(kWarnUs + 1'000'000);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == kOthersQuarters);
    Rings joiner;
    In in = p.in_b;
    joiner.Step(in);
    joiner.Take({1, What::touched, Kind::fire, p.a.id(), 1, {}}, in.now_us);
    CHECK(joiner.Step(in).hurt_quarters == 0);
    CHECK(joiner.look() == Look::none);
    p.in_a.boss.reset();
    p.run(50'000);
    CHECK(p.a.look() == Look::none);
    p.in_a.boss = std::uint8_t{1};
    p.run(2'000'000);
    CHECK(p.hurt_a == 4);
    // Two games that started one each end with the same ring.
    Rings x, y;
    In ix = p.in_a;
    x.Step(ix);
    y.Step(ix);
    const proto::BossRing first{1, What::place, Kind::fire, 10, 1, {1, 70, 1}}, second{2, What::place, Kind::fire, 11, 1, {5, 70, 5}};
    x.Take(first, ix.now_us);
    x.Take(second, ix.now_us);
    y.Take(second, ix.now_us);
    y.Take(first, ix.now_us);
    CHECK(x.id() == 10);
    CHECK(y.id() == 10);
}

TEST_CASE("boss rings: a wipe and Try Again ends the option's fight, and the next try asks anew") {
    CoopEnhance::Fights fights;
    Attempt attempt;
    const auto start = [](const CoopEnhance::Key& k, bool on, std::uint8_t players) {
        return proto::EnhanceFight{k.kind, k.id, proto::EnhanceState::start, on, players};
    };
    // A boss room: by our Link's visit. Two players wipe, one tries again alone.
    const CoopEnhance::Key room{CoopEnhance::Kind::boss_room, 4};
    CHECK_FALSE(attempt.Over(6));
    attempt.Asked(room, 7);
    fights.Ask(room, 2, true);
    fights.Answer(start(room, true, 2));
    fights.Hurt(room);
    fights.TakeOut();
    CHECK_FALSE(attempt.Over(7));
    const auto over = attempt.Over(8);
    REQUIRE(over == room);
    CHECK_FALSE(attempt.Over(8));
    fights.End(*over);
    CHECK_FALSE(fights.Ask(room, 1, true).on);
    const auto out = fights.TakeOut();
    REQUIRE(out.size() == 2);
    CHECK(out[0].state == proto::EnhanceState::over);
    CHECK(out[1].state == proto::EnhanceState::start);
    fights.Answer(start(room, false, 1));
    CHECK_FALSE(fights.Ask(room, 1, true).on);

    // Ganon has no boss room: by his bodies.
    const CoopEnhance::Key ganon{CoopEnhance::Kind::enemy, 99};
    const std::vector<std::string_view> bodies{"Enemy_DungeonBoss_Ganon", "Enemy_DungeonBoss_Ganon_SecondHalfBattle"};
    std::uint64_t now = kStart;
    const auto walk = [&](std::string_view body, std::uint64_t key) {
        auto r = read_of(std::string(body), "Wait");
        r.key = key;
        attempt.Walk(std::vector{r}, bodies, now += 100'000);
        return attempt.Over(8).has_value();
    };
    attempt.Asked(ganon, 8);
    CHECK_FALSE(walk(bodies[0], 1));
    CHECK_FALSE(walk(bodies[0], 1));
    now += 5'000'000;
    CHECK_FALSE(walk(bodies[1], 2));   // his second half: the same fight
    CHECK(walk(bodies[0], 3));         // Try Again
    attempt.Asked(ganon, 8);
    CHECK_FALSE(walk(bodies[1], 4));
    now += 5'000'000;
    CHECK(walk(bodies[1], 4));         // Try Again, at the same address
}

TEST_CASE("boss rings: a game whose own fight has no multiplayer changes shows no ring and is not hurt by another's") {
    Party p;
    p.in_b.on = false;
    p.in_b.ours = Vec3{0, 70, 0};   // (both stand in it)
    p.to_ring();
    p.run(kWarnUs + kBurnUs);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == 0);
    CHECK(p.b.look() == Look::none);
    for (const auto& m : p.sent) CHECK(m.what != What::cancelled);
}

TEST_CASE("boss rings: a call-off newer than the step's clock still lets the flames go out") {
    Party p;
    p.to_ring();
    p.run(kWarnUs + 1'000'000);
    REQUIRE(p.b.look() == Look::burning);
    const proto::BossRing off{1, What::cancelled, p.sent[0].kind, p.sent[0].id, 1, p.sent[0].at};
    p.b.Take(off, p.in_b.now_us + 3'000);   // (the network thread, between the frame's clock and its step)
    p.b.Step(p.in_b);
    CHECK(p.b.look() == Look::going_out);
    p.in_b.now_us += 3'000 + kOutUs;
    p.b.Step(p.in_b);
    CHECK(p.b.look() == Look::none);
}

TEST_CASE("boss rings: a Villain gets no ring and is not hurt by one") {
    In in;
    in.may_be_hurt = true;
    in.targets = {{1, {}}, {2, {}}, {3, {}}};
    const auto two = [](std::uint8_t n) { return n == 2; };
    LeaveOutVillains(in, 1, false, two);
    CHECK(in.may_be_hurt);
    REQUIRE(in.targets.size() == 2);
    CHECK((in.targets[0].player == 1 && in.targets[1].player == 3));
    LeaveOutVillains(in, 1, true, two);   // we are one
    CHECK_FALSE(in.may_be_hurt);
    REQUIRE(in.targets.size() == 1);
    CHECK(in.targets[0].player == 3);
}

TEST_CASE("boss rings: a touch waits for our own ring to burn, and costs once") {
    for (const bool lead_late : {true, false}) {
        CAPTURE(lead_late);
        Party p;   // one stands in the ring, the other is away and its ring has not lit yet
        (lead_late ? p.in_b : p.in_a).ours = Vec3{0, 70, 0};
        (lead_late ? p.in_a : p.in_b).ours = Vec3{30, 70, 0};
        (lead_late ? p.in_a : p.in_b).seen = false;
        p.to_ring();
        p.run(kWarnUs + 1'000'000);
        CHECK((lead_late ? p.hurt_b : p.hurt_a) == 4);
        CHECK((lead_late ? p.hurt_a : p.hurt_b) == 0);
        (lead_late ? p.in_a : p.in_b).seen = true;
        p.run(kBurnUs);
        CHECK(p.hurt_a == (lead_late ? kOthersQuarters : 4));
        CHECK(p.hurt_b == (lead_late ? 4 : kOthersQuarters));
    }
    Party off;   // called off before ours was ever seen: nothing for us, also not later
    off.in_b.seen = false;
    off.to_ring();
    off.run(kWarnUs + 1'000'000);
    CHECK(off.hurt_a == 4);
    off.in_a.cutscene = off.in_b.cutscene = true;
    off.run(kOutUs + 200'000);
    off.in_b.seen = true;
    off.run(1'000'000);
    CHECK(off.hurt_b == 0);
}

namespace {
// Ganon's fight, its two players far apart so that three rings find room.
struct Ganon : Party {
    Ganon() {
        in_a.boss = in_b.boss = std::uint8_t{9};
        in_a.ours = Vec3{-30, 70, 0};   // (both out of every ring till a test puts them in one)
        in_b.ours = Vec3{60, 70, 0};
        in_a.targets = in_b.targets = {{1, {0, 70, 0}}, {2, {20, 70, 0}}};
    }
    void until_rings(std::size_t n) {
        for (int i = 0; i < 2000 && a.views().size() < n; ++i) run(50'000);
        REQUIRE(a.views().size() >= n);
    }
};
}  // namespace

TEST_CASE("boss rings, Ganon: at most three at once, 5 s or more between two, never one over another") {
    Ganon p;
    std::vector<std::uint64_t> placed;
    std::set<std::uint32_t> ids;
    std::size_t most = 0, seen = 0;
    for (int i = 0; i < 2400; ++i) {   // two minutes
        p.run(50'000);
        for (; seen < p.sent.size(); ++seen) {
            // (a long ring's place is told again: only its first one is a new ring)
            if (p.sent[seen].what == What::place && ids.insert(p.sent[seen].id).second) placed.push_back(p.in_a.now_us);
        }
        const auto views = p.a.views();
        std::vector<Vec3> live;
        for (const auto& v : views) {
            if (v.look == Look::warning || v.look == Look::burning) live.push_back(v.at);
        }
        most = std::max(most, live.size());
        for (std::size_t x = 0; x < live.size(); ++x) {
            for (std::size_t y = x + 1; y < live.size(); ++y) {
                REQUIRE(std::hypot(live[x][0] - live[y][0], live[x][2] - live[y][2]) >= 2.0f * kRadiusM);
            }
        }
        REQUIRE(p.b.views().size() == views.size());
    }
    CHECK(most == 3);
    REQUIRE(placed.size() >= 6);
    for (std::size_t i = 1; i < placed.size(); ++i) CHECK(placed[i] - placed[i - 1] >= 5'000'000);
}

TEST_CASE("boss rings, Ganon: who stands in a ring loses hearts once in 3 s, over all rings, the others half a heart") {
    for (const bool both : {false, true}) {
        CAPTURE(both);
        Ganon p;
        p.until_rings(2);
        const auto views = p.a.views();
        p.run(kWarnUs + 500'000);
        p.in_b.ours = views[0].at;                 // the game that does not lead stands in the first ring
        if (both) p.in_a.ours = views[1].at;       // the leading one in the second
        std::vector<std::uint64_t> at_b;
        for (int i = 0; i < 180; ++i) {            // 9 s
            const int before = p.hurt_b;
            p.run(50'000);
            if (p.hurt_b != before) {
                at_b.push_back(p.in_b.now_us);
                CHECK(p.hurt_b - before == 16);
            }
        }
        CHECK(at_b.size() >= 2);
        CHECK(at_b.size() <= 3);
        for (std::size_t i = 1; i < at_b.size(); ++i) CHECK(at_b[i] - at_b[i - 1] >= kHurtEveryUs);
        if (both) {
            CHECK(p.hurt_a >= 32);
            CHECK(p.hurt_a <= 48);
        } else {
            CHECK(p.hurt_a == static_cast<int>(at_b.size()) * kOthersQuarters);
        }
    }
}

TEST_CASE("boss rings, Ganon: a new owner keeps the 5 s, and a player not told of a ring yet has no part in it") {
    Ganon p;
    p.until_rings(1);
    const std::uint64_t first = p.in_a.now_us;
    std::swap(p.in_a.judged, p.in_b.judged);   // the other game owns him now
    p.until_rings(2);
    CHECK(p.in_a.now_us - first >= 5'000'000);
    Rings joiner;
    In in = p.in_b;
    in.ours = p.a.views()[0].at;
    joiner.Step(in);
    joiner.Take({1, What::touched, Kind::fire, p.a.views()[0].id, 9, {}}, in.now_us);
    CHECK(joiner.Step(in).hurt_quarters == 0);
    CHECK(joiner.views().empty());
}

TEST_CASE("boss rings, Ganon: a player who comes in while rings burn is shown them, pays for them, and they end together") {
    Ganon p;
    p.until_rings(1);
    const auto ring = p.a.views()[0];
    p.run(kWarnUs + 1'000'000);
    REQUIRE(p.a.look() == Look::burning);
    Rings joiner;
    In in = p.in_b;
    in.ours = ring.at;
    int hurt = 0;
    std::uint64_t shown_us = 0, burns_us = 0, paid_us = 0, gone_a = 0, gone_joiner = 0;
    const std::uint64_t from = p.in_a.now_us;
    joiner.Step(in);
    CHECK(joiner.views().empty());
    const auto look_of = [&ring](const Rings& r) {
        for (const auto& v : r.views()) {
            if (v.id == ring.id) return v.look;
        }
        return Look::none;
    };
    for (std::size_t told = p.sent.size(); gone_joiner == 0 && p.in_a.now_us < from + 40'000'000;) {
        p.run(50'000);
        in.now_us = p.in_a.now_us;
        for (; told < p.sent.size(); ++told) joiner.Take(p.sent[told], in.now_us);
        const Out out = joiner.Step(in);
        for (const auto& m : out.send) {
            p.a.Take(m, p.in_a.now_us);
            p.b.Take(m, p.in_b.now_us);
        }
        hurt += out.hurt_quarters;
        const Look look = look_of(joiner);
        if (shown_us == 0 && look != Look::none) {
            shown_us = in.now_us;
            CHECK(look == Look::warning);   // (nobody is burnt by a fire that was not there a moment ago)
        }
        if (burns_us == 0 && look == Look::burning) burns_us = in.now_us;
        if (paid_us == 0 && hurt != 0) paid_us = in.now_us;
        const auto over = [](Look l) { return l == Look::none || l == Look::going_out; };
        if (gone_a == 0 && over(look_of(p.a))) gone_a = in.now_us;
        if (burns_us != 0 && over(look)) gone_joiner = in.now_us;
    }
    REQUIRE(shown_us != 0);
    CHECK(shown_us - from <= kTellAgainUs);
    REQUIRE(burns_us != 0);
    REQUIRE(paid_us != 0);
    CHECK(paid_us >= burns_us);
    CHECK(hurt >= QuartersOf(9));
    REQUIRE(gone_a != 0);
    REQUIRE(gone_joiner != 0);
    CHECK(gone_joiner - gone_a <= 200'000);
}

TEST_CASE("boss rings: a short ring is told once") {
    Party p;
    p.in_a.may_be_hurt = p.in_b.may_be_hurt = false;
    p.to_ring();
    p.run(kWarnUs + kBurnUs + kOutUs + 500'000);
    CHECK(std::ranges::count(p.sent, What::place, &proto::BossRing::what) == 1);
    CHECK(std::ranges::count(p.sent, What::cancelled, &proto::BossRing::what) == 0);
}

TEST_CASE("boss rings, Ganon: the flames are seen ring by ring") {
    const std::string key(CoopSpawn::kFireRingBurning);
    CoopSpawn::NoteFieldSeen(key, 900'000'000, Vec3{40, 70, 0});
    CHECK(CoopSpawn::RingBurnSeen(false, 900'000'000, Vec3{40, 70, 0}));
    CHECK_FALSE(CoopSpawn::RingBurnSeen(false, 900'000'000, Vec3{52, 70, 0}));
}
