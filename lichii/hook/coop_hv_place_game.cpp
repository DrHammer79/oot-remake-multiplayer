// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains setup, Phase 2 in the game (coop_hv_place_game.h).

#include "coop_hv_place_game.h"

#include <mutex>
#include <utility>

#include "common/logging.h"
#include "coop/protocol/codec.hpp"
#include "coop_hud.h"
#include "coop_hud_places.h"
#include "coop_hv_place.h"
#include "coop_teleport_game.h"

namespace CoopHvPlaceGame {
namespace {

namespace proto = coop::protocol;

// The entered bits are read again this often (a floor entered in play shows on the Place row within it).
constexpr std::uint64_t kReadEveryMs = 2000;

struct Glue {
    std::mutex mutex;
    CoopHvPlace::Mover mover;
    std::vector<std::string> lines;
    std::optional<std::uint16_t> entered;
    std::uint64_t read_ms = 0;
    bool read_once = false;
};

Glue& TheGlue() {
    static Glue glue;
    return glue;
}

const std::array<std::uint32_t, proto::kHvPlaces.size()>& FloorHashes() {
    static const auto hashes = [] {
        std::array<std::uint32_t, proto::kHvPlaces.size()> h{};
        for (std::size_t i = 0; i < h.size(); ++i) h[i] = proto::flag_hash(CoopHvPlace::FloorsFlag(i));
        return h;
    }();
    return hashes;
}

void Log(const std::vector<std::string>& lines) {
    for (const std::string& l : lines) LOG_INFO(Core, "coop: {}", l);
}

}  // namespace

void OnSetup(const proto::HvSetup& s) {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    const bool was = g.mover.Waiting();
    g.mover.Setup(s);
    if (!was && g.mover.Waiting()) LOG_INFO(Core, "coop: hv place: #{} to {} at {} once in play", s.number, s.scene, s.start);
}

void OnWelcome() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    g.mover.NewSession();
}

void OnDisconnect() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    g.mover.Drop();   // (a rejoin to this session keeps what was moved; a new session's WELCOME clears it)
    g.entered.reset();
}

void Frame(const std::optional<coop::host::PlayerReading>& reading, const ReadUInt* read_uint, std::uint64_t now_ms) {
    Glue& g = TheGlue();
    const bool in_play = reading.has_value() && reading->scene.has_value();
    // This save's entered dungeons: only with Link in play (the title and file select hold no save of ours yet).
    if (!in_play || read_uint == nullptr) {
        std::lock_guard lock(g.mutex);
        g.entered.reset();
        g.read_once = false;
    } else if (!g.read_once || now_ms - g.read_ms >= kReadEveryMs) {
        const auto& hashes = FloorHashes();
        const std::optional<std::uint16_t> bits =
            CoopHvPlace::Entered([&](std::size_t i) { return (*read_uint)(hashes[i]); });
        std::lock_guard lock(g.mutex);
        g.entered = bits;
        g.read_ms = now_ms;
        g.read_once = true;
    }
    CoopHvPlace::Mover::Facts f;
    f.in_play = in_play;
    if (in_play) {
        f.scene = *reading->scene;
        f.busy = reading->event_running.value_or(false) || reading->in_menu.value_or(false);
    }
    f.now_ms = now_ms;
    CoopHvPlace::Mover::Step step;
    {
        std::lock_guard lock(g.mutex);
        if (!g.mover.Waiting()) return;
        step = g.mover.Frame(f);
    }
    Log(step.log);
    if (step.ask && !CoopTeleport::MapChange(step.scene, step.start)) {
        std::lock_guard lock(g.mutex);
        step = g.mover.Refused();
        Log(step.log);
    }
    if (!step.chat.empty()) {
        std::lock_guard lock(g.mutex);
        if (g.lines.size() < 8) g.lines.push_back(std::move(step.chat));
    }
}

std::vector<std::string> TakeLines() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return std::exchange(g.lines, {});
}

std::optional<std::uint16_t> Entered() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.mutex);
    return g.entered;
}

std::array<std::string, proto::kHvPlaces.size()> Names() {
    std::array<std::string, proto::kHvPlaces.size()> out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::string scene(proto::kHvPlaces[i].scene);
        std::string name = CoopHud::PlaceName(scene);
        // (PlaceName falls back to the scene name made readable: the table's name reads better then)
        out[i] = name.empty() || name == CoopHudPlaces::Readable(scene) ? std::string(proto::kHvPlaces[i].name)
                                                                         : std::move(name);
    }
    return out;
}

}  // namespace CoopHvPlaceGame
