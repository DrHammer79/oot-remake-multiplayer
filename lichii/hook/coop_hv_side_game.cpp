// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains, the side pick and the rounds on the network (coop_hv_side_game.h).

#include "coop_hv_side_game.h"

#include <cctype>
#include <chrono>
#include <mutex>
#include <optional>
#include <utility>
#include <variant>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop_hv_mode.h"
#include "coop_hv_place_game.h"
#include "coop_hv_seek.h"
#include "coop_hv_side.h"
#include "coop_link_sound.h"
#include "coop_rogue_run.h"

namespace CoopHvSideGame {
namespace {

namespace proto = coop::protocol;

struct Glue {
    std::mutex mutex;
    CoopHvSide::Book book;
    std::uint8_t self = 0;
    std::vector<std::string> lines;
    CoopHvSeek::LensOnce lens;    // hide and seek: our one look
    CoopHvSeek::Mistake mistake;  // hide and seek: our wrong hits

    void Line(std::string text) {
        if (lines.size() < 32) lines.push_back(std::move(text));
    }
};

Glue& TheGlue() {
    static Glue glue;   // (a new Book: every player a Hero, no round)
    return glue;
}

std::uint64_t NowMs() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

// (the glue's mutex held) Whether this Hero may see the Villain `player`: in a seek round, only disguised and through
// the one Lens look.
std::optional<bool> SeekShows(Glue& g, const proto::HvSettings& hv, std::uint8_t player) {
    if (!CoopHvSeek::Hides(CoopHvSeek::Active(hv, g.book.Running()), g.book.SideOf(g.self), g.book.SideOf(player))) {
        return std::nullopt;
    }
    return g.book.Possessing(player) && g.lens.Allow(CoopLinkSound::LensOn(), NowMs());
}

std::string NameOf(const coop::net::Client& client, std::uint8_t number) {
    if (const auto* p = client.find_player(number); p != nullptr && !p->nickname.empty()) {
        return p->nickname;
    }
    return "P" + std::to_string(number);
}

}  // namespace

bool OnChat(std::string_view text, coop::host::Session& session) {
    const auto command = CoopHvSide::Parse(text);
    if (!command) return false;
    using Kind = CoopHvSide::Command::Kind;
    if (CoopRogue::RunOn()) {   // (design-rogue-core 4.6: /side and /round refused in a run)
        Glue& g = TheGlue();
        std::lock_guard lock(g.mutex);
        g.Line(CoopRogue::kNotInRunLine);
        return true;
    }
    const proto::HvSettings hv = CoopHvMode::InForce();
    // Sides are picked while the mode is staged too: the host's Start needs a Villain (design-hv-setup-menu-0144).
    const bool sides_open = CoopHvMode::SidesOpen();
    Glue& g = TheGlue();
    std::string line;
    session.with_client([&](coop::net::Client& client) {
        const bool side = command->kind == Kind::side_show || command->kind == Kind::side ||
                          command->kind == Kind::side_bad || command->kind == Kind::side_set;
        if (client.state() != coop::net::State::connected) {
            line = side ? "side: not connected" : "round: not connected";
            return;
        }
        std::lock_guard lock(g.mutex);
        switch (command->kind) {
        case Kind::side_show: line = g.book.SideLine(client.player_number(), sides_open); return;
        case Kind::side_bad: line = "side: /side hero, /side villain, /side switch, or /side alone to see it"; return;
        case Kind::round_show: line = g.book.RoundLine(hv.on && hv.rounds); return;
        case Kind::round_bad: line = "round: /round start, /round stop, or /round alone to see it"; return;
        case Kind::side:
            if (!sides_open) {
                line = g.book.SideLine(client.player_number(), false);
            } else if (!client.send(proto::SidePick{command->side})) {
                line = "side: could not be sent";
            }
            return;   // (the server's SIDE_STATE shows the change)
        case Kind::side_set: {
            if (!client.is_host()) {
                line = "side: only the host sets another player's side";
                return;
            }
            if (!sides_open) {
                line = g.book.SideLine(client.player_number(), false);
                return;
            }
            if (!CoopHvMode::Wanted().host_sides) {
                line = "side: set Sides to Host assigns first (Game modes)";
                return;
            }
            std::uint8_t who = 0;
            for (const auto& p : client.players()) {
                std::string name = p.nickname;
                for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (command->target == "#" + std::to_string(p.number) || command->target == name) {
                    who = p.number;
                    break;
                }
            }
            if (who == 0) {
                line = "side: no player called " + command->target;
            } else if (!client.send(proto::SideSet{who, command->side})) {
                line = "side: could not be sent";
            }
            return;
        }
        case Kind::round_start:
        case Kind::round_stop: {
            if (!client.is_host()) {
                line = "round: only the host starts or stops a round";
                return;
            }
            // (a stop goes whatever the Rounds setting: a running round can always be ended)
            if (!hv.on || (command->kind == Kind::round_start && !hv.rounds)) {
                line = g.book.RoundLine(false);
                return;
            }
            if (command->kind == Kind::round_start && !g.book.AnyVillain()) {
                line = "round: pick a Villain first (/side villain)";
                return;
            }
            if (command->kind == Kind::round_start) {   // (the server drops a round outside the setup's place: say why)
                line = CoopHvPlaceGame::RoundHeld();
                if (!line.empty()) return;
            }
            proto::RoundState r;
            r.phase = command->kind == Kind::round_start ? proto::RoundPhase::running : proto::RoundPhase::none;
            if (!client.send(r)) line = "round: could not be sent";
            return;   // (the server's ROUND_STATE to all shows it)
        }
        }
    });
    if (!line.empty()) {
        std::lock_guard lock(g.mutex);
        g.Line(std::move(line));
    }
    return true;
}

void OnEvent(const coop::net::Event& event, coop::net::Client& client) {
    using coop::net::EventKind;
    Glue& g = TheGlue();
    if (event.kind == EventKind::welcomed || event.kind == EventKind::reconnected ||
        event.kind == EventKind::disconnected) {
        std::lock_guard lock(g.mutex);
        g.book.Reset();   // (each connection starts all Heroes; the server tells the rest at join)
        g.self = event.kind == EventKind::disconnected ? 0 : client.player_number();
        return;
    }
    if (event.kind != EventKind::message) return;
    if (const auto* s = std::get_if<proto::SideState>(&event.message)) {
        const bool staged = !CoopHvMode::InForce().on;
        std::lock_guard lock(g.mutex);
        g.self = client.player_number();
        for (auto& line : g.book.OnSides(*s, g.self, [&](std::uint8_t n) { return NameOf(client, n); }, staged,
                                         CoopHvMode::InForce().seek)) {
            g.Line(std::move(line));
        }
        LOG_INFO(Core, "coop: hv: sides told ({} players), ours {}", s->players.size(),
                 static_cast<int>(g.book.SideOf(g.self)));
    } else if (const auto* ps = std::get_if<proto::PossessState>(&event.message)) {
        std::lock_guard lock(g.mutex);
        g.book.OnPossess(*ps);
    } else if (const auto* sc = std::get_if<proto::HvScore>(&event.message)) {
        std::lock_guard lock(g.mutex);
        for (auto& line : g.book.OnScore(*sc, [&](std::uint8_t n) { return NameOf(client, n); })) {
            g.Line(std::move(line));
        }
    } else if (const auto* r = std::get_if<proto::RoundState>(&event.message)) {
        const bool seek = CoopHvMode::InForce().seek;
        std::lock_guard lock(g.mutex);
        const bool phase_change = r->phase != g.book.Round().phase;
        if (phase_change) g.lens.Reset();
        for (auto& line : g.book.OnRound(*r, client.player_number(), seek)) {
            g.Line(std::move(line));
        }
        if (phase_change && seek && r->phase == proto::RoundPhase::running) {
            LOG_INFO(Core, "coop: hv: hide and seek on: Villain names, map marks and spirits hidden from Heroes");
        }
        if (phase_change) {
            LOG_INFO(Core, "coop: hv: round phase {} winner {} ({} s left)", static_cast<int>(r->phase),
                     static_cast<int>(r->winner), r->seconds_left);
        }
    }
}

std::vector<std::string> TakeLines() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    std::vector<std::string> out;
    out.swap(g.lines);
    return out;
}

