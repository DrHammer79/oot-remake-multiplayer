// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-rally-0151 P-C: the rally ball goes to every player (coop_boss_rally.h).
#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_boss_aim.h"
#include "coop_boss_rally.h"

using CoopBossRally::FirstPick;
using CoopBossRally::NextPick;
using CoopBossRally::Rally;

namespace {
constexpr std::string_view kBoss = "Enemy_DungeonBoss_Ganondorf";
}  // namespace

TEST_CASE("boss rally P-C: the next pick is any fit player with the same chance, the returner too") {
    // Our Link (0), P2 and P3, P2 returns: each number picks one of the three in turn.
    const std::vector<std::uint8_t> three{0, 2, 3};
    int picked[4]{};
    for (std::uint32_t random = 0; random < 30; ++random) {
        ++picked[NextPick(three, 2, random)];
    }
    CHECK(picked[0] == 10);
    CHECK(picked[1] == 0);
    CHECK(picked[2] == 10);
    CHECK(picked[3] == 10);
    // Solo: our Link. Nobody fits: the returner.
    CHECK(NextPick(std::vector<std::uint8_t>{0}, 0, 7) == 0);
    CHECK(NextPick(std::vector<std::uint8_t>{}, 2, 7) == 2);
}

TEST_CASE("boss rally P-C: a volley's first ball goes at a random player, kept until a ball or an attack ends") {
    FirstPick p;
    const std::vector<std::uint8_t> three{0, 2, 3};
    CHECK(p.Of(1, three, false, 1) == 2);
    CHECK(p.Of(1, three, true, 2) == 2);   // kept into and through its attack
    CHECK(p.Of(1, three, false, 2) == 3);  // the attack ended: anew
    CHECK(p.Of(1, three, false, 0) == 3);
    p.Ball(1);
    CHECK(p.Of(1, three, false, 0) == 0);  // a ball flew: anew
    CHECK(p.Of(1, std::vector<std::uint8_t>{2, 3}, true, 1) == 3);  // our Link went down
    CHECK_FALSE(p.Of(1, std::vector<std::uint8_t>{}, true, 1));
    // The boss goes at that pick before its last hitter and the nearest.
    CoopBossAim::Policy policy;
    const std::vector<CoopBossAim::Candidate> at{{0, {5.0f, 0.0f, 0.0f}, true}, {2, {30.0f, 0.0f, 0.0f}, true}};
    CoopBossAim::Mood mood;
    mood.hitter = 0;
    mood.volley = 2;
    const auto pick = policy.Choose(1, {}, at, mood);
    REQUIRE(pick);
    CHECK(pick->player == 2);
}

TEST_CASE("boss rally P-C: a close player keeps the pick from a random pick farther off, hit or not") {
    const std::vector<CoopBossAim::Candidate> at{{0, {2.0f, 0.0f, 0.0f}, true}, {2, {10.0f, 0.0f, 0.0f}, true}};
    for (const bool hit : {false, true}) {
        CoopBossAim::Policy policy;
        CoopBossAim::Mood mood;
        mood.volley = 2;
        if (hit) mood.hitter = 2;
        for (int frame = 0; frame < 4; ++frame) {
            const auto pick = policy.Choose(1, {}, at, mood);
            REQUIRE(pick);
            CHECK(pick->player == 0);
            CHECK(pick->changed == (frame == 0));
        }
        // A step past 3 m keeps it (no trade at the edge); past 5 m the random pick has it.
        auto off = at;
        off[0].at[0] = 4.0f;
        const auto step = policy.Choose(1, {}, off, mood);
        REQUIRE(step);
        CHECK(step->player == 0);
        off[0].at[0] = 5.5f;
        const auto pick = policy.Choose(1, {}, off, mood);
        REQUIRE(pick);
        CHECK(pick->player == 2);
    }
    // A random pick outside the boss's area (another room of the castle) is not gone at.
    CoopBossAim::Policy policy;
    CoopBossAim::Mood mood;
    mood.volley = 2;
    const std::vector<CoopBossAim::Candidate> far{{0, {5.0f, 0.0f, 0.0f}, true}, {2, {50.0f, 0.0f, 0.0f}, true}};
    const auto pick = policy.Choose(1, {}, far, mood);
    REQUIRE(pick);
    CHECK(pick->player == 0);
}

