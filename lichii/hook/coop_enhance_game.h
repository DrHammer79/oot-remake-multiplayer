// SPDX-License-Identifier: GPL-3.0-or-later
// The fights' multiplayer changes (coop_enhance.h), the hook's side: the session's option, /enhance in the chat, and
// the one function a fight asks.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_enhance.h"

namespace coop::host {
class Session;
}
namespace coop::net {
class Client;
struct Event;
}  // namespace coop::net

namespace CoopEnhance {

// What this fight plays with (any thread, as often as wanted). The first call is the fight's start: it asks the
// server, which gives every game in the fight the same values; they stay until End, whatever the host sets or whoever
// leaves meanwhile. `players`: how many are at an enemy's fight (a boss room's are counted by the server). The
// original fight ({false, 1}) until the answer is here, and always: solo, co-op idle, one player at the fight, the
// option off, race mode, a Trial of Courage run, an older server.
// A boss room's fight is open until the boss has lost life (told for every boss by the object walk: Hurt): asked by one
// player alone it turns to on for everyone when the next one is in it before that. An enemy's is fixed at once, unless
// `open` is given, and then the caller tells its first damage.
Fight ForFight(const Key& key, unsigned players = 1, bool open = false);
void Hurt(const Key& key);
// The fight is over in this game (won, lost, its actor gone). Leaving the scene ends all of them by itself.
void End(const Key& key);

// The session's option now, for the menu and the chat (any thread). A fight asks ForFight, never this.
bool On();

bool OnChat(std::string_view text, coop::host::Session& session);
void OnEvent(const coop::net::Event& event, coop::net::Client& client);   // the network thread
void Frame(const std::optional<std::string>& scene, coop::host::Session* session);   // the present thread
std::vector<std::string> TakeLines();   // banner notices

}  // namespace CoopEnhance
