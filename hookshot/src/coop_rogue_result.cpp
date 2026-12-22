// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage: the result card's texts and pad (coop_rogue_result.h; design-rogue-levelup P2).
#include "coop_rogue_result.h"

#include <algorithm>
#include <cstdio>

#include "coop_native_ui.h"
#include "coop_rogue_hud.h"

namespace CoopRogueResult {

namespace nui = CoopNativeUi;

std::string LinePane(int line) {
    char b[32];
    std::snprintf(b, sizeof b, "T_RogueResult_%02d", line);
    return b;
}

std::vector<std::string> Panes() {
    std::vector<std::string> p{kTextPane};
    for (int i = 0; i < kLines; ++i) p.push_back(LinePane(i));
    return p;
}

namespace {

// The name cut (at a whole character) until "<name>: <rest>" fits.
std::string PlayerLine(const std::string& name, const std::string& rest) {
    std::string n = nui::Clean(name, 64);
    while (!n.empty() && nui::Width(n + ": " + rest) > kLineWidth) {
        n.pop_back();
        while (!n.empty() && (static_cast<unsigned char>(n.back()) & 0xc0) == 0x80) n.pop_back();   // (UTF-8 tail)
        if (!n.empty() && static_cast<unsigned char>(n.back()) >= 0xc0) n.pop_back();             // (its lead)
    }
    return n + ": " + rest;
}

}  // namespace

std::vector<std::string> TextsFor(const CoopRogue::RunInfo& run, const std::vector<Player>& players,
                                  const Words& words) {
    std::vector<std::string> t;
    t.push_back(words.wave + " " + std::to_string(run.wave) + "   " + words.time + " " +
                CoopRogueHud::Clock(run.elapsed_ms) + "   " + words.defeated + " " + std::to_string(run.kills) + "   " +
                words.level + " " + std::to_string(std::max<int>(run.party_level, 1)));
    const std::size_t n = players.size();
    const std::size_t shown = n > static_cast<std::size_t>(kLines) ? kPlayers : std::min<std::size_t>(n, kLines);
    for (std::size_t i = 0; i < shown; ++i) {
        t.push_back(PlayerLine(players[i].name, std::to_string(std::max(players[i].picks, 0)) + " " + words.picks));
    }
    if (n > shown) t.push_back("+" + std::to_string(n - shown) + " " + words.more);
    while (t.size() < static_cast<std::size_t>(kLines) + 1) t.emplace_back();
    return t;
}

void See(InRun& in_run, const std::vector<Told>& told, std::uint32_t run_id) {
    for (const Told& t : told) {
        if (!t.me) continue;
        if (t.me->phase == CoopRogue::Phase::in_arena) {
            in_run[t.number] = true;
            for (const std::uint8_t seat : t.seats) in_run[seat] = true;
        } else if (CoopRogue::OutOf(*t.me, run_id)) {
            const auto out = [&in_run](std::uint8_t n) {
                if (const auto it = in_run.find(n); it != in_run.end()) it->second = false;
            };
            out(t.number);
            for (const std::uint8_t seat : t.seats) out(seat);
        }
    }
}

bool OnCard(const InRun& in_run, std::uint8_t number, int picks) {
    const auto it = in_run.find(number);
    return it != in_run.end() && (it->second || picks > 0);
}

bool Want(bool over, CoopRogueScreens::State result, CoopRogueScreens::State pick, CoopRogueScreens::State hud,
          bool game_over) {
    using St = CoopRogueScreens::State;
    if (!over) return false;
    if (result != St::none) return true;
    return pick == St::none && hud == St::none && !game_over;
}

std::uint64_t Pad::OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms,
                         const std::optional<std::uint64_t>& raw) {
    const std::uint64_t held = raw.value_or(buttons);
    held_after_ &= held;   // (let go: the game's again)
    if (!open_) return buttons & ~held_after_;
    down_ = held;
    const bool a = (held & kPadA) != 0;
    if (!a) {
        armed_ = true;       // (an A held from before the card opened does not close it)
    } else if (now_ms < ready_ms_) {
        armed_ = false;      // (nor one pressed in the guard, until let go and pressed again)
    }
    if (a && armed_) {       // (all that is down, the closing A too, is Link's only once let go)
        open_ = false;
        closed_ = true;
        held_after_ = held;
    }
    if (stick != nullptr) {
        for (int i = 0; i < 4; ++i) stick[i] = 0;
    }
    return 0;
}

}  // namespace CoopRogueResult