TEST_CASE("boss rally P-C: a flying ball locks slot 0, a return waits for its next pick, then the reflect may go") {
    Rally r;
    // Not locked yet: Steer's own pick is the target.
    CHECK_FALSE(r.See(kBoss, 1000).locked);
    r.Aimed(kBoss, 2, 1000);
    CHECK(r.TakePicked().empty());
    // The ball flies (its maker is the boss's name or its start).
    const std::vector<std::string_view> makers{"Enemy_DungeonBoss_Ganondorf"};
    r.Balls(makers, 1100);
    auto f = r.See(kBoss, 1100);
    CHECK(f.locked);
    CHECK(f.fresh);
    REQUIRE(f.target);
    CHECK(*f.target == 2);
    CHECK_FALSE(f.returner);
    CHECK(r.Target(kBoss, 1100) == std::optional<std::uint8_t>(2));
    // P2 returns it: waits for the next pick.
    CHECK(r.Returned(kBoss, 2, 1500));
    f = r.See(kBoss, 1510);
    CHECK(f.locked);
    CHECK_FALSE(f.fresh);
    REQUIRE(f.returner);
    CHECK(*f.returner == 2);
    r.Aimed(kBoss, 3, 1510);  // Steer put P3 in slot 0
    const auto picked = r.TakePicked();
    REQUIRE(picked.size() == 1);
    CHECK(picked[0] == kBoss);
    f = r.See(kBoss, 1520);
    CHECK_FALSE(f.returner);
    CHECK(*f.target == 3);
    // No ball seen for kLockKeepMs: unlocked.
    CHECK_FALSE(r.See(kBoss, 1500 + CoopBossRally::kLockKeepMs).locked);
    CHECK_FALSE(r.Target(kBoss, 1500 + CoopBossRally::kLockKeepMs));
    // A boss Steer does not steer: no next pick comes.
    CHECK_FALSE(r.Returned("Enemy_DungeonBoss_Other", 2, 1600));
}

TEST_CASE("boss rally: the final volley waits for every player, one goes down in it") {
    using Players = std::vector<std::uint8_t>;
    const Players three{0, 2, 3};
    Rally r;
    r.See(kBoss, 1000);
    r.Fit(kBoss, three);
    // More than one down may take: any player, and every return reaches him.
    r.Life(kBoss, 15);
    CHECK_FALSE(r.Hold(kBoss, 2, 1000));
    CHECK(r.Returned(kBoss, 2, 1000));
    CHECK(r.StillToReturn(kBoss, three) == three);
    // What one down may take: the final volley. Only its own returns count; the ball in our game is ours.
    r.Life(kBoss, 14);
    CHECK(r.Split(kBoss));
    CHECK(r.StillToReturn(kBoss, three) == Players{0});
    CHECK(r.Hold(kBoss, 2, 1100));
    CHECK(r.Returned(kBoss, 2, 1100));
    CHECK(r.StillToReturn(kBoss, three) == Players{0});
    CHECK(r.StillToReturn(kBoss, Players{2, 3}) == Players{2, 3});  // (our Link is down)
    CHECK(r.Hold(kBoss, 2, 1110));  // (he sends another one back: still held)
    // Our Link hits P3's ball: held too.
    CHECK(r.Hold(kBoss, 0, 1110));
    // P3 goes down (or leaves): only our Link is left, so his return reaches the boss.
    r.Fit(kBoss, Players{0, 2});
    CHECK(r.StillToReturn(kBoss, Players{0, 2}) == Players{0});
    CHECK_FALSE(r.Hold(kBoss, 0, 1120));
    // P3 up again: counts again. A miss keeps the count.
    r.Fit(kBoss, three);
    CHECK(r.Hold(kBoss, 0, 1130));
    CHECK_FALSE(r.See(kBoss, 1130 + CoopBossRally::kLockKeepMs).locked);
    CHECK(r.Returned(kBoss, 0, 2700));
    CHECK_FALSE(r.Hold(kBoss, 3, 2710));  // the last one
    CHECK(r.Returned(kBoss, 3, 2710));
    CHECK_FALSE(r.Hold(kBoss, 2, 2720));  // all have: every return reaches him, any player is picked
    CHECK(r.StillToReturn(kBoss, three) == three);
    // He goes down and lives: the next volley is a final one again, counted anew.
    r.Down(kBoss);
    CHECK(r.Hold(kBoss, 3, 2730));
    // Alone: nothing is held.
    r.Fit(kBoss, Players{0});
    CHECK_FALSE(r.Hold(kBoss, 0, 2740));
    CHECK(r.StillToReturn(kBoss, Players{0}) == Players{0});
}

