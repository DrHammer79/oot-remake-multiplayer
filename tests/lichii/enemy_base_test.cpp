// SPDX-License-Identifier: GPL-3.0-or-later
// design-enhanced-enemies-shared 5: a seed's custom enemy (Enemy_C_...) in our shot, turn and part tables, by its base
// (lichii/hook/coop_enemy_base.h).
#include <doctest/doctest.h>

#include <map>
#include <string>
#include <vector>

#include "coop_boss_aim.h"
#include "coop_boss_mirror.h"
#include "coop_brain_state.h"
#include "coop_enemy_base.h"
#include "coop_enemy_shots.h"
#include "coop_objects_sync.h"

namespace proto = coop::protocol;
namespace eb = CoopEnemyBase;

namespace {
struct Bases {
    explicit Bases(eb::Map map) { eb::Set(std::move(map)); }
    ~Bases() { eb::Set({}); }
};
const eb::Map kSeed{{"Enemy_C_BigOcto", "Enemy_MiddleBoss_BigOcto"},
                    {"Enemy_C_BongoHand", "Enemy_DungeonBoss_BongoBongo_RightHand"},
                    {"Enemy_C_DarkLink", "Enemy_MiddleBoss_DarkLink"},
                    {"Enemy_C_Dinolfos", "Enemy_Dinolfos"},
                    {"Enemy_C_Dodongo", "Enemy_Dodongo"},
                    {"Enemy_C_LeeverGiant", "Enemy_Leever_Big"},
                    {"Enemy_C_MiddleBossLizalfos", "Enemy_MiddleBoss_Lizalfos"},
                    {"Enemy_C_MoblinClub", "Enemy_Moblin_Club"},
                    {"Enemy_C_Wave", "Enemy_MoblinClub_ShockWave"},
                    {"Enemy_C_Anubis", "Enemy_Anubis"}};
proto::ObjectId Id(std::uint64_t value) {
    proto::ObjectId id;
    id.value = value;
    return id;
}
}  // namespace

TEST_CASE("enemy base: the kit's list") {
    const eb::Map map = eb::Parse("coop-enemy-bases 1\r\nkey 00\nbase Enemy_C_A Enemy_Moblin\nbase Enemy_X Enemy_Y\n"
                                  "base Enemy_C_B Obj_Stone\nbase Enemy_C_D Enemy_C_A\nbase Enemy_C_E\nother\n");
    CHECK(map == eb::Map{{"Enemy_C_A", "Enemy_Moblin"}});
    CHECK(eb::Parse("coop-enemy-bases 2\nbase Enemy_C_A Enemy_Moblin\n").empty());
    CHECK(eb::Parse("").empty());
    CHECK(eb::Load("") == 0);
    CHECK(eb::Load("no such file") == 0);
    CHECK(eb::Of("Enemy_C_A") == "Enemy_C_A");
    const Bases bases(map);
    CHECK(eb::Of("Enemy_C_A") == "Enemy_Moblin");
    CHECK(eb::Of("Enemy_C_Z") == "Enemy_C_Z");
    CHECK(eb::Of("Enemy_Moblin") == "Enemy_Moblin");
    CHECK_FALSE(eb::Known("Enemy_Moblin"));
}

TEST_CASE("enemy base: with no base known a custom enemy goes by its own name, as before") {
    for (const auto& [name, base] : kSeed) {
        CAPTURE(name);
        CHECK_FALSE(CoopObjects::IsBossOrPart(name));
        CHECK_FALSE(CoopObjects::TurnsAsEnemy(name));
        CHECK_FALSE(CoopObjects::KeepsTarget(name));
        CHECK(CoopObjects::PackFamily(name).empty());
        CHECK_FALSE(CoopBossAim::Steered(name, true));
        CHECK_FALSE(CoopBossMirror::MirrorsOwnLink(name));
        CHECK(CoopObjects::IsRunTimeSpawn(name));
    }
}

TEST_CASE("enemy base: shots") {
    using CoopEnemyShots::Owner;
    using CoopEnemyShots::Verdict;
    const std::vector<CoopEnemyShots::Shooter> theirs{{"Enemy_C_Dodongo", {0, 0, 0}, Owner::theirs, 1}};
    CHECK(CoopEnemyShots::Decide("Dodongo_Bullet_Fire", {1, 0, 0}, theirs) == Verdict::keep);
    const Bases bases(kSeed);
    CHECK(CoopEnemyShots::Decide("Octorok_Bullet", {1, 0, 0}, theirs) == Verdict::keep);  // not its shot
    const std::vector<CoopEnemyShots::Shooter> club{{"Enemy_C_MoblinClub", {0, 0, 0}, Owner::ours, 1},
                                                    {"Enemy_C_Wave", {1, 0, 0}, Owner::theirs, 2}};
    // (split and shared shots are the tables' own say; the maker is what the base gives)
    for (const char* shot : {"Dodongo_Bullet_Fire", "SkullKid_Bullet", "PoeHyrule_Bullet_Fire"}) {
        CAPTURE(shot);
        const std::string maker(CoopEnemyShots::MakersOf(shot).front());
        eb::Map one{{"Enemy_C_Maker", maker}};
        const Bases other(one);
        const std::vector<CoopEnemyShots::Shooter> stock{{maker, {0, 0, 0}, Owner::theirs, 1}};
        const std::vector<CoopEnemyShots::Shooter> custom{{"Enemy_C_Maker", {0, 0, 0}, Owner::theirs, 1}};
        CHECK(CoopEnemyShots::Decide(shot, {1, 0, 0}, custom) == CoopEnemyShots::Decide(shot, {1, 0, 0}, stock));
    }
    eb::Set(kSeed);
    // A copy of the shock wave is a shot, never a maker.
    CHECK(CoopEnemyShots::Decide("Enemy_MoblinClub_ShockWave", {1, 0, 0}, club) ==
          CoopEnemyShots::Decide("Enemy_MoblinClub_ShockWave", {1, 0, 0},
                                 std::vector<CoopEnemyShots::Shooter>{{"Enemy_Moblin_Club", {0, 0, 0}, Owner::ours, 1}}));
}

