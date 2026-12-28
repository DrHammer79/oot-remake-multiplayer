// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a rally boss's fight has the multiplayer changes (coop_boss_fights.h).
#include <string>
#include <string_view>
#include <vector>

#include <doctest/doctest.h>

#include "coop_boss_fights.h"

TEST_CASE("a fight's multiplayer changes are asked from its start on and end with its body") {
    using CoopBossFights::Fights;
    constexpr auto kDorf = std::string_view("Enemy_DungeonBoss_Ganondorf");
    const Fights::Body seen[] = {{kDorf, 0x1000, false}};
    const Fights::Body begun[] = {{kDorf, 0x1000, true}};
    const Fights::Body next[] = {{kDorf, 0x2000, false}};
    Fights fights;
    CHECK_FALSE(fights.On(kDorf));
    CHECK(fights.Walk(seen).empty());
    CHECK_FALSE(fights.Begun(kDorf));  // in the room, his fight not started: not asked yet
    fights.Told(kDorf, true);
    CHECK_FALSE(fights.On(kDorf));
    fights.Walk(begun);
    CHECK(fights.Begun(kDorf));
    CHECK_FALSE(fights.On(kDorf));  // the answer is not here yet: the original fight
    fights.Told(kDorf, true);
    CHECK(fights.Walk(seen).empty());  // begun once is enough
    CHECK(fights.Begun(kDorf));
    CHECK(fights.On(kDorf));
    CHECK(fights.Walk(next) == std::vector<std::string>{std::string(kDorf)});  // another body: that fight is over
    CHECK_FALSE(fights.Begun(kDorf));
    CHECK_FALSE(fights.On(kDorf));
    CHECK(fights.Forget().empty());  // (never begun)
    fights.Walk(begun);
    CHECK(fights.Forget().size() == 1);
}
