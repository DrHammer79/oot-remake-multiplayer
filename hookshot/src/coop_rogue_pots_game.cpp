// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_pots_game.h"

#include <chrono>
#include <cstdint>
#include <span>
#include <string>

#include "common/logging.h"
#include "coop/protocol/messages.hpp"
#include "coop_dbno_game.h"
#include "coop_enemy_forms_game.h"
#include "coop_mod_data.h"
#include "coop_puppet.h"
#include "coop_rogue_arena.h"
#include "coop_rogue_grants.h"
#include "coop_rogue_pots.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_spawn.h"

namespace CoopRoguePotsGame {
namespace {

using CoopRogueFeatures::Now;

CoopRoguePots::Pots g_pots;   // (the module's lock is held in every call)

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

void OnStep(const Now& n) {
    auto& props = CoopRoguePropGame::TheProps();
    CoopRoguePots::Frame f;
    f.run = n.run;
    f.owner = n.owner;
    f.in_arena = n.in_arena;
    f.session = n.session;
    f.props = n.props;
    f.self = n.session ? CoopModData::MyNumber() : std::uint8_t{0};
    f.can_take = CoopDbno::OurLinkState() == CoopDbno::State::up && !CoopEnemyFormsGame::OurFormStarted() &&
                 !CoopEnemyFormsGame::OurFormOn();
    f.now_ms = SteadyMs();
    if (const auto held = CoopRogueGrants::Snapshot(); held.known) f.stock = held.stock;
    if (n.session) {
        for (std::uint8_t p = 1; p <= coop::protocol::kMaxPlayers; ++p) {
            if (p == f.self) continue;
            if (const auto at = CoopPuppet::ShownPlace(p)) f.mates.push_back({(*at)[0], (*at)[1], (*at)[2]});
        }
    }
    const CoopRogueArena::Row& row = CoopRogueArena::RowOf(n.run.arena);
    if (n.owner) f.table = CoopRogueSpawn::ArenaSpots(props.LastLook().scene).size();
    f.circle = row.Circle();
    f.centre_x = row.centre_x;
    f.centre_z = row.centre_z;
    for (const std::string& line : g_pots.Step(props, f)) LOG_INFO(Core, "coop: {}", line);
}

}  // namespace

CoopRogueFeatures::Feature Line() {
    return {.name = "pots",
            .key = CoopRogueWire::kPotsKey,
            .prop = true,
            .least = CoopRoguePots::kBody,
            .pack = [](const Now&) { return g_pots.Pack(); },
            .on_value = [](const Now&, std::uint8_t, std::span<const std::uint8_t> body) { g_pots.OnValue(body); },
            .on_step = &OnStep,
            .on_run_end = [](const Now&) { g_pots.End(); },
            .on_take_over = [](const Now&) { g_pots.TakeOver(); }};
}

unsigned BrokenByMe() { return g_pots.BrokenByMe(); }

}  // namespace CoopRoguePotsGame
