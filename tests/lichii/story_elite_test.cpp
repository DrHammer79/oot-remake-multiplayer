// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include <set>

#include "coop_story_elite.h"

using CoopDifficulty::Preset;

TEST_CASE("story elite: at most one per area, only a ReDead or Gibdo no puzzle uses") {
    std::size_t normal = 0, hard = 0;
    for (const auto& area : CoopDifficulty::Areas()) {
        std::size_t here = 0;
        for (const auto& e : area.enemies) {
            if (CoopStoryElite::IsElite(e.name, e.hash, Preset::hard, 2)) {
                ++here;
                ++hard;
                MESSAGE("elite on Hard: ", area.name, " ", e.name, " ", e.hash);
                CHECK(CoopStoryElite::Eligible(e.name, e.hash));
                CHECK_FALSE(CoopDifficulty::IsDesigned(e.hash));
            }
            if (CoopStoryElite::IsElite(e.name, e.hash, Preset::normal, 2)) {
                ++normal;
                MESSAGE("elite on Normal: ", area.name, " ", e.name, " ", e.hash);
                // (the same enemy on Hard, or one with a lower roll: the area still has one)
                CHECK(CoopStoryElite::EliteOfArea(e.hash, Preset::hard).has_value());
            }
        }
        CHECK(here <= 1);
    }
    CHECK(hard >= normal);
    CHECK(hard > 0);
}

TEST_CASE("story elite: never alone, never on Easy, never a made actor") {
    for (const auto& area : CoopDifficulty::Areas()) {
        for (const auto& e : area.enemies) {
            CHECK_FALSE(CoopStoryElite::IsElite(e.name, e.hash, Preset::hard, 1));
            CHECK_FALSE(CoopStoryElite::IsElite(e.name, e.hash, Preset::easy, 4));
        }
    }
    CHECK_FALSE(CoopStoryElite::IsElite("Enemy_ReDead", 0, Preset::hard, 2));
    CHECK_FALSE(CoopStoryElite::Eligible("Enemy_TorchSlug", 1));
    CHECK_FALSE(CoopStoryElite::Eligible("Enemy_ReDead_ClimaxOnly", 1));
}

TEST_CASE("story elite: life x1.5 on what Difficulty gives, damage as it is") {
    CoopDifficulty::Values v;
    v.hp_pct = 200;
    v.damage_pct = 150;
    v.count_pct = 100;
    const auto p = CoopStoryElite::Percents("Enemy_Gibdo", 1, v, false);
    CHECK(CoopDifficulty::RogueHpPct(p) == 300);
    CHECK(CoopDifficulty::RogueDamagePct(p) == 150);
    v.hp_pct = 400;
    CHECK(CoopDifficulty::RogueHpPct(CoopStoryElite::Percents("Enemy_Gibdo", 1, v, false)) == 500);
}

TEST_CASE("story elite: the short name") {
    CHECK(CoopStoryElite::ShortName("Enemy_ReDead") == "ReDead");
    CHECK(CoopStoryElite::ShortName("Enemy_Gibdo") == "Gibdo");
    CHECK(CoopStoryElite::ShortName("Enemy_Keese").empty());
}

TEST_CASE("story elite: the board gives a name only to a listed actor") {
    CoopStoryElite::Board board;
    board.Set({{5, "Gibdo"}});
    CHECK(board.NameOf(5) == "Gibdo");
    CHECK_FALSE(board.NameOf(6));
    board.Set({});
    CHECK(board.Actors().empty());
}