TEST_CASE("boss rally: handed over with balls in flight, the round starts again, a completed one stays completed") {
    using Players = std::vector<std::uint8_t>;
    for (const bool all : {false, true}) {
        CAPTURE(all);
        Rally old_owner;  // P1's game, three players
        old_owner.See(kBoss, 1000);
        old_owner.Life(kBoss, 12);
        old_owner.Fit(kBoss, Players{0, 2, 3}, 1000);
        old_owner.Launched(kBoss);
        CHECK(old_owner.RoundMask(kBoss, 1) == 0b111);
        CHECK_FALSE(old_owner.DoneMask(kBoss, 1));
        old_owner.Returned(kBoss, 0, 1000);
        old_owner.Returned(kBoss, 3, 1100);
        if (all) old_owner.Returned(kBoss, 2, 1200);
        const auto mask = old_owner.DoneMask(kBoss, 1);
        REQUIRE(mask);
        CHECK(*mask == (all ? 0b111 : 0b101));
        Rally next;  // P3's game: its own Link is 0 there; P2's ball is still in the air
        next.Handed(kBoss, *mask, 3, old_owner.RoundMask(kBoss, 1), old_owner.Again(kBoss));
        next.See(kBoss, 9000);
        next.Life(kBoss, 12);
        next.Fit(kBoss, Players{0, 1, 2}, 9000);
        CHECK(next.Passed(kBoss) == all);
        CHECK(next.Again(kBoss) == 1);  // the old owner's balls end in every game
        if (all) continue;
        CHECK_FALSE(next.DoneMask(kBoss, 3));
        CHECK_FALSE(next.Missed(kBoss, 2));  // the old ball's: no round of ours runs
        next.Launched(kBoss);
        for (const std::uint8_t player : {2, 0, 1}) {
            CHECK_FALSE(next.Passed(kBoss));
            next.Returned(kBoss, player, 9500);
        }
        CHECK(next.Passed(kBoss));
    }
}

TEST_CASE("boss rally: the last missing player leaves with a ball in flight") {
    using Players = std::vector<std::uint8_t>;
    Rally r;
    r.See(kBoss, 1000);
    r.Life(kBoss, 12);
    r.Fit(kBoss, Players{0, 2, 3}, 1000);
    r.Launched(kBoss);
    r.Returned(kBoss, 0, 1100);
    r.Returned(kBoss, 2, 1200);
    r.Fit(kBoss, Players{0, 2}, 2000);
    CHECK_FALSE(r.Passed(kBoss));  // (their miss may be on its way)
    r.Fit(kBoss, Players{0, 2}, 2000 + CoopBossRally::kLeftMs);
    CHECK(r.Passed(kBoss));
    auto events = r.TakeEvents();
    REQUIRE(events.size() == 1);
    CHECK(events[0].complete);
    CHECK_FALSE(events[0].flies);
    // Hit by the ball and down by it: the miss comes first, everyone again.
    r.Launched(kBoss);
    r.Returned(kBoss, 2, 5000);
    r.Fit(kBoss, Players{0, 2}, 5100);
    r.Fit(kBoss, Players{2}, 5200);
    CHECK(r.Missed(kBoss, 0));
    r.Fit(kBoss, Players{2}, 9000);
    CHECK_FALSE(r.Passed(kBoss));
    // Everyone of the round is gone and nobody has returned one: a new round for who came up since.
    r.TakeEvents();
    r.Launched(kBoss);
    r.Fit(kBoss, Players{3}, 10000);
    r.Fit(kBoss, Players{3}, 10000 + CoopBossRally::kLeftMs);
    events = r.TakeEvents();
    REQUIRE(events.size() == 1);
    CHECK_FALSE(events[0].complete);
}

