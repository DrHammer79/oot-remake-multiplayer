// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop/protocol/spawn_guard.hpp"

#include <algorithm>
#include <array>

namespace coop::protocol::spawn_guard {

namespace {

constexpr std::size_t kMaxActorChars = 64;

// coop_spawn.cpp kKinds (a player's shots and thrown items; FaroreWindWarpPoint rides as a projectile).
constexpr std::array<std::string_view, 11> kPlayerShots{{
    "Item_Bomb", "Item_Bombchu", "Item_DekuNut", "Shootable_DekuSeed", "NormalArrow", "Weapon_Boomerang",
    "Shootable_Hook", "Shootable_HookLong", "Weapon_Lure", "Weapon_SinkingLure", "FaroreWindWarpPoint",
}};
// coop_enemy_shots.cpp kShots + kBossShots (prefixes).
constexpr std::array<std::string_view, 17> kEnemyShotPrefixes{{
    "Octorok_Bullet", "Dodongo_Bullet_", "DungeonBossDodongo_Bullet_", "ScrubDeku_DekuNut", "ScrubForestStage_DekuNut",
    "SkullKid_Bullet", "PoeHyrule_Bullet_", "FlareDancer_Bullet_", "DungeonBossGanondrof_Bullet_",
    "DungeonBossPhantomGanon_Bullet_", "PhantomGanon_Bullet_", "Enemy_MoblinClub_ShockWave", "Twinrova_Bullet_",
    "KotakeKoumeTwinrova_Bullet_", "Ganon_Bullet_", "Ganondorf_Bullet_", "DungeonBossGanon_Bullet_",
}};
// coop_holders.inc children (a made child named by its maker slot).
constexpr std::array<std::string_view, 38> kSlotChildren{{
    "Enemy_Biri", "Enemy_DeadHand_Hand", "Enemy_Dekubaba_DekuStickDrop", "Enemy_Dekubaba_Withered_DekuStickDrop",
    "Enemy_Dodongo_Attention", "Enemy_DungeonBoss_Barinade_Arm", "Enemy_DungeonBoss_Barinade_Attention",
    "Enemy_DungeonBoss_Barinade_Jellyfish", "Enemy_DungeonBoss_BongoBongo_LeftHand",
    "Enemy_DungeonBoss_BongoBongo_RightHand", "Enemy_DungeonBoss_Dodongo_Attention_RollingCenter",
    "Enemy_DungeonBoss_Dodongo_SpawnBabyDodongo", "Enemy_DungeonBoss_Dodongo_Attention",
    "Enemy_DungeonBoss_Ganon_Attention", "WorldMgrThunderMgr", "Enemy_DungeonBoss_Ganon_LegAttention",
    "Enemy_DungeonBoss_Gohma_Egg", "Enemy_Gohma_Larva", "Enemy_DungeonBoss_Morpha_Attention",
    "Enemy_DungeonBoss_Morpha_Attention_Spin", "Enemy_DungeonBoss_Morpha_Tentacle", "Enemy_PhantomGanonHorse",
    "DungeonBossVolvagia_Appear_Sign", "Enemy_Floormaster_Little", "Enemy_Floormaster_Little_Truth",
    "Enemy_GhostPicturePerformer_PhantomGanonHorse", "Enemy_GhostPicturePerformer_PhantomGanonHorse_Imitation",
    "Enemy_Leever", "Enemy_Shabom_BigOctoChild", "Enemy_MiddleBoss_BigOcto_Attention",
    "Enemy_MiddleBoss_FlareDancer_FireBody", "Enemy_MiddleBoss_Poe_Meg_Dummy", "Weapon_PoeSisters_Meg_Torch",
    "Weapon_PoeCantera", "Weapon_PoeBigCantera", "Enemy_Tailpasaran_Attention", "Enemy_Scrub_Business_Seed",
    "Enemy_Gohma_Egg",
}};
// coop_objects_sync.cpp MinionMaker (made by a boss in its fight, shared by the boss's owner).
constexpr std::array<std::string_view, 6> kBossMinions{{
    "Enemy_DungeonBoss_Dodongo_SpawnBabyDodongo", "Enemy_Shabom_BigOctoChild", "Enemy_DungeonBoss_Gohma_Egg",
    "Enemy_BabyDodongo", "Enemy_MiddleBoss_Poe_Meg_Dummy", "Enemy_Gohma_Larva",
}};

bool In(std::span<const std::string_view> list, std::string_view name) {
  return std::find(list.begin(), list.end(), name) != list.end();
}

}  // namespace

std::span<const std::string_view> PlayerShots() { return kPlayerShots; }
std::span<const std::string_view> EnemyShotPrefixes() { return kEnemyShotPrefixes; }
std::span<const std::string_view> SlotChildren() { return kSlotChildren; }
std::span<const std::string_view> BossMinions() { return kBossMinions; }

Kind KindOf(std::string_view actor, bool by_slot) {
  if (actor.empty() || actor.size() > kMaxActorChars) return Kind::refused;
  if (In(kPlayerShots, actor)) return Kind::shot;
  if (actor.starts_with("Obj_BombFlower_A_0") || actor.starts_with("Obj_BombFlower_Fruit")) return Kind::shot;
  if (!actor.ends_with("_MirrorShieldReflect")) {
    for (const std::string_view p : kEnemyShotPrefixes) {
      if (actor.starts_with(p)) return Kind::shot;
    }
  }
  // A boss part or an object a maker holds: only as its maker's slot child (without one, the rules below).
  if (by_slot && In(kSlotChildren, actor)) return Kind::enemy;
  if (In(kBossMinions, actor)) return Kind::enemy;
  if (!actor.starts_with("Enemy_")) return Kind::refused;  // an NPC, an object, a horse: never made for the others
  if (actor.find("_Dictionary") != std::string_view::npos) return Kind::refused;  // the picture book's
  // A boss or mini-boss body, its battle manager: the boss sync's own, never a made spawn.
  if (actor.starts_with("Enemy_DungeonBoss_") || actor.starts_with("Enemy_MiddleBoss_") ||
      actor == "Enemy_KotakeKoumeBattleManager") {
    return Kind::refused;
  }
  return Kind::enemy;
}

Limits LimitsFor(Kind kind, bool trial) {
  switch (kind) {
    case Kind::shot:
      return {64, 48, 50'000};  // a bomb chain, a boss barrage: 20 a second after a burst of 48
    case Kind::enemy:
      // Normal play: a roller's night horde (CoopDifficulty::Horde::kMostAlive 18) and a scene's run-time spawns.
      // A Trial run: its waves (field arena caps, two /rogue make lines of 24).
      return trial ? Limits{64, 32, 125'000} : Limits{24, 16, 500'000};
    case Kind::refused:
      break;
  }
  return {};
}

std::string_view Text(Verdict v) {
  switch (v) {
    case Verdict::ok:
      return "ok";
    case Verdict::actor:
      return "actor not allowed";
    case Verdict::many:
      return "too many alive";
    case Verdict::fast:
      return "too fast";
  }
  return "?";
}

Verdict Budget::Take(Kind kind, bool trial, std::size_t live, std::uint64_t now_us) {
  if (kind == Kind::refused) return Verdict::actor;
  const Limits l = LimitsFor(kind, trial);
  if (live >= l.live) return Verdict::many;
  std::uint64_t& due = kind == Kind::shot ? shot_due_us_ : enemy_due_us_;
  const std::uint64_t from = std::max(due, now_us);
  if (from - now_us > l.refill_us * (l.burst - 1)) return Verdict::fast;
  due = from + l.refill_us;
  return Verdict::ok;
}

}  // namespace coop::protocol::spawn_guard
