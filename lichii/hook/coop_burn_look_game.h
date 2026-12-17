// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-rogue-stun-burn-0145 B1 / B2: the game side of the burn look (coop_burn_look.h): its svc caller (registered at
// the first listed body: none listed = no caller, no read, no call), the facts it reads (the actor present, its
// Condition bit 0) and its lines in the log.
#pragma once

#include <cstdint>
#include <string>

namespace CoopBurnLookGame {

// B1: CoopRogueItemsGame's StartCond asked Burning (type 0) on our own enemy 'actor' ('main': the game's main base).
void Owner(std::uint64_t actor, std::string name, std::uint64_t main);

}  // namespace CoopBurnLookGame