TEST_CASE("enemy base: turns and the boss tables") {
    const Bases bases(kSeed);
    CHECK(CoopObjects::TurnsAsEnemy("Enemy_C_MoblinClub"));
    CHECK(CoopObjects::TurnsAsEnemy("Enemy_C_Dinolfos"));
    CHECK_FALSE(CoopObjects::TurnsAsEnemy("Enemy_C_Dodongo"));
    CHECK(CoopObjects::KeepsTarget("Enemy_C_Anubis"));
    CHECK(CoopObjects::IsBoss("Enemy_C_BigOcto"));
    CHECK(CoopBossAim::Steered("Enemy_C_BigOcto", true));
    CHECK_FALSE(CoopBossAim::Steered("Enemy_C_BigOcto", false));
    CHECK(CoopBossAim::NotSteeredWhy("Enemy_C_DarkLink"));
    CHECK(CoopBossMirror::MirrorsOwnLink("Enemy_C_DarkLink"));
    CHECK(CoopBrainState::KeysOf("Enemy_C_MiddleBossLizalfos").size() ==
          CoopBrainState::KeysOf("Enemy_MiddleBoss_Lizalfos").size());
    // One of a boss's parts, placed on its own: a plain enemy, as before.
    CHECK_FALSE(CoopObjects::IsBossOrPart("Enemy_C_BongoHand"));
    CHECK_FALSE(CoopObjects::IsBossPart("Enemy_C_BongoHand"));
    CHECK(CoopObjects::PartOf("Enemy_C_BongoHand") == nullptr);
    // Not the boss of a boss room, and one made at run time is still a spawn.
    CHECK_FALSE(CoopObjects::InBossRoomTable("Enemy_C_BigOcto"));
    CHECK(CoopObjects::IsRunTimeSpawn("Enemy_C_BigOcto"));
}

TEST_CASE("enemy base: the parts a custom enemy makes follow it") {
    const std::vector<CoopObjects::GroupInput> octo{{Id(1), "Enemy_C_BigOcto", {0, 0, 0}},
                                                    {Id(2), "Enemy_MiddleBoss_BigOcto_Attention", {1, 0, 0}}};
    const std::vector<CoopObjects::GroupInput> leever{{Id(1), "Enemy_C_LeeverGiant", {0, 0, 0}},
                                                      {Id(2), "Enemy_Leever", {5, 0, 0}}};
    CHECK(CoopObjects::GroupsOf(octo, {}).empty());
    CHECK(CoopObjects::GroupsOf(leever, {}).empty());
    const Bases bases(kSeed);
    const auto g = CoopObjects::GroupsOf(octo, {});
    REQUIRE(g.size() == 2);
    CHECK(g[0] == proto::ObjectGroupEntry{Id(1), Id(1), proto::object_group::boss});
    CHECK(g[1] == proto::ObjectGroupEntry{Id(2), Id(1), proto::object_group::boss});
    const auto l = CoopObjects::GroupsOf(leever, {});
    REQUIRE(l.size() == 1);
    CHECK(l[0] == proto::ObjectGroupEntry{Id(2), Id(1), 0});
    CHECK(CoopObjects::OrdersPartIndex("Enemy_C_BigOcto", "Enemy_MiddleBoss_BigOcto_Attention") ==
          CoopObjects::OrdersPartIndex("Enemy_MiddleBoss_BigOcto", "Enemy_MiddleBoss_BigOcto_Attention"));
    // The mid-boss pair: near each other one group, across the map each its own (placed anywhere, not in one arena).
    for (const float x : {10.0f, 200.0f}) {
        CAPTURE(x);
        const std::vector<CoopObjects::GroupInput> pair{{Id(1), "Enemy_C_MiddleBossLizalfos", {0, 0, 0}},
                                                        {Id(2), "Enemy_C_MiddleBossLizalfos", {x, 0, 0}}};
        const auto p = CoopObjects::GroupsOf(pair, {});
        REQUIRE(p.size() == 2);
        CHECK(p[1].root == (x < 25.0f ? Id(1) : Id(2)));
    }
}