proto::HvSide SideOf(std::uint8_t player) {
    const bool on = CoopHvMode::InForce().on;
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.SideInForce(player, on);
}

proto::HvSide MySide() {
    const bool on = CoopHvMode::InForce().on;
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.SideInForce(g.self, on);
}

proto::HvSide PickOf(std::uint8_t player) {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.SideOf(player);
}

proto::HvSide MyPick() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.SideOf(g.self);
}

bool RoundRunning() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.Running();
}

std::size_t Heroes(std::size_t players) {
    const bool on = CoopHvMode::InForce().on;
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.book.Heroes(players, on);
}

bool TagShown(std::uint8_t player) {
    const proto::HvSettings hv = CoopHvMode::InForce();
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    if (const auto seek = SeekShows(g, hv, player)) return *seek;
    return CoopHvSide::TagShown(hv, g.book.SideOf(g.self), g.book.SideOf(player), g.book.Possessing(player),
                                CoopLinkSound::LensOn(), g.book.Revealed(player));
}

bool MapShown(std::uint8_t player) {
    const proto::HvSettings hv = CoopHvMode::InForce();
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    if (const auto seek = SeekShows(g, hv, player)) return *seek;
    return CoopHvSide::MapShown(hv, g.book.SideOf(g.self), g.book.SideOf(player), g.book.Possessing(player),
                                CoopLinkSound::LensOn(), g.book.Revealed(player));
}

bool SpiritUnseen(std::uint8_t player) {
    const proto::HvSettings hv = CoopHvMode::InForce();
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return CoopHvSeek::Hides(CoopHvSeek::Active(hv, g.book.Running()), g.book.SideOf(g.self), g.book.SideOf(player));
}

bool WrongHit(std::string_view enemy) {
    const proto::HvSettings hv = CoopHvMode::InForce();
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.mistake.Costs(CoopHvSeek::Active(hv, g.book.Running()), g.book.SideInForce(g.self, hv.on), enemy, NowMs());
}

}  // namespace CoopHvSideGame
