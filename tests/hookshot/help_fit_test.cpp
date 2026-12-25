// SPDX-License-Identifier: GPL-3.0-or-later
// The left help of the Multiplayer and Lobby tabs (A386): every row's help on every page fits the caption's four lines at
// once, in English and both Chinese tables. A help that needs a second page reads as cut off for six seconds.
// Every page is walked (Page's last one is the end of the loop), so a new page or row is measured without a line here.
#include <doctest/doctest.h>

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_i18n.h"
#include "coop_lobby_tab.h"
#include "coop_native_ui.h"
#include "coop_pause_menu.h"
#include "coop_pause_tab.h"
#include "coop_text_fit.h"

namespace {

std::size_t HelpPagesOf(const std::string& text) {
    CoopPauseTab::HelpPager pager;
    (void)pager.Shown(text, 0);
    return pager.Pages();
}

// The rows a player can pick whose own words (not a name's) are wider than the row's name room: they would be cut.
std::set<std::string> g_wide;
template <typename Rows>
void Labels(const Rows& rows) {
    for (const auto& row : rows) {
        if (row.own_name || row.kind == CoopPauseMenu::RowKind::kNote || row.kind == CoopPauseMenu::RowKind::kHeading) continue;
        const std::string shown = CoopI18n::Tr(row.name);
        if (static_cast<float>(CoopNativeUi::Width(shown)) * CoopTextFit::kRowScale > CoopTextFit::kRowNameRoom) g_wide.insert(shown);
    }
}

// `read` with the menus' words in `code` ("" English).
std::set<std::string> In(const char* code, const std::function<void(std::set<std::string>&)>& read) {
    CoopI18n::ForceLanguage(code);
    std::set<std::string> out;
    read(out);
    CoopI18n::ForceLanguage(nullptr);
    out.erase(std::string());
    return out;
}

void MultiplayerHelps(std::set<std::string>& out) {
    using CoopPauseMenu::Input;
    using CoopPauseMenu::Menu;
    using CoopPauseMenu::Page;
    using State = CoopPauseMenu::Session::State;
    for (int p = 0; p <= static_cast<int>(Page::kHvRules); ++p) {
        for (int k = 0; k < 24; ++k) {
            CoopPauseMenu::Session s;
            s.state = k % 3 == 0 ? State::kOff : k % 3 == 1 ? State::kHosting : State::kJoined;
            s.hosting = k % 3 == 1, s.players = 2, s.rules = k % 3 != 0, s.dbno = k / 3 % 2 == 0;
            s.race = k >= 12;
            s.trial.state = k / 6 % 2 == 0 ? 0 : 2;
            CoopTitleMenu::Options options;
            options.voice = k / 3 % 2 == 0;
            Menu m;
            m.Show(options);
            m.SetSession(s);
            m.SetInputRows("Controller: all", "Keyboard + mouse: window in front");   // (these rows only show then)
            m.Open(static_cast<Page>(p));
            const std::size_t rows = m.view().rows.size();
            for (std::size_t r = 0; r < rows && r < 64; ++r) {
                for (const int step : {0, 1, -1}) {   // (a switch both ways: some helps say what is on now)
                    Menu at = m;
                    at.Select(r);
                    if (step != 0) at.Press(step > 0 ? Input::kRight : Input::kLeft);
                    Labels(at.view().rows);
                    if (at.page() == m.page() && !at.view().typing) out.insert(CoopI18n::Tr(at.view().help));
                }
            }
        }
    }
}

// The Lobby's pages opened as a player does, each row picked and decided on, from the top page down.
void Walk(const CoopLobbyTab::Tab& tab, int depth, std::set<std::string>& out) {
    const std::size_t rows = tab.view().rows.size();
    for (std::size_t r = 0; r < rows && r < 64; ++r) {
        CoopLobbyTab::Tab at = tab;
        at.Select(r);
        if (at.typing()) continue;
        out.insert(at.view().help);
        Labels(at.view().rows);
        const auto page = at.page();
        at.Press(CoopPauseMenu::Input::kDecide);
        if (depth > 0 && at.page() != page) Walk(at, depth - 1, out);
    }
}

void LobbyHelps(std::set<std::string>& out) {
    namespace proto = coop::protocol;
    for (int k = 0; k < 8; ++k) {
        CoopLobbyTab::Lobby l;
        l.connected = k != 7;
        if (k == 7) l.waiting = "Joining...";
        l.hosting = k % 2 == 0;
        l.max_players = 4;
        l.public_game = k / 2 % 2 == 1;
        l.race = k >= 4;
        for (std::uint8_t n = 1; n <= 3; ++n) {
            CoopLobbyTab::Player p;
            p.number = n, p.name = n == 2 ? "Saria" : "Mido", p.self = n == 1, p.host = (n == 1) == l.hosting && n < 3;
            p.colour = "blue";
            if (k >= 4) p.host_mutes = p.own_mutes = proto::lobby_mute::voice | proto::lobby_mute::chat;
            l.players.push_back(p);
        }
        l.asking = {std::string(16, 'W')};   // (its row's help says the name)
        l.whisper_targets = {2, 3};
        l.bans.received = l.bans.rules = l.hosting;
        for (std::uint16_t n = 1; n <= 3; ++n) {
            proto::LobbyBanRow b;
            b.kind = n == 1 ? proto::BanRowKind::ban : n == 2 ? proto::BanRowKind::let_in : proto::BanRowKind::turned_away;
            b.number = n == 3 ? 1 : n, b.day = 20000, b.name = "Dampe", b.ids = 2;
            if (n == 3) b.other = "Nabooru";
            l.bans.rows.push_back(b);
        }
        l.bans.total = 2;
        CoopLobbyTab::Tab tab;
        tab.Set(l);
        tab.Show();
        Walk(tab, 4, out);
    }
}

}  // namespace

TEST_CASE("help fit: every help of the Multiplayer and Lobby tabs is one page of the caption, English and Chinese (A386)") {
    CoopNativeUi::ResetFontWidths();
    g_wide.clear();
    for (const char* code : {"en", "zh-Hans", "zh-Hant"}) {
        CAPTURE(code);
        const std::set<std::string> multiplayer = In(code, MultiplayerHelps), lobby = In(code, LobbyHelps);
        CHECK(multiplayer.size() > 120);   // (the pages were walked)
        CHECK(lobby.size() > 20);
        for (const auto* helps : {&multiplayer, &lobby}) {
            for (const std::string& help : *helps) CHECK_MESSAGE(HelpPagesOf(help) == 1, "over one page: " << help);
        }
    }
    for (const std::string& row : g_wide) CHECK_MESSAGE(row.empty(), "wider than its row: " << row);
}
