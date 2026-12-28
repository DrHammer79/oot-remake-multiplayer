// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_down_game.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/logging.h"
#include "coop_boss.h"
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
        if (p == self || (CoopPuppet::RemotePlayers() >> p & 1u) == 0) continue;
        out.push_back({p, up, sides && CoopHvSideGame::SideOf(p) == coop::protocol::HvSide::villain, place});
    }
    return out;
}

const CoopBoss::Room* OurBossRoom() {
    const auto scene = CoopPuppet::SentPlacesScene();
    return scene ? CoopBoss::RoomOfScene(*scene) : nullptr;
}

// One line each time a player begins to count by their place alone: what the old rule left out.
void SayByPlaceAlone(std::uint16_t near, std::uint8_t self) {
    static std::atomic<std::uint32_t> said{0}, lines{0};
    std::uint32_t now = 0;
    for (std::uint8_t p = 1; p <= coop::protocol::kMaxPlayers; ++p) {
        if (p != self && (near >> (p - 1) & 1u) != 0 && !CoopPuppet::FightBodyHere(p)) now |= 1u << p;
    }
    const std::uint32_t fresh = now & ~said.exchange(now);
    for (std::uint8_t p = 1; p <= coop::protocol::kMaxPlayers; ++p) {
        if ((fresh >> p & 1u) != 0 && ++lines <= 64) {
            LOG_INFO(Core, "coop: boss count: P{} counts by the place they send, no body to aim at here ({})", p,
                     CoopPuppet::FightOutWhy(p));
        }
    }
}
}  // namespace

bool AnotherUpNear(const coop::protocol::Vec3& boss_at) {
    std::vector<Person> others = Others(CoopBossAim::TheBoard().Self());
    for (Person& p : others) p.villain = false;  // (as before: the limit does not ask for a side)
    const std::uint16_t near = WhoIsNear(boss_at, others, OurBossRoom()).players;
    SayByPlaceAlone(near, CoopBossAim::TheBoard().Self());
    return near != 0;
}

Near WhoIsUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link) {
    const std::uint8_t self = CoopBossAim::TheBoard().Self();
    std::vector<Person> people = Others(self);
    people.insert(people.begin(),
                  {self, CoopDbno::OurState() == CoopDbno::State::up,
                   CoopHvMode::InForce().on && CoopHvSideGame::MySide() == coop::protocol::HvSide::villain, our_link});
    Near near = WhoIsNear(boss_at, people, OurBossRoom());
    SayByPlaceAlone(near.players, self);
    return near;
}

std::uint16_t PlayersUpNear(const coop::protocol::Vec3& boss_at, const std::optional<coop::protocol::Vec3>& our_link) {
    return WhoIsUpNear(boss_at, our_link).players;
}

bool IsHitReaction(std::string_view animation) { return animation.find("Damage") != std::string_view::npos; }

}  // namespace CoopBossDown
