// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down_game.h"

#include <cstdint>
#include <optional>
#include <vector>

#include "coop_boss_aim.h"
#include "coop_boss_down.h"
#include "coop_dbno_game.h"
#include "coop_hv_mode.h"
#include "coop_hv_side_game.h"
#include "coop_puppet.h"

namespace CoopBossDown {

namespace {
std::vector<Person> Others(std::uint8_t self) {
    std::vector<Person> out;
    const std::uint32_t unfightable = CoopPuppet::UnfightablePlayers();  // downed or away
    const bool sides = CoopHvMode::InForce().on;
    for (std::uint8_t p = 1; p <= coop::protocol::kMaxPlayers; ++p) {
        const auto place = CoopPuppet::SentPlace(p);
        const bool up = (unfightable >> p & 1u) == 0;
        if (p == self || (!place && up)) continue;  // (nobody of that number here)
        out.push_back({p, up, sides && CoopHvSideGame::SideOf(p) == coop::protocol::HvSide::villain, place});
    }
    return out;
}
}  // namespace

bool AnotherUpNear(const coop::protocol::Vec3& boss_at) {
    std::vector<Person> others = Others(CoopBossAim::TheBoard().Self());
    for (Person& p : others) p.villain = false;  // (as before: the limit does not ask for a side)
    return WhoIsNear(boss_at, others).players != 0;
}

Near WhoIsUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link) {
    const std::uint8_t self = CoopBossAim::TheBoard().Self();
    std::vector<Person> people = Others(self);
    people.insert(people.begin(),
                  {self, CoopDbno::OurState() == CoopDbno::State::up,
                   CoopHvMode::InForce().on && CoopHvSideGame::MySide() == coop::protocol::HvSide::villain, our_link});
    return WhoIsNear(boss_at, people);
}

std::uint16_t PlayersUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link) {
    return WhoIsUpNear(boss_at, our_link).players;
}

bool IsHitReaction(std::string_view animation) { return animation.find("Damage") != std::string_view::npos; }

}  // namespace CoopBossDown