TEST_CASE("boss rally: a Villain is never the ball's target and never waited for, our own Link too") {
    using Players = std::vector<std::uint8_t>;
    using CoopBossAim::Candidate;
    const auto fit = [](const std::vector<Candidate>& at) {
        Players out;
        for (const Candidate& c : at) {
            if (c.ok) out.push_back(c.player);
        }
        return out;
    };
    for (const std::uint8_t villain : {std::uint8_t{0}, std::uint8_t{2}}) {
        CAPTURE(villain);
        const std::uint8_t hero = villain == 0 ? 2 : 0;
        std::vector<Candidate> at{{0, {9.0f, 0.0f, 0.0f}, true}, {2, {9.0f, 0.0f, 0.0f}, true}, {3, {8.0f, 0.0f, 0.0f}, true}};
        at[villain == 0 ? 0 : 1].at = {1.0f, 0.0f, 0.0f};  // the Villain stands at the boss
        CoopBossAim::FilterVillains(at, 1u << villain);
        CHECK(fit(at) == (villain == 0 ? Players{2, 3} : Players{0, 3}));
        // Not by being close, nor as the last hitter.
        CoopBossAim::Policy policy;
        CoopBossAim::Mood mood;
        mood.hitter = villain;
        const auto pick = policy.Choose(1, {}, at, mood);
        REQUIRE(pick);
        CHECK(pick->player != villain);
        // The final volley: both Heroes have returned one, so the last return is not held for the Villain.
        Rally r;
        r.See(kBoss, 1000);
        r.Life(kBoss, 14);
        r.Fit(kBoss, fit(at));
        CHECK(r.Hold(kBoss, 3, 1000));
        CHECK(r.Returned(kBoss, 3, 1000));
        CHECK_FALSE(r.Hold(kBoss, hero, 1010));
    }
    // Only a Villain is here: nobody is picked.
    std::vector<Candidate> alone{{0, {1.0f, 0.0f, 0.0f}, true}};
    CoopBossAim::FilterVillains(alone, 1u);
    CHECK_FALSE(CoopBossAim::Policy{}.Choose(1, {}, alone));
}

TEST_CASE("boss rally: in the final volley a close player who has returned a ball does not take the pick") {
    const std::vector<CoopBossAim::Candidate> at{{2, {1.0f, 0.0f, 0.0f}, true}, {3, {20.0f, 0.0f, 0.0f}, true}};
    CoopBossAim::Mood mood;
    mood.volley = 3;
    // An ordinary volley: the close one takes it, as before.
    CoopBossAim::Policy ordinary;
    auto pick = ordinary.Choose(1, {}, at, mood);
    REQUIRE(pick);
    CHECK(pick->player == 2);
    // The final one, P2 has returned his: P3 gets the ball.
    mood.not_close = 1u << 2;
    CoopBossAim::Policy last;
    pick = last.Choose(1, {}, at, mood);
    REQUIRE(pick);
    CHECK(pick->player == 3);
    // The same when P2 already had the pick: it does not stay with them (the close player keeps it only while waited for).
    pick = ordinary.Choose(1, {}, at, mood);
    REQUIRE(pick);
    CHECK(pick->player == 3);
    // Stunned (no ball): the nearest, as before.
    mood.stunned = true;
    pick = last.Choose(1, {}, at, mood);
    REQUIRE(pick);
    CHECK(pick->player == 2);
}

TEST_CASE("boss rally: a held return the game did not end is not counted") {
    using Players = std::vector<std::uint8_t>;
    const Players two{0, 2};
    Rally r;
    r.See(kBoss, 1000);
    r.Fit(kBoss, two);
    r.Life(kBoss, 14);
    CHECK(r.Returned(kBoss, 2, 1000));
    CHECK_FALSE(r.Hold(kBoss, 0, 1010));
    r.NotHeld(kBoss, 2);
    CHECK(r.Hold(kBoss, 0, 1020));  // P2 is missing again: our Link's return does not bring him down
    // An earlier ball of P2's that did end still counts.
    CHECK(r.Returned(kBoss, 2, 1100));
    CHECK(r.Returned(kBoss, 2, 1200));
    r.NotHeld(kBoss, 2);
    CHECK_FALSE(r.Hold(kBoss, 0, 1210));
}

