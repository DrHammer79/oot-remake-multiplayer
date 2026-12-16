// SPDX-License-Identifier: GPL-3.0-or-later
// fix-spawn-grief-0144: coop/protocol/spawn_guard.hpp.
#include <doctest/doctest.h>

#include "coop/protocol/spawn_guard.hpp"

using namespace coop::protocol::spawn_guard;

TEST_CASE("spawn guard: the kinds of a made actor") {
  CHECK(KindOf("Item_Bomb", false) == Kind::shot);
  CHECK(KindOf("FaroreWindWarpPoint", false) == Kind::shot);
  CHECK(KindOf("Obj_BombFlower_Fruit_00", false) == Kind::shot);
  CHECK(KindOf("Twinrova_Bullet_Fire", false) == Kind::shot);
  CHECK(KindOf("Ganondorf_Bullet_LightBall_MirrorShieldReflect", false) == Kind::refused);
  CHECK(KindOf("Enemy_Stalchild", false) == Kind::enemy);
  CHECK(KindOf("Enemy_IronKnuckle_White", false) == Kind::enemy);
  CHECK(KindOf("Enemy_DungeonBoss_Gohma_Egg", false) == Kind::enemy);
  CHECK(KindOf("Enemy_MiddleBoss_Poe_Meg_Dummy", false) == Kind::enemy);
  CHECK(KindOf("Enemy_DungeonBoss_Ganon", false) == Kind::refused);
  CHECK(KindOf("Enemy_DungeonBoss_Ganon", true) == Kind::refused);
  CHECK(KindOf("Enemy_MiddleBoss_BigOcto", false) == Kind::refused);
  CHECK(KindOf("Enemy_DungeonBoss_Morpha_Tentacle", false) == Kind::refused);
  CHECK(KindOf("Enemy_DungeonBoss_Morpha_Tentacle", true) == Kind::enemy);
  CHECK(KindOf("WorldMgrThunderMgr", true) == Kind::enemy);
  CHECK(KindOf("WorldMgrThunderMgr", false) == Kind::refused);
  CHECK(KindOf("Enemy_Stalchild_Dictionary", false) == Kind::refused);
  CHECK(KindOf("Npc_Malon", false) == Kind::refused);
  CHECK(KindOf("Npc_Malon", true) == Kind::refused);
  CHECK(KindOf("", false) == Kind::refused);
  CHECK(KindOf(std::string(65, 'E'), false) == Kind::refused);
}

TEST_CASE("spawn guard: a maker's budget (burst, refill, live, trial)") {
  Budget b;
  std::uint64_t now = 1'000'000;
  for (int i = 0; i < 16; ++i) CHECK(b.Take(Kind::enemy, false, 0, now) == Verdict::ok);
  CHECK(b.Take(Kind::enemy, false, 0, now) == Verdict::fast);
  now += 500'000;
  CHECK(b.Take(Kind::enemy, false, 0, now) == Verdict::ok);
  CHECK(b.Take(Kind::enemy, false, 0, now) == Verdict::fast);
  // Shots have their own budget.
  CHECK(b.Take(Kind::shot, false, 0, now) == Verdict::ok);
  CHECK(b.Take(Kind::enemy, false, 24, now + 60'000'000) == Verdict::many);
  CHECK(b.Take(Kind::enemy, true, 24, now + 60'000'000) == Verdict::ok);
  CHECK(b.Take(Kind::enemy, true, 64, now + 60'000'000) == Verdict::many);
  CHECK(b.Take(Kind::refused, true, 0, now) == Verdict::actor);
  CHECK(Text(Verdict::many) == "too many alive");
}
