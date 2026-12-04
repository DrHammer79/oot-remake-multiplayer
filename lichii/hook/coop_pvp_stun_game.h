// SPDX-License-Identifier: GPL-3.0-or-later
//
// PvP: a Deku Nut's stun of our Link, the game side (design-pvp-nut-stun phase 1; the rules: coop_pvp_stun.h).
// Our Link is asked the game's own Paralyze verb through the game's request function (main+0xc08f0) from the calc
// thread's caller (Next, CoopCallerOrders::kPvpStun), held there by Skip at the action verb wrap, and asked Wait at
// the end, as the downed crawl does (coop_dbno_body.h).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "coop_boss_native.h"
#include "coop_puppet.h"

namespace CoopPvpStunGame {

// Path B (the PvP glue, any thread): a nut's stun of our Link from P`attacker`'s strike `seq`. False: refused (one
// runs, or the stun mercy): the strike is answered `invincible`.
bool Start(std::uint8_t attacker, std::uint32_t seq);
// Whether a new stun would be refused now (one runs, or the stun mercy).
bool Refuses();
bool On();

// The PvP glue, once a frame: ends the round on PvP off, a scene change, our Link down, our form on, our Link lifted
// by another player (`carried`, gate S1: the carry owns him, no Wait); `anim` (our
// Link's main AS, when read) for the "0.5 s in" log line (N1). Logs the round's end.
void Frame(bool pvp_on, const std::optional<std::string>& scene, bool downed, bool form_on, bool carried,
           std::optional<std::string_view> anim);

// The action verb wrap (a game thread): one of the game's own requests on `bsa`. True: skip it (answer taken). Our
// Link's only (`our_link`: CoopDbno::Body::Crawl::IsOurs(bsa)); never our own call. Learns our Link's own asking node
// from its Walk / Wait, as the crawl does.
bool Skip(std::uint64_t bsa, const CoopBossNative::Request& request, bool own, bool our_link);

// The calc thread's caller (CoopSvc::AddCaller, CoopCallerOrders::kPvpStun).
std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                     std::uint64_t now_ms, std::uint64_t main_base);

}  // namespace CoopPvpStunGame
