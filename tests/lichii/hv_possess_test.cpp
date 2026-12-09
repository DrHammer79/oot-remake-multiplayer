// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "coop_enemy_forms.h"
#include "coop_hv_possess.h"

namespace hp = CoopHvPossess;
namespace proto = coop::protocol;

namespace {
proto::PossessState State(std::uint8_t player, std::uint64_t id, proto::PossessStatus status) {
    proto::PossessState m;
    m.player_number = player;
    m.id.value = id;
    m.status = status;
    return m;
}
proto::ObjectId Id(std::uint64_t v) {
    proto::ObjectId id;
    id.value = v;
    return id;
}
}  // namespace

TEST_CASE("heroes villains possess: our ask answered") {
    using S = proto::PossessStatus;
    CHECK(hp::ActFor(State(2, 7, S::possessed), 2, Id(7), std::nullopt) == hp::Act::take);
    CHECK(hp::ActFor(State(2, 7, S::refused), 2, Id(7), std::nullopt) == hp::Act::refused);
    CHECK(hp::ActFor(State(2, 8, S::possessed), 2, Id(7), std::nullopt) == hp::Act::none);  // not what we asked
    CHECK(hp::ActFor(State(2, 7, S::possessed), 0, Id(7), std::nullopt) == hp::Act::none);  // not in a session
}

TEST_CASE("heroes villains possess: our possession ended, or kept after a hit") {
    using S = proto::PossessStatus;
    CHECK(hp::ActFor(State(2, 7, S::released), 2, std::nullopt, Id(7)) == hp::Act::end);
    CHECK(hp::ActFor(State(2, 7, S::died), 2, std::nullopt, Id(7)) == hp::Act::end);
    CHECK(hp::ActFor(State(2, 7, S::possessed), 2, std::nullopt, Id(7)) == hp::Act::none);
    CHECK(hp::ActFor(State(2, 9, S::released), 2, std::nullopt, Id(7)) == hp::Act::none);
}

TEST_CASE("heroes villains possess: another player's possession hides and shows our copy") {
    using S = proto::PossessStatus;
    CHECK(hp::ActFor(State(3, 7, S::possessed), 2, std::nullopt, std::nullopt) == hp::Act::hide_copy);
    CHECK(hp::ActFor(State(3, 7, S::released), 2, std::nullopt, std::nullopt) == hp::Act::show_copy);
    CHECK(hp::ActFor(State(3, 7, S::died), 2, std::nullopt, std::nullopt) == hp::Act::dead_copy);
    CHECK(hp::ActFor(State(3, 7, S::refused), 2, std::nullopt, std::nullopt) == hp::Act::none);
}

TEST_CASE("heroes villains possess: the messages and the killer") {
    const auto ask = hp::Ask(Id(7), "Enemy_Stalchild", {1, 2, 3}, 70000);
    CHECK(ask.kind == "Enemy_Stalchild");
    CHECK(ask.life == 0xffff);
    CHECK(ask.at[2] == 3.0f);
    CHECK(hp::Ended(Id(7), false, 4).killer == 0);
    CHECK(hp::Ended(Id(7), true, 4).status == proto::PossessStatus::died);
    CHECK(hp::Ended(Id(7), true, 4).killer == 4);
    hp::LastHit hit;
    CHECK(hit.Killer(100) == 0);
    hit.Note(3, 1000);
    CHECK(hit.Killer(1000 + hp::LastHit::kKillerMs) == 3);
    CHECK(hit.Killer(1001 + hp::LastHit::kKillerMs) == 0);
}

TEST_CASE("heroes villains possess: the Villain variant's actor name") {
    CHECK(CoopEnemyForms::VillainActor("CoopForm_Stalchild") == "CoopFormVillain_Stalchild");
    CHECK(CoopEnemyForms::VillainActor("Enemy_Moblin") == "Enemy_Moblin");
}
