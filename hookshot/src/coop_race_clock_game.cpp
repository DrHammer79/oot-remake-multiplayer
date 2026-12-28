// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_race_clock_game.h"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/logging.h"
#include "coop_dbno_game.h"
#include "coop_dungeon_card_game.h"
#include "coop_enemy_forms_game.h"
#include "coop_game_clock.h"
#include "coop_hook.h"
#include "coop_i18n.h"
#include "coop_map_page.h"
#include "coop_pause_tab.h"
#include "coop_race_clock.h"
#include "coop_rogue_hud.h"
#include "coop_rogue_result.h"
#include "coop_rogue_screens.h"
#include "coop_teleport_game.h"

namespace CoopRaceClockGame {
namespace {

namespace nui = CoopNativeUi;
namespace rc = CoopRaceClock;
using St = CoopRogueScreens::State;

constexpr const char* kTitlePane = "T_GameOver_00";   // the card's title, drawn through its own capture
constexpr int kRows = 4;                             // the card's player lines (CoopRogueResult::kPlayers)

std::atomic<bool> g_counting{false}, g_card{false}, g_card_up{false};

struct State {
    std::mutex mutex;
    CoopRogueScreens::Lifetime hud_life{CoopRogueHud::kScreen, CoopRogueHud::kOwnPane};
    CoopRogueScreens::Lifetime card_life{CoopRogueResult::kScreen, CoopRogueResult::kOwnPane};
    CoopRogueHud::TextScreen hud{"race hud", CoopRogueHud::RacePanes(), nui::addr::kInfoOpenDirect,
                                 CoopRogueHud::Backs(CoopRogueHud::RacePanes())};
    CoopRogueHud::TextScreen card{"race result", CardPanes(), nui::addr::kInfoOpenMode};
    CoopRogueHud::Place hud_place;  // the HUD up under the hearts on a narrow picture, as the Trial's
    CoopRogueResult::Pad pad;
    bool cued = false;              // a countdown line of ours is on the banner
    std::uint32_t closed_run = 0;   // the race whose card was closed

