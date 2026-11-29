// SPDX-License-Identifier: GPL-3.0-or-later
//
// Enemy forms (row 342, docs/enemy-forms.md): the kinds a player can turn into, one row each: the enemy, the pack's
// form actor made from it (tools/puppet_pack/enemy_forms.py KINDS, the same rows: tests/test_enemy_forms.py checks
// them against this file) and the driver's verb map, i.e. which of the enemy's own moves the pad asks.
//
// Every verb here is one the enemy's own AI asks (an ActionVerb of an ExecuteBSAInvokeActionVerbWithArgs node, or of
// an ActionSeq_Simple container, read from the romfs: the actor's pack and Pack/AI.Global.Product.111.pack.zs), so
// the move is one its action root plays from a request like ours; each verb's command name is also checked at pack
// time against the enemy's action root (BSAParam ActionSlotMainAin): a kind whose data does not match is left out of
// the pack, so FormActorFor never makes it. Verb numbers: the game's action verb enum (coop_enemy_forms.h top), its
// names in decompressed main at file offset 0x3eea566: 1 Walk, 3 Strafe, 4 Run, 9 BackStep, 10 BackFlip, 13 Jump,
// 22 Turn, 40 Wait, 72 LookAround, 73 Search, 95 Appear, 96 Disappear, 112 BasicAttack, 116 RushAttack.
//
// What each kind's own fight AI asks (the brain verb LandBattle, 860217336, kDrivenBrainVerb: its container is the
// one the form is held in, and its AI names the node our moves are asked with):
// - Stalchild: Enemy_Stalchild_LandBattle.actionseq.root (its pack): 1, 40, 96, 112.
// - Moblin with club: Enemy_Moblin_Club_LandBattle.actionseq.root (its pack, ActionSeq_Minimal): 40, 73, 112.
// - Moblin (spear): Enemy_Moblin_LandBattle is one ActionSeq_Simple (AI.Global Simple.actionseq.root, one ask node)
//   whose ActionVerb is murmur3 3836558207 = "RushAttack"; its patrol (Enemy_Moblin_Patrol_Turn.actionseq.root, its
//   pack) asks 72, 22, 1.
// - Stalfos: AI.Global Enemy_Stalfos_LandBattle.actionseq.root (14 ask nodes): 3, 4, 8, 9, 13, 22, 40, 80, 112.
// - Wolfos: AI.Global Enemy_Wolfos_LandBattle.actionseq.root (19 ask nodes): 1, 4, 9, 10, 13, 22, 31, 40, 112, 174,
//   188, 202.
// Every ask node passes a TargetPos (the node's input of that name, same files): the moves get a place ahead of the
// form (`places`), where the enemy's AI puts its foe. Variations (SideStep:Left, Jump:ToBehind) are not asked: only
// verbs with a plain command.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace CoopEnemyForms {

// Which Link may turn into the kind (the Stalchild: the child's night enemy, P1's rule; the others are met by both).
enum class Age : std::uint8_t { child, any };
// What A does: `hide` asks a_verb (sink) and, sunk, a_back (rise), the stick and B doing nothing while sunk (the
// Stalchild's Disappear/Appear); `move` asks a_verb as one more move, like B.
enum class APress : std::uint8_t { hide, move };

struct Kind {
    std::string_view enemy;
    std::string_view actor;
    Age age = Age::any;
    std::int32_t walk = 1;         // stick
    std::int32_t run = 4;          // stick pushed far (0: walk only)
    std::int32_t attack = 0;       // B or Y
    std::uint64_t attack_ms = 0;   // the stick waits this long after a taken attack (the game's verb ends itself)
    APress a_press = APress::move;
    std::int32_t a_verb = 0;       // A (0: nothing)
    std::int32_t a_back = 0;       // A while sunk (hide only)
    std::uint64_t a_ms = 0;
    std::int32_t r_verb = 0;       // R (0: nothing)
    std::uint64_t r_ms = 0;
    bool places = true;            // attack, A and R are asked with a place ahead (false: no place, P1's Stalchild)
    float reach_m = 2.0f;          // ... this far ahead along the stick, else the last walk, else the camera
    // The museum's framing radius (the kind's Enemy_*_Dictionary EnemyDictionaryParam CharacterBoundingRadius):
    // the camera distance the design wants for big forms. NOT used yet: no camera distance setter is cited.
    float camera_radius_m = 0;
};

// The rows (tools/puppet_pack/enemy_forms.py KINDS). Row 0 is the default kind (P1's Stalchild, unchanged); the
// others are made only once a kind is chosen (CoopEnemyFormsGame::ChooseKind, the swap strip's pick).
inline constexpr std::array<Kind, 5> kKinds{{
    {.enemy = "Enemy_Stalchild", .actor = "CoopForm_Stalchild", .age = Age::child, .walk = 1, .run = 4,
     .attack = 112, .attack_ms = 900, .a_press = APress::hide, .a_verb = 96, .a_back = 95, .a_ms = 1200,
     .r_verb = 0, .r_ms = 0, .places = false, .reach_m = 2.0f, .camera_radius_m = 2.3f},
    {.enemy = "Enemy_Moblin_Club", .actor = "CoopForm_Moblin_Club", .age = Age::any, .walk = 1, .run = 4,
     .attack = 112, .attack_ms = 1500, .a_press = APress::move, .a_verb = 73, .a_back = 0, .a_ms = 1500,
     .r_verb = 0, .r_ms = 0, .places = true, .reach_m = 2.5f, .camera_radius_m = 3.6f},
    {.enemy = "Enemy_Moblin", .actor = "CoopForm_Moblin", .age = Age::any, .walk = 1, .run = 4,
     .attack = 116, .attack_ms = 1500, .a_press = APress::move, .a_verb = 72, .a_back = 0, .a_ms = 1500,
     .r_verb = 0, .r_ms = 0, .places = true, .reach_m = 4.0f, .camera_radius_m = 3.8f},
    {.enemy = "Enemy_Stalfos", .actor = "CoopForm_Stalfos", .age = Age::any, .walk = 1, .run = 4,
     .attack = 112, .attack_ms = 1200, .a_press = APress::move, .a_verb = 13, .a_back = 0, .a_ms = 1200,
     .r_verb = 9, .r_ms = 800, .places = true, .reach_m = 2.0f, .camera_radius_m = 2.5f},
    {.enemy = "Enemy_Wolfos", .actor = "CoopForm_Wolfos", .age = Age::any, .walk = 1, .run = 4,
     .attack = 112, .attack_ms = 1000, .a_press = APress::move, .a_verb = 13, .a_back = 0, .a_ms = 1200,
     .r_verb = 10, .r_ms = 900, .places = true, .reach_m = 2.0f, .camera_radius_m = 2.0f},
}};

// The row of form actor `actor` (none: not a kind).
constexpr const Kind* KindOf(std::string_view actor) {
    for (const Kind& k : kKinds) {
        if (k.actor == actor) {
            return &k;
        }
    }
    return nullptr;
}

constexpr bool AgeFits(const Kind& k, bool child) { return k.age == Age::any || child; }

}  // namespace CoopEnemyForms
