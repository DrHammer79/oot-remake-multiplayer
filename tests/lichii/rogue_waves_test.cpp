// Trial of Courage, the wave rules (lichii/hook/coop_rogue_waves.h; coord reports/design-rogue-hordes.md appendix A,
// B, P0 step 6): Budget's curve points, Plan the same for the same seed and another for another, never over budget,
// never a kind before its first wave, champions only as a champion wave's first (P2); the percents and experience.
#include <doctest/doctest.h>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "coop_rogue_waves.h"

namespace rw = CoopRogueWaves;

TEST_CASE("rogue waves: Budget hits appendix B's points") {
    CHECK(rw::Budget(1, 1) == 8);
    CHECK(rw::Budget(5, 1) == 16);
    CHECK(rw::Budget(10, 1) == 26);
    CHECK(rw::Budget(1, 2) == 12);
    CHECK(rw::Budget(5, 4) == 40);
    CHECK(rw::Budget(10, 4) == 65);
    CHECK(rw::Budget(0, 0) == rw::Budget(1, 1));  // below 1 counts as 1
}

TEST_CASE("rogue waves: Plan is the same for the same seed, another for another") {
    for (unsigned w = 1; w <= 12; ++w) {
        const auto a = rw::Plan(42, w, 2);
        const auto b = rw::Plan(42, w, 2);
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            CHECK(a[i].kind == b[i].kind);
            CHECK(a[i].elite == b[i].elite);
        }
    }
    std::set<std::string> lists;   // (a std::string per plan: g++ 13 -O2 read set<vector<uint8_t>>'s memcmp as stringop-overread)
    for (std::uint64_t seed = 1; seed <= 8; ++seed) {
        std::string kinds;
        for (const auto& m : rw::Plan(seed, 10, 2)) {
            kinds.push_back(static_cast<char>(m.kind));
        }
        lists.insert(kinds);
    }
    CHECK(lists.size() > 1);
}

TEST_CASE("rogue waves: Plan spends the budget exactly, kinds only from their first wave, champions first only") {
    for (std::uint64_t seed = 0; seed < 40; ++seed) {
        for (unsigned w = 1; w <= 20; ++w) {
            for (unsigned p = 1; p <= 4; ++p) {
                unsigned spent = 0;
                const auto plan = rw::Plan(seed, w, p);
                for (std::size_t i = 0; i < plan.size(); ++i) {
                    const auto& m = plan[i];
                    REQUIRE(m.kind < rw::kKinds.size());
                    const auto& k = rw::kKinds[m.kind];
                    CHECK(k.first_wave <= w);
                    CHECK(rw::InPlan(k));
                    const bool champion = k.tier == rw::Tier::champion;
                    CHECK(champion == (i == 0 && w % 5 == 0));   // (wave 5's budget 16 always fits a 10)
                    if (w < 6 || champion) {
                        CHECK_FALSE(m.elite);
                    }
                    spent += m.elite ? k.cost * 3 : k.cost;
                }
                // Never over; and nothing left over (Stalchild costs 1 from wave 1: it always fits the rest).
                CHECK(spent == rw::Budget(w, p));
            }
        }
    }
}

TEST_CASE("rogue waves: life and damage percents, capped") {
    CHECK(rw::LifePct(1) == 100);
    CHECK(rw::LifePct(2) == 110);
    CHECK(rw::LifePct(41) == 500);
    CHECK(rw::LifePct(100) == 500);
    CHECK(rw::DamagePct(1) == 100);
    CHECK(rw::DamagePct(3) == 110);
    CHECK(rw::DamagePct(61) == 400);
    CHECK(rw::DamagePct(200) == 400);
}

TEST_CASE("rogue waves: experience and kind names") {
    const auto* moblin = rw::FindKind("Moblin");
    REQUIRE(moblin != nullptr);
    CHECK(moblin->actor == "Enemy_Moblin");
    CHECK(rw::FindKind("enemy_moblin") == moblin);
    CHECK(rw::FindKind("Moblin_Club") == nullptr);  // not in v1 (appendix A)
    CHECK(rw::FindKind("") == nullptr);
    CHECK(rw::XpOf(*moblin, false) == 3);
    CHECK(rw::XpOf(*moblin, true) == 15);
    const auto* knuckle = rw::FindKind("IronKnuckle_Black");
    REQUIRE(knuckle != nullptr);
    CHECK(rw::XpOf(*knuckle, false) == 30);
}