TEST_CASE("boss rally: the final volley waits for whoever is up, however long, and not for a kicked player") {
    using Players = std::vector<std::uint8_t>;
    Rally r;
    r.See(kBoss, 1000);
    r.Fit(kBoss, Players{0, 2, 3});
    r.Life(kBoss, 12);
    r.Returned(kBoss, 2, 1000);
    r.Returned(kBoss, 0, 1100);
    r.See(kBoss, 600'000);
    CHECK(r.Hold(kBoss, 2, 600'000));  // P3 is up and has not returned one: ten minutes later still waited for
    CHECK_FALSE(r.Passed(kBoss));
    r.Fit(kBoss, Players{0, 2});  // the host kicks P3
    CHECK_FALSE(r.Hold(kBoss, 2, 600'000));
    r.Returned(kBoss, 2, 600'000);
    CHECK(r.Passed(kBoss));
}

TEST_CASE("boss rally: one miss in the final volley and everyone returns one again") {
    using Players = std::vector<std::uint8_t>;
    const Players three{0, 2, 3};
    Rally r;
    CHECK_FALSE(r.Missed(kBoss, 2));  // no boss known
    r.See(kBoss, 1000);
    r.Life(kBoss, 40);
    CHECK_FALSE(r.Missed(kBoss, 2));  // an earlier volley
    r.Life(kBoss, 12);
    const std::string_view balls[]{kBoss};
    r.Balls(balls, 1000);
    r.See(kBoss, 1000);
    r.Fit(kBoss, three);
    r.Returned(kBoss, 3, 1100);
    r.Returned(kBoss, 0, 1200);
    CHECK_FALSE(r.Missed(kBoss, 3));  // theirs is back already
    CHECK_FALSE(r.Hold(kBoss, 2, 1300));
    CHECK(r.Missed(kBoss, 2));
    CHECK_FALSE(r.Missed(kBoss, 3));  // the same round's second miss: started again already
    CHECK(r.Again(kBoss) == 1);
    const auto again = r.TakeEvents();
    REQUIRE(again.size() == 1);
    CHECK_FALSE(again[0].complete);
    CHECK_FALSE(r.Passed(kBoss));
    // The new round, in another order.
    r.See(kBoss, 9000);
    r.Balls(balls, 9100);
    r.See(kBoss, 9100);
    r.Fit(kBoss, three);
    CHECK(r.Hold(kBoss, 0, 9200));
    r.Returned(kBoss, 0, 9200);
    CHECK(r.Hold(kBoss, 2, 9300));
    r.Returned(kBoss, 2, 9300);
    CHECK_FALSE(r.Hold(kBoss, 3, 9400));
    r.Returned(kBoss, 3, 9400);
    CHECK(r.Passed(kBoss));
    CHECK_FALSE(r.Missed(kBoss, 2));  // completed: nothing starts again
    const auto over = r.TakeEvents();
    REQUIRE(over.size() == 1);
    CHECK(over[0].complete);
    CHECK(over[0].last == 3);
    CHECK_FALSE(over[0].flies);  // P3's ball flew in P3's game: one is made here
    CHECK_FALSE(r.Split(kBoss));
}

TEST_CASE("boss rally: who is revived in a round is waited for from the next ball on") {
    using Players = std::vector<std::uint8_t>;
    const std::string_view balls[]{kBoss};
    Rally r;
    r.See(kBoss, 1000);
    r.Life(kBoss, 12);
    r.Balls(balls, 1000);
    r.See(kBoss, 1000);
    r.Fit(kBoss, Players{0, 2});
    r.Fit(kBoss, Players{0, 2, 3});  // P3 is up again, no ball was shot at them
    CHECK_FALSE(r.Missed(kBoss, 3));
    r.Returned(kBoss, 0, 1100);
    CHECK_FALSE(r.Hold(kBoss, 2, 1200));
    CHECK(r.Missed(kBoss, 2));
    r.See(kBoss, 9000);
    r.Balls(balls, 9100);
    r.See(kBoss, 9100);
    r.Fit(kBoss, Players{0, 2, 3});
    r.Returned(kBoss, 0, 9200);
    CHECK(r.Hold(kBoss, 2, 9300));  // now P3 too
}
