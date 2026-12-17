// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-event-flag-0142: the boss ask rules (coop_boss_ask.h).
#include <doctest/doctest.h>

#include <vector>

#include "coop_boss_ask.h"
#include "coop_rogue_boss.h"

using CoopBossAsk::Book;
using CoopBossAsk::Boss;
using CoopBossAsk::Verdict;

namespace {
constexpr std::uint64_t kS = 1'000'000;
constexpr std::uint64_t kGohma = 0x1000;
const char* kDie = "Work/Event/EventSetting/InsideTheDekuTree_BossDie.engine__event__EventSettingParam.gyml";
}  // namespace

TEST_CASE("boss ask P1: a copy's death request waits for its owner's ask, then passes for 10 s") {
    Book b;
    const std::vector<Boss> bosses{{kGohma, "Enemy_DungeonBoss_Gohma", true}};
    b.Publish(bosses);
    CHECK(b.Gate(kDie, 1 * kS) == Verdict::hold);
    CHECK(b.Gate("InsideTheDekuTree_BossDie", 2 * kS) == Verdict::hold);  // the bare setting name too
    b.MarkIn(kGohma, 1, 3 * kS);
    CHECK(b.Gate(kDie, 3 * kS) == Verdict::owner_asked);
    CHECK(b.Gate(kDie, 3 * kS + CoopBossAsk::kOwnerAskUs - 1) == Verdict::owner_asked);
    CHECK(b.Gate(kDie, 3 * kS + CoopBossAsk::kOwnerAskUs) == Verdict::hold);
    // The same mark again is not a new ask; a new seq is.
    b.MarkIn(kGohma, 1, 20 * kS);
    CHECK(b.Gate(kDie, 20 * kS) == Verdict::hold);
    b.MarkIn(kGohma, 2, 21 * kS);
    CHECK(b.Gate(kDie, 21 * kS) == Verdict::owner_asked);
    CHECK_FALSE(b.TakeLines().empty());
}

TEST_CASE("boss ask P1: never stuck, never another request, ours passes, no copy passes") {
    Book b;
    std::vector<Boss> bosses{{kGohma, "Enemy_DungeonBoss_Gohma", true}};
    b.Publish(bosses);
    CHECK(b.Gate(kDie, 1 * kS) == Verdict::hold);
    CHECK(b.Gate(kDie, 1 * kS + CoopBossAsk::kHoldMaxUs - 1) == Verdict::hold);
    CHECK(b.Gate(kDie, 1 * kS + CoopBossAsk::kHoldMaxUs) == Verdict::held_too_long);
    // A door, a story scene, another boss's scene: untouched.
    CHECK(b.Gate("InsideTheDekuTree_BossRoomDoor", 2 * kS) == Verdict::pass);
    CHECK(b.Gate("Get_StoneOfFire_DefeatBoss", 2 * kS) == Verdict::pass);
    // Ours: the game's own ask.
    bosses[0].copy = false;
    b.Publish(bosses);
    CHECK(b.Gate(kDie, 3 * kS) == Verdict::pass);
    // No boss here (Solo, or the copy gone).
    b.Publish({});
    CHECK(b.Gate(kDie, 4 * kS) == Verdict::pass);
}

TEST_CASE("boss ask P1: our scene glue's own ask of a death another game started passes for 30 s") {
    Book b;
    const std::vector<Boss> bosses{{kGohma, "Enemy_DungeonBoss_Gohma", true}};
    b.Publish(bosses);
    b.Allow("InsideTheDekuTree_BossDie", 5 * kS);
    CHECK(b.Gate(kDie, 5 * kS) == Verdict::glue_asked);
    CHECK(b.Gate(kDie, 5 * kS + CoopBossAsk::kGlueAskUs - 1) == Verdict::glue_asked);
    CHECK(b.Gate(kDie, 5 * kS + CoopBossAsk::kGlueAskUs) == Verdict::hold);
    CHECK(b.Gate("InsideTheDekuTree_BossAppear", 6 * kS) == Verdict::hold);  // another scene: not allowed
}

TEST_CASE("boss ask P2/P3: the sisters' merge, Ganon's bind and Gohma's appear are boss-asked too") {
    Book b;
    const std::vector<Boss> bosses{{1, "Enemy_DungeonBoss_Kotake", true}, {2, "Enemy_DungeonBoss_Ganon_SecondHalfBattle", true},
                                   {3, "Enemy_DungeonBoss_Gohma", true}};
    b.Publish(bosses);
    CHECK(b.Gate("SageOfSpirit_BossChange", kS) == Verdict::hold);
    CHECK(b.Gate("InsideGanonCastle_Dungeon_BossBind0", kS) == Verdict::hold);
    CHECK(b.Gate("InsideTheDekuTree_BossAppear", kS) == Verdict::hold);
    b.MarkIn(1, 1, 2 * kS);
    CHECK(b.Gate("SageOfSpirit_BossChange", 2 * kS) == Verdict::owner_asked);
    CHECK(b.Gate("InsideGanonCastle_Dungeon_BossBind0", 2 * kS) == Verdict::hold);
}

