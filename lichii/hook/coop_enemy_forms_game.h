// SPDX-License-Identifier: GPL-3.0-or-later
//
// Enemy forms (row 342, docs/enemy-forms.md), the game's side. The rules are in coop_enemy_forms.h; this file hands
// them the game, solo as in a session (nothing here needs Host or Join):
// - the pad hook (the game's input thread) watches D-pad Down (DownButton) and, while a form is on, keeps the pad from
//   Link (only the pause buttons and the camera stick reach the game) and gives the stick, B/Y and A to the driver;
// - the module frame (present thread) runs the Session: the form copy is asked from the copy director
//   (CoopSpawn::Director::SetForms, the game's own create of the pack's CoopForm_Stalchild at Link's place) and
//   dropped (the director's delete) when the player is back to Link;
// - the caller (calc thread, CoopCallerOrders::kEnemyForms) finds our Link, reads his life and do action, hides him
//   (the actor's shown bit and his gear pieces, as coop_char_colours.h), puts him on the form's place each frame with
//   the game's physics-aware setter (CoopPuppet::addr::kSetMatrix), sets the form's kept brain verb once (its own
//   event-and-hidden AI, so it names a node), and asks the driver's moves through the game's request action verb
//   (CoopBossNative::addr::kRequestActionVerb) with that node;
// - the action verb wrap (hookshot, any game thread) learns the form's own AI node and, once the form is driven,
//   answers its own AI's other asks as taken (the world's falls, landings, hit reactions and death still run).
// Any part missing (no form actor in the pack, the create refused, no node, no camera, the cave off) leaves plain Link.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "coop_boss_native.h"

namespace CoopEnemyFormsGame {

// The SchedulerParam brain verb the form keeps (tools/puppet_pack/enemy_forms.py FORM_KEEP_BRAIN_VERBS: murmur3 of
// the verb's name, BSA/SchedulerParam/Enemy_Stalchild -> EnemyBase_EventAIAndHidden).
inline constexpr std::uint32_t kKeptBrainVerb = 1811304898u;

// The pad's buttons as the hook gets them (hookshot/src/coop_pause_tab.h kPad*, coop_dbno.h pad::).
namespace pad {
inline constexpr std::uint64_t a = 1ull << 0;
inline constexpr std::uint64_t b = 1ull << 1;
inline constexpr std::uint64_t y = 1ull << 3;      // the sword (coop_dbno.h pad::revive's note)
inline constexpr std::uint64_t plus = 1ull << 10;
inline constexpr std::uint64_t minus = 1ull << 11;
inline constexpr std::uint64_t down = 1ull << 15;  // D-pad Down
inline constexpr std::uint64_t stick_l_dirs = 0xFull << 16;
inline constexpr std::uint64_t stick_r_dirs = 0xFull << 20;
inline constexpr float kStickMax = 32767.0f;       // (the play-test bridge's MoveHold::Apply scale)
}  // namespace pad

// The pad hook (the game's input thread), after down but not out: what the game gets.
std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms) noexcept;

// The module frame (present thread), every frame, co-op on or off. main_base 0: no game.
// `adult`: the player reading's age (none: not read); its life comes from CoopObjects::OurLinkLife (a session's walk).
void Frame(std::uint64_t main_base, const std::optional<std::string>& scene, bool event, bool menu,
           std::optional<bool> adult, std::uint64_t now_ms);

// The action verb wrap (any game thread): true when the request was the form's own AI's and is answered `*answer`
// without the game (the form is driven by the pad).
bool IsForm(std::uint64_t bsa) noexcept;
bool OnRequest(std::uint64_t bsa, const CoopBossNative::Request& request, bool own, std::uint64_t* answer);

}  // namespace CoopEnemyFormsGame