    static std::vector<std::string> CardPanes() {
        auto panes = CoopRogueResult::Panes();
        panes.push_back(kTitlePane);
        return panes;
    }
};
State& The() {
    static State s;
    return s;
}

void Say(const std::vector<std::string>& lines) {
    for (const auto& l : lines) LOG_INFO(Core, "coop: {}", l);
}

std::vector<std::string> HudTexts(const rc::View& v) {
    std::string second = CoopI18n::Tr(std::to_string(v.medals) + "/6 medallions");
    if (v.counting) second = CoopI18n::Tr("Get ready!");
    if (v.finished) second = CoopI18n::Tr("Finished!");
    return CoopRogueHud::RaceTexts(rc::Clock(v.elapsed), CoopI18n::Tr(std::string("Race to ") + rc::GoalName(v.goal)),
                                   second, CoopI18n::Tr(v.split));
}

// CardPanes' order: the text pane, kRows player lines, the feats line, the action line, the title.
std::vector<std::string> CardTexts(const rc::View& v) {
    const auto lines = rc::ResultLines(v.goal, v.standings, kRows);
    std::vector<std::string> out;
    for (const auto& line : lines) out.push_back(CoopI18n::Tr(line));
    out.push_back("");
    out.push_back(CoopI18n::Tr("A: Close"));
    out.push_back(CoopI18n::Tr("Race results"));
    return out;
}

}  // namespace

bool Step(nui::Game& game, std::uint64_t now_ms, std::string_view build, bool solo) {
    State& s = The();
    std::lock_guard lock(s.mutex);
    const rc::View v = rc::Now();
    const bool on = v.on && !solo;
    const bool down = nui::PlayUiDown();   // (a scene load or the title: no screen of ours is written)
    const bool counting = on && v.counting && !down;
    g_counting.store(counting, std::memory_order_release);
    // "3, 2, 1" as the Trial's: timed lines on the banner, each for its own second.
    if (counting) {
        if (const auto c = CoopRogueHud::CountdownAt(v.left_ms); c.ms > 0) {
            nui::CueBanner(c.number == 0 ? CoopI18n::Tr("Get ready!") : std::to_string(c.number),
                           CoopGameClock::NowMs() + c.ms);
            s.cued = true;
        }
    } else if (std::exchange(s.cued, false)) {
        nui::EndCue();   // (Go, a stop or a lost link: the number goes at once)
    }

    if (s.pad.TakeClosed()) s.closed_run = v.run;
    (void)s.pad.TakeChoice();
    const bool card_due = on && v.finished && s.closed_run != v.run;
    // (not over a cutscene, a load, a menu, a talk or the game's Game Over: it would hold the pad there; nor while we
    // are down; nor beside the dungeon report, which is on the same screen: a dungeon's medallion can bring both)
    bool held = down;
    if (card_due && !down) {
        CoopHook::MapView map;
        held = (CoopHook::CurrentMapView(map) && map.event) || CoopTeleport::MapUnderway() ||
               CoopPauseTab::GameMenuUp() || CoopEnemyFormsGame::StripOpen() || CoopDungeonCardGame::CardUp() ||
               CoopDbno::OurState() != CoopDbno::State::up ||
               nui::ScreenShows(game, nui::kGameTalkVtable) || nui::ScreenShows(game, nui::kGameOverVtable);
    }
    const bool want_card = card_due && !held && s.hud_life.Now() == St::none;
    const bool want_hud = on && !card_due;

    std::optional<std::vector<std::string>> hud_texts;
    if (want_hud && s.hud_life.Now() == St::made) hud_texts = HudTexts(v);
    if (!down) {   // (TextScreen's rule: not in a load, its screen may be freed)
        s.hud.Step(game, s.hud_life.Screen(), hud_texts, now_ms);
        Say(s.hud.TakeLines());
    }
    s.hud_place.Step(game, !down && hud_texts && s.hud_life.Screen() != 0 ? s.hud.Layout() : 0,
                     CoopMapPage::HeartsBottom());
    Say(s.hud_place.TakeLines());
    s.hud_life.Step(game, want_hud, build, now_ms);
    Say(s.hud_life.TakeLines());

    std::optional<std::vector<std::string>> card_texts;
    if (want_card && s.card_life.Now() == St::made) card_texts = CardTexts(v);
    if (!down) {
        s.card.Step(game, s.card_life.Screen(), card_texts, now_ms);
        Say(s.card.TakeLines());
    }
    if (s.card.IsOpen() && !s.pad.IsOpen() && s.closed_run != v.run) {
        s.pad.Open(now_ms, {CoopRogueResult::Role::guest, false, false});
        LOG_INFO(Core, "coop: race clock: result shown");
    }
    if (!want_card || !s.card.IsOpen()) s.pad.Close();
    s.card_life.Step(game, want_card, build, now_ms);
    Say(s.card_life.TakeLines());
    if (want_card && s.card_life.Now() == St::failed) s.closed_run = v.run;   // (no card here: the clock's "Finished!" stays)
    g_card_up.store(s.card_life.Now() != St::none && s.card_life.Now() != St::failed, std::memory_order_release);
    g_card.store(s.pad.IsOpen() || s.pad.Holding(), std::memory_order_release);

    const bool hud_heap = s.hud_life.TakeHeapAsk();
    const bool card_heap = s.card_life.TakeHeapAsk();
    return hud_heap || card_heap;
}

bool CardUp() noexcept { return g_card_up.load(std::memory_order_acquire); }

std::uint64_t OpenScreen() {
    if (!CardUp()) return 0;
    State& s = The();
    std::lock_guard lock(s.mutex);
    return s.card.IsOpen() ? s.card_life.Screen() : 0;
}

bool PageOpen() noexcept {
    if (!g_card.load(std::memory_order_acquire)) return false;
    try {
        State& s = The();
        std::lock_guard lock(s.mutex);
        return s.pad.IsOpen();
    } catch (...) {
        return false;
    }
}

std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms, bool menu_up) noexcept {
    if (stick == nullptr || menu_up) return buttons;
    if (g_counting.load(std::memory_order_acquire)) {
        for (int i = 0; i < 4; ++i) stick[i] = 0;
        return 0;
    }
    if (!g_card.load(std::memory_order_acquire)) return buttons;
    try {
        State& s = The();
        std::lock_guard lock(s.mutex);
        const std::uint64_t out = s.pad.OnPad(buttons, stick, now_ms);
        g_card.store(s.pad.IsOpen() || s.pad.Holding(), std::memory_order_release);
        return out;
    } catch (...) {
        return buttons;
    }
}

}  // namespace CoopRaceClockGame
