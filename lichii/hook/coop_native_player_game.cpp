// SPDX-License-Identifier: GPL-3.0-or-later
// The real second Player, the hook's side (coop_native_player_game.h).

#include "coop_native_player_game.h"

#include <array>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop_camera.h"
#include "coop_native_guard.h"
#include "coop_native_input.h"
#include "coop_native_player.h"
#include "coop_puppet.h"

namespace CoopNativePlayerGame {
namespace {

namespace proto = coop::protocol;
using CoopNativeInput::View;

struct Glue {
    CoopPlayerInput::WrapsVerdict wraps;  // from Hookshot's world hello (SetWrapsPresent)
    std::atomic<bool> failed{false};   // this session
    CoopPlayerInput::Wraps input;
    std::mutex mutex;                  // the senders and receivers, and the view below
    CoopNativeInput::Sender sender;
    std::array<CoopNativeInput::Receiver, CoopPlayerInput::Wraps::kMaxPlayers + 1> receivers;
    View ours{};                       // our camera on the ground (present thread writes; network thread reads)
    bool connected = false;
};

Glue& TheGlue() {
    static Glue glue;
    return glue;
}

}  // namespace

bool Switch() {
    static const bool on = [] {
        const char* v = std::getenv("LICHII_COOP_NATIVE_PLAYER");
        if (v == nullptr) return true;  // row 11: on by default (owner 11-29), 0/off turns it off
        const std::string_view s(v);
        return !(s == "0" || s == "off" || s == "OFF" || s == "Off");
    }();
    return on;
}

void SetWrapsPresent(bool present) {
    CoopPuppet::SetNativeFail(&Fail);
    if (TheGlue().wraps.Set(present) && Switch()) {  // once per verdict, every world hello may call it
        if (present) {
            LOG_INFO(Core, "coop: native player: this game has the input wraps (patch 0017): a Link with the game's "
                           "own look moves as the game's own Link");
        } else {
            LOG_INFO(Core, "coop: native player: this game has no input wraps (patch 0017): every copy is the plain puppet");
        }
    }
}

bool On() {
    Glue& g = TheGlue();
    return Switch() && g.wraps.Present() && !g.failed.load(std::memory_order_relaxed);
}

bool Allowed(std::uint8_t number) {
    return number >= 1 && number <= CoopPlayerInput::Wraps::kMaxPlayers && On();
}

void Fail(std::uint8_t number, const std::string& why) {
    if (!TheGlue().failed.exchange(true)) {
        LOG_WARNING(Core, "coop: native player: P{}'s real Player {}: every copy is the plain puppet until the next "
                          "session",
                    number, why);
    }
}

int Wrap(std::uint32_t id, int phase, std::uint64_t* x, const CoopPlayerInput::Guest& guest) {
    Glue& g = TheGlue();
    if (!g.wraps.Present() || !Switch()) return 0;
    return g.input.Wrap(id, phase, x, guest);
}

void OnEvent(const coop::net::Event& event) {
    Glue& g = TheGlue();
    if (!Switch()) return;
    using coop::net::EventKind;
    if (event.kind == EventKind::player_left) {
        std::lock_guard lock(g.mutex);
        if (event.player <= CoopPlayerInput::Wraps::kMaxPlayers) g.receivers[event.player].Reset();
        return;
    }
    if (event.kind != EventKind::message) return;
    const auto* m = std::get_if<proto::PlayerInput>(&event.message);
    if (m == nullptr || m->player_number < 1 || m->player_number > CoopPlayerInput::Wraps::kMaxPlayers) return;
    std::vector<CoopPlayerInput::Frame> frames;
    {
        std::lock_guard lock(g.mutex);
        frames = g.receivers[m->player_number].Accept(*m, g.ours);
    }
    if (!frames.empty()) g.input.Receive(m->player_number, frames);
}

void Frame(coop::host::Session* session, std::uint64_t main_base) {
    Glue& g = TheGlue();
    if (!Switch() || !g.wraps.Present()) {
        CoopPuppet::SetNativeAllowed(0);
        CoopNativeGuard::ClearAll();  // no copies: the game's contact queries see only Link (patch 0053)
        return;
    }
    g.input.SetMainBase(main_base);
    // Players 1 to 16 may get the real Player while connected (Planner::NativeShows decides per player).
    CoopPuppet::SetNativeAllowed(session != nullptr && On() ? 0x1fffeu : 0u);
    std::optional<View> view;
    if (const auto cam = CoopCamera::Latest()) view = CoopNativeInput::ViewOf(cam->clip_from_world);
    // Which actor is each player's real Player here: every Player_<Age> slot of the Director that has an actor in
    // the game (creating, live or deleting), so none of them ever reads our pad (review of the first run: a copy
    // the wraps did not know got the game's own read, our buttons, and its reads went out as our Link's input).
    // Only a live one that is not parked, in a session with no failure, gets its player's input; the rest a still
    // pad. Their strays (still being deleted) a still pad too.
    std::array<std::uint64_t, CoopPlayerInput::Wraps::kMaxPlayers + 1> actors{};
    std::array<bool, CoopPlayerInput::Wraps::kMaxPlayers + 1> parked{};  // row 11 animations: no input then
    std::vector<std::uint64_t> still;
    const bool on = On();
    for (const auto& slot : CoopPuppet::TheDirector().Slots()) {
        if (slot.number < 1 || slot.number > CoopPlayerInput::Wraps::kMaxPlayers) continue;
        still.insert(still.end(), slot.stray_players.begin(), slot.stray_players.end());
        if (slot.actor == 0 || !CoopNativePlayer::IsPlayerActor(slot.actor_name) ||
            (slot.phase != CoopPuppet::Phase::creating && slot.phase != CoopPuppet::Phase::live &&
             slot.phase != CoopPuppet::Phase::deleting)) {
            continue;
        }
        actors[slot.number] = slot.actor;
        parked[slot.number] = slot.parked || slot.phase != CoopPuppet::Phase::live || !on;
    }
    g.input.SetStill(still);
    for (std::uint8_t n = 1; n <= CoopPlayerInput::Wraps::kMaxPlayers; ++n) {
        g.input.SetParked(n, parked[n]);
        g.input.SetRemote(n, actors[n]);
    }
    // Row 11 G1: a player with no real Player in the game here has no copy table listed (the Director lists the
    // present remote ones, coop_puppet.cpp); one still being deleted, or of a failed session, stays listed until
    // its actor is gone, so the game's queries never take it for the player meanwhile.
    for (std::uint8_t n = 1; n <= CoopNativeGuard::kSlots; ++n) {
        if (n > CoopPlayerInput::Wraps::kMaxPlayers || actors[n] == 0) CoopNativeGuard::Clear(n);
    }
    // Row 353: the events a copy asked for that the event-request wrap refused (coop_native_guard.h).
    for (const std::string& line : CoopNativeGuard::TakeRefusedLines()) {
        LOG_INFO(Core, "coop: native player: {}", line);
    }

    auto local = g.input.TakeLocal();
    std::optional<proto::PlayerInput> send;
    {
        std::lock_guard lock(g.mutex);
        g.ours = view.value_or(View{});
        if (session == nullptr) {
            if (g.connected) {
                g.sender.Reset();
                for (auto& r : g.receivers) r.Reset();
                g.failed.store(false);  // the next session tries the real Player again
            }
            g.connected = false;
            return;
        }
        g.connected = true;
        g.sender.Push(local);
        send = g.sender.Make(g.ours);
    }
    if (send) {
        session->with_client([&](coop::net::Client& client) { client.send(*send); });
    }
}

}  // namespace CoopNativePlayerGame
