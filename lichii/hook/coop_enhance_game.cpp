// SPDX-License-Identifier: GPL-3.0-or-later
// The fights' multiplayer changes: the hook's side. The rules are coop_enhance.h's.
#include "coop_enhance_game.h"

#include <atomic>
#include <mutex>
#include <utility>
#include <variant>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop_rogue_run.h"

namespace CoopEnhance {
namespace {

namespace proto = coop::protocol;

struct Glue {
    std::mutex mutex;
    std::atomic<bool> on{false};          // the session's ENHANCE_MODE
    std::atomic<bool> connected{false};   // no session: a fight asks nobody
    std::uint8_t set_by = 0;
    Fights fights;
    std::string scene;
    std::vector<std::string> lines;

    void Line(std::string text) {
        if (lines.size() < 16) lines.push_back(std::move(text));
    }
};

Glue& TheGlue() {
    static Glue glue;
    return glue;
}

std::string ModeLine(const coop::net::Client& client, bool on, std::uint8_t set_by) {
    std::string line = std::string("Multiplayer fights are ") + (on ? "on" : "off");
    if (set_by == 0) return line;
    const auto* p = client.find_player(set_by);
    return line + " (set by " + (p != nullptr && !p->nickname.empty() ? p->nickname : "P" + std::to_string(set_by)) + ")";
}

}  // namespace

bool On() { return TheGlue().on.load(); }

Fight ForFight(const Key& key, unsigned players, bool open) {
    Glue& g = TheGlue();
    if (!g.connected.load() || CoopRogue::RunOn()) return {};   // (a Trial's waves have rules of their own)
    std::lock_guard lock(g.mutex);
    return g.fights.Ask(key, players, open || key.kind == Kind::boss_room);
}

void Hurt(const Key& key) {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    g.fights.Hurt(key);
}

void End(const Key& key) {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    g.fights.End(key);
}

bool OnChat(std::string_view text, coop::host::Session& session) {
    const auto command = Parse(text);
    if (!command) return false;
    Glue& g = TheGlue();
    std::string line;
    session.with_client([&](coop::net::Client& client) {
        if (client.state() != coop::net::State::connected) {
            line = "enhance: not connected";
        } else if (*command == Command::bad) {
            line = "enhance: /enhance on, /enhance off, or /enhance alone to see it";
        } else if (*command == Command::show) {
            std::lock_guard lock(g.mutex);
            line = ModeLine(client, g.on.load(), g.set_by) +
                   (client.hosts_rules() ? ". /enhance on or /enhance off changes it" : "");
        } else if (!client.hosts_rules()) {
            line = "enhance: only the host can change it";
        } else if (!client.send(proto::EnhanceMode{0, *command == Command::on})) {
            line = "enhance: could not be sent";
        }   // (else the server's answer to everyone shows the change)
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
        // Each connection starts with it off; the server says so when it is on. A new session starts with no fight, the
        // same one again keeps those that still run and asks for them again.
        std::lock_guard lock(g.mutex);
        g.on.store(false);
        g.connected.store(event.kind != EventKind::disconnected);
        g.set_by = 0;
        if (event.kind == EventKind::welcomed) g.fights.Clear(false);
        if (event.kind == EventKind::reconnected) g.fights.Reconnected();
        return;
    }
    if (event.kind != EventKind::message) return;
    if (const auto* m = std::get_if<proto::EnhanceMode>(&event.message)) {
        std::lock_guard lock(g.mutex);
        const bool changed = g.on.load() != m->on || m->set_by != 0;
        g.on.store(m->on);
        g.set_by = m->set_by;
        if (changed) g.Line(ModeLine(client, m->on, m->set_by));
        LOG_INFO(Core, "coop: multiplayer fights: {} (set by {})", m->on ? "on" : "off", m->set_by);
    } else if (const auto* f = std::get_if<proto::EnhanceFight>(&event.message)) {
        std::lock_guard lock(g.mutex);
        g.fights.Answer(*f);
        LOG_INFO(Core, "coop: multiplayer fights: {} {:x}: {}, {} player(s)",
                 f->kind == Kind::boss_room ? "boss room" : "enemy", f->id, f->on ? "on" : "off", f->players);
    }
}

void Frame(const std::optional<std::string>& scene, coop::host::Session* session) {
    if (session == nullptr) return;
    Glue& g = TheGlue();
    std::vector<proto::EnhanceFight> out;
    {
        std::lock_guard lock(g.mutex);
        if (scene && *scene != g.scene) {
            g.scene = *scene;
            g.fights.Clear(true);
        }
        out = g.fights.TakeOut();
    }
    if (out.empty()) return;
    session->with_client([&](coop::net::Client& client) {
        if (client.state() != coop::net::State::connected) return;
        for (const auto& m : out) client.send(m);
    });
}

std::vector<std::string> TakeLines() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return std::exchange(g.lines, {});
}

}  // namespace CoopEnhance
