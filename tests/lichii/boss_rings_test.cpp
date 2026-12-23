// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss.h"
#include "coop_boss_rings.h"

#include <doctest/doctest.h>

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
        in_a.on = in_b.on = in_a.may_be_hurt = in_b.may_be_hurt = in_a.shown = in_b.shown = true;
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

TEST_CASE("boss rings: calm only in the known quiet animations, an unknown one is busy") {
    CHECK(MoodOf("Enemy_DungeonBoss_Dodongo", "Walk_Loop") == Mood::calm);
    CHECK(MoodOf("Enemy_DungeonBoss_Dodongo", "Inhale_Start") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Dodongo", "Rolling_End_Turn") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Volvagia", "InGroundWait") == Mood::calm);
    CHECK(MoodOf("Enemy_DungeonBoss_Volvagia", "Wait") == Mood::busy);   // the hammer opening
    CHECK(MoodOf("Enemy_DungeonBoss_Volvagia", "Fly_WaitAppear_L") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Koume", "Move_Lp") == Mood::calm);
    CHECK(MoodOf("Enemy_DungeonBoss_Koume", "Move_tired_Lp") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Twinrova", "Fly_AfterRush") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Ganon", "Walk_Lp_L30") == Mood::calm);
    CHECK(MoodOf("Enemy_DungeonBoss_Ganon", "Run_Lp") == Mood::between);
    CHECK(MoodOf("Enemy_DungeonBoss_Ganon_SecondHalfBattle", "SecondHalfBattle_Wait") == Mood::calm);
    CHECK(MoodOf("Enemy_DungeonBoss_Ganon", "Attack_Slash") == Mood::busy);
    CHECK(MoodOf("Enemy_DungeonBoss_Gohma", "Wait") == Mood::busy);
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
    reads[1].attacking = false;
    reads[1].event = true;
    CHECK(Judge(reads, bodies).mood == Mood::busy);
    reads[1].dead = true;
    CHECK(Judge(reads, bodies).mood == Mood::busy);   // nobody left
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
    CHECK(r.hurt_b == 12);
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
    CHECK(p.hurt_b == 4);   // it did not
    p.in_b.ours = Vec3{1, 70, 0};
    p.run(kBurnUs - 1'200'000);
    CHECK(p.a.look() == Look::burning);
    p.run(1'000'000);
    CHECK(p.a.look() == Look::going_out);
    p.run(kOutUs);
    CHECK(p.a.look() == Look::none);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == 4);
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

TEST_CASE("boss rings: an attack puts the ring out in every game, a turn does not") {
    Party p;
    p.to_ring();
    p.in_a.judged.mood = Mood::between;
    p.run(500'000);
    CHECK(p.a.look() == Look::warning);
    p.in_a.judged.mood = Mood::busy;
    p.run(100'000);
    CHECK(p.a.look() == Look::none);
    CHECK(p.b.look() == Look::none);
    CHECK(p.sent.back().what == What::cancelled);
    p.run(5'000'000);
    CHECK(p.hurt_a + p.hurt_b == 0);
    CHECK(p.sent.size() == 2);   // nothing while he is busy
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

TEST_CASE("boss rings: a hand-over keeps the ring, a joiner is not hurt by it, a wipe forgets it") {
    Party p;
    p.to_ring();
    std::swap(p.in_a.judged, p.in_b.judged);   // the other game owns him now
    p.run(kWarnUs + 1'000'000);
    CHECK(p.hurt_a == 4);
    CHECK(p.hurt_b == 4);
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