TEST_CASE("boss ask P1: the copy's flag is set once, 1.5 s after its owner's ask, unless it rose itself") {
    Book b;
    const std::vector<Boss> bosses{{kGohma, "Enemy_DungeonBoss_Gohma", true}, {0x2000, "Enemy_DungeonBoss_Dodongo", true}};
    b.Publish(bosses);
    b.MarkIn(kGohma, 1, 10 * kS);
    b.MarkIn(0x2000, 1, 10 * kS);
    b.CopyRose(0x2000, 10 * kS + 200'000);  // King Dodongo's copy asked on its own
    CHECK(b.Due(10 * kS + CoopBossAsk::kForceAfterUs - 1).empty());
    const auto due = b.Due(10 * kS + CoopBossAsk::kForceAfterUs);
    REQUIRE(due.size() == 1);
    CHECK(due[0].key == kGohma);
    CHECK(b.Due(12 * kS).empty());  // once per ask
    b.MarkIn(kGohma, 2, 30 * kS);
    CHECK(b.Due(30 * kS + CoopBossAsk::kForceAfterUs).size() == 1);
    // Past the owner's window: nothing.
    b.MarkIn(kGohma, 3, 50 * kS);
    CHECK(b.Due(50 * kS + CoopBossAsk::kOwnerAskUs).empty());
}

TEST_CASE("boss ask P1: the owner's mark rides the samples for 10 s, fresh once per rise") {
    Book b;
    const std::vector<Boss> bosses{{kGohma, "Enemy_DungeonBoss_Gohma", false}};
    b.Publish(bosses);
    bool fresh = false;
    CHECK_FALSE(b.OutFor(kGohma, kS, &fresh));
    b.OwnerRose(kGohma, 2 * kS);
    CHECK(b.OutFor(kGohma, 2 * kS, &fresh) == std::optional<std::uint32_t>(1));
    CHECK(fresh);
    CHECK(b.OutFor(kGohma, 3 * kS, &fresh) == std::optional<std::uint32_t>(1));
    CHECK_FALSE(fresh);
    CHECK_FALSE(b.OutFor(kGohma, 2 * kS + CoopBossAsk::kMarkUs, &fresh));
    b.OwnerRose(kGohma, 20 * kS);
    CHECK(b.OutFor(kGohma, 20 * kS, &fresh) == std::optional<std::uint32_t>(2));
    CHECK(fresh);
    // A boss gone from the walk is forgotten.
    b.Publish({});
    CHECK_FALSE(b.OutFor(kGohma, 20 * kS, &fresh));
}

TEST_CASE("boss ask: a new owner's first ask is new, and an owner's count never restarts") {
    // review-0144-ay: each owner game counts its own asks from 1; after a hand-over (owner down, away, left) the new
    // owner's seq 1 equals the copy's last seq from the old owner and was taken as "the same mark again": lost.
    Book b;
    const std::vector<Boss> copy{{kGohma, "Enemy_DungeonBoss_Gohma", true}};
    b.Publish(copy);
    b.MarkIn(kGohma, 1, 3 * kS, 1);
    CHECK(b.Gate(kDie, 3 * kS) == Verdict::owner_asked);
    b.MarkIn(kGohma, 1, 20 * kS, 3);  // player 3's game owns her now: its own first ask
    CHECK(b.Gate(kDie, 20 * kS) == Verdict::owner_asked);

    // The owner side: her entry is dropped while she is a copy a moment; the next rise is not seq 1 again.
    Book o;
    const std::vector<Boss> ours{{kGohma, "Enemy_DungeonBoss_Gohma", false}};
    o.Publish(ours);
    o.OwnerRose(kGohma, 1 * kS);
    bool fresh = false;
    const auto first = o.OutFor(kGohma, 1 * kS, &fresh);
    REQUIRE(first);
    o.Publish(copy);
    o.Publish(ours);
    o.OwnerRose(kGohma, 30 * kS);
    const auto second = o.OutFor(kGohma, 30 * kS, &fresh);
    REQUIRE(second);
    CHECK(*second != *first);
    CHECK(fresh);
}

TEST_CASE("design-rogue-bosses B0: a Trial run's mini-boss kind's scene is refused (trial_refused), solo too") {
    Book b;  // nothing published (Solo): only the rogue list counts
    const char* kLose = "GerudoFortress_MiddleBossLose";
    CHECK(b.Gate(kLose, kS) == Verdict::pass);
    CoopRogueBoss::Live l;
    l.address = 0x2000;
    l.actor = "Enemy_MiddleBoss_GerudoThief";  // (a kind with boss-asked scenes, coop_boss_watch.h kAskScenes)
    CoopRogueBoss::TheRegistry().Publish({l});
    CHECK(b.Gate(kLose, kS) == Verdict::trial_refused);
    CHECK(b.Gate("InsideTheDekuTree_BossRoomDoor", kS) == Verdict::pass);  // another request: the game decides
    CoopRogueBoss::TheRegistry().Clear();
    CHECK(b.Gate(kLose, kS) == Verdict::pass);
}
