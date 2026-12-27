// SPDX-License-Identifier: GPL-3.0-or-later
// Every row, value, help, title and prompt of co-op's menus, in both Chinese tables: nothing may be left in English,
// whole or half (A390). The walk opens every page of the pause menu in many sessions, steps every choice, and does the
// same for the Lobby tab; a new row with no Chinese line fails here.
#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "coop_i18n.h"
#include "coop_lobby_tab.h"
#include "coop_pause_menu.h"
#include "coop_pause_tab.h"

using namespace CoopPauseMenu;

namespace {

// Latin words a Chinese line may hold: names of products, keys, commands and units.
const std::set<std::string>& Allowed() {
    static const std::set<std::string> words{
        "Discord", "Steam", "Longshot", "Squadala", "Boss", "BOSS", "PC", "IP", "UDP", "VPN", "NPC", "NG", "HV",
        "ms", "GB", "RAM", "Xbox", "Insert", "LAN", "Join", "bat", "Start", "Enter", "Esc", "Tab", "Shift", "Ctrl",
        "Alt", "ZL", "ZR", "Hookshot", "Snail", "Success", "Tailscale", "Hamachi", "Radmin", "PvP", "Triforce",
        // names the walk itself feeds in (players, rooms, addresses, models, devices)
        "Saria", "Mido", "Nabooru", "forest", "hill", "SSLink", "Kid", "Zelda", "squadala", "relay", "example",
        "net", "Wireless", "Controller", "USB", "Mic", "New", "Game", "Over", "voice", "chat", "always", "coop",
        "models", "ini", "Host", "ZeroTier", "WireGuard", "ABC", "PvE",
    };
    return words;
}

// The first Latin word of `text` that is not allowed, "" when there is none. A command ("/teleport <player>") is typed
// as it is, so it is taken out first.
std::string Latin(const std::string& text) {
    std::string t;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '/' && i + 1 < text.size() && std::islower(static_cast<unsigned char>(text[i + 1]))) {
            ++i;
            // the command and what is typed after it, up to the Chinese that follows
            while (i < text.size() && static_cast<unsigned char>(text[i]) < 0x80 && text[i] != ',' && text[i] != '.') ++i;
            continue;
        }
        t += text[i++];
    }
    std::string word;
    for (std::size_t i = 0; i <= t.size(); ++i) {
        const unsigned char c = i < t.size() ? static_cast<unsigned char>(t[i]) : 0;
        if (c < 0x80 && std::isalpha(c)) {
            word += static_cast<char>(c);
            continue;
        }
        // (a made-up room name, "forest-4821")
        const bool room = i + 1 < t.size() && t[i] == '-' && std::isdigit(static_cast<unsigned char>(t[i + 1]));
        if (word.size() > 1 && !room && Allowed().count(word) == 0) return word;
        word.clear();
    }
    return {};
}

struct Walk {
    const char* code;
    const CoopI18n::Lang* lang;
    std::map<std::string, std::string> bad;   // shown -> where it was seen and its English

    void Check(const std::string& where, const std::string& en, const std::string& shown) {
        // (the quick chat lines are sent to the others as they are)
        static const std::set<std::string> sent{"Hi!", "Follow me!", "Wait for me!", "Thanks!"};
        if (shown.empty() || sent.count(en) != 0 || Latin(shown).empty()) return;
        bad.emplace(shown, where + " | en: " + en);
    }

    // The menu's view in English and in `code` (the same state), piece by piece.
    template <class Model>
    void Look(const std::string& where, const Model& m) {
        CoopI18n::ForceLanguage("en");
        const auto e = m.view();
        CoopI18n::ForceLanguage(code);
        const auto v = m.view();
        for (std::size_t i = 0; i < v.rows.size(); ++i) {
            const Row& r = v.rows[i];
            const Row& o = i < e.rows.size() ? e.rows[i] : r;
            Check(where + " row", o.name, r.own_name ? r.name : CoopI18n::Tr(lang, r.name));
            if (!r.value.empty()) Check(where + " value of " + o.name, o.value, r.own_value ? r.value : CoopI18n::Tr(lang, r.value));
        }
        Check(where + " help", e.help, CoopI18n::Tr(lang, v.help));
        Check(where + " title", e.title, v.title);
        Check(where + " help title", e.help_title, CoopI18n::Tr(lang, v.help_title));
        Check(where + " A", e.confirm, CoopI18n::Tr(lang, v.confirm));
        Check(where + " change", e.change, CoopI18n::Tr(lang, v.change));
        Check(where + " back", e.back, CoopI18n::Tr(lang, v.back));
        Check(where + " gold", e.gold, CoopI18n::Tr(lang, v.gold));
    }
};

std::vector<Session> Sessions() {
    using State = Session::State;
    std::vector<Session> out;
    Session s;
    out.push_back(s);
    s.state = State::kFailed, out.push_back(s);
    s = {}, s.by_launcher = true, s.players = 2, out.push_back(s);
    s = {}, s.state = State::kStarting, s.hosting = true, out.push_back(s);
    s = {}, s.state = State::kHosting, s.hosting = true, s.rules = true, s.players = 3, s.code = "ABC-123";
    s.password = "xx", s.asking = {"Mido", "Saria"};
    out.push_back(s);
    s.public_game = true, s.pvp = true, s.party_wait = true, s.race = true, out.push_back(s);
    s = {}, s.state = State::kJoining, out.push_back(s);
    s = {}, s.state = State::kWaitHost, out.push_back(s);
    s = {}, s.state = State::kJoined, s.rules = true, s.players = 2, out.push_back(s);
    s.host_now = true, out.push_back(s);
    s.host_now = false, s.leave_to_title = true, s.title_row = true, out.push_back(s);
    s = {}, s.state = State::kJoined, s.no_host = true, s.rules = true, s.players = 2, out.push_back(s);
    // Join a game while the player's own file is loaded (the rows say the game is saved first)
    s = {}, s.save_first = true, out.push_back(s);
    s.saving = true, out.push_back(s);
    s.saving = false, s.unsaved = true, out.push_back(s);
    return out;
}

void Feed(Menu& m, const Session& s, bool title, int local_player) {
    CoopTitleMenu::Options o;
    o.name = "Saria";
    m.Show(o);
    m.SetTitle(title);
    m.SetSession(s);
    LocalGames l;
    l.offered = true;
    l.player = local_player;
    m.SetLocal(l);
    DifficultyState d;
    d.connected = true;
    d.can_edit = s.hosting;
    m.SetDifficulty(d, 2);
    m.SetCharacterAges(true, true, -1, 2, {{0, "Link"}, {2, "Saria"}});
    m.SetModels({"SSLink", "Kid2"}, "sslink");
    m.SetNgPlus(1, 2, 20);
    m.SetInputRows("Controller: Wireless Controller", "Keyboard and mouse: Off");
    m.SetMicrophones(std::vector<std::string>{"USB Mic"});
    Menu::Found lan{"Saria", "1/4", "192.168.1.5", 0, true, "Saria", 1, 4, true, false, false};
    m.SetFound({lan}, "");
}

}  // namespace

TEST_CASE("coop i18n walk: the pause menu has no English left in Chinese") {
    for (const char* code : {"zh-Hans", "zh-Hant"}) {
        Walk walk{code, CoopI18n::ForCode(code), {}};
        REQUIRE(walk.lang != nullptr);
        const std::vector<Session> sessions = Sessions();
        for (std::size_t si = 0; si < sessions.size(); ++si) {
            for (const bool title : {false, true}) {
                for (int p = 0; p <= static_cast<int>(Page::kHvRules); ++p) {
                    if (static_cast<Page>(p) == Page::kQuestion) continue;
                    Menu m;
                    CoopI18n::ForceLanguage("en");
                    Feed(m, sessions[si], title, 0);
                    m.Open(static_cast<Page>(p));
                    const std::string where = "page " + std::to_string(p) + " session " + std::to_string(si) +
                                              (title ? " title" : "");
                    walk.Look(where, m);
                    const std::size_t rows = m.view().rows.size();
                    for (std::size_t i = 0; i < rows; ++i) {
                        Menu at = m;
                        at.Select(i);
                        walk.Look(where, at);
                        // every value a choice or a toggle can show, and the rows it brings
                        const View v = at.view();
                        if (i < v.rows.size() && (v.rows[i].left || v.rows[i].right) &&
                            v.rows[i].kind != RowKind::kAction) {
                            for (int step = 0; step < 12; ++step) {
                                at.Press(Input::kRight);
                                at.TakeRequest();
                                walk.Look(where, at);
                            }
                        } else if (i < v.rows.size() && v.rows[i].kind == RowKind::kToggle) {
                            at.Press(Input::kDecide);
                            at.TakeRequest();
                            walk.Look(where, at);
                        }
                    }
                }
            }
        }
        CoopI18n::ForceLanguage(nullptr);
        std::string all;
        for (const auto& [shown, where] : walk.bad) all += "\n" + shown + "  <=  " + where;
        CHECK_MESSAGE(walk.bad.empty(), code << " " << walk.bad.size() << " lines:" << all);
    }
}

// Start's help on the Heroes vs Villains page is the server's first failing check, alone for the host and after "Only
// the host starts it." for a guest: every line of the check, the player's own and another's.
TEST_CASE("coop i18n walk: every reason Heroes vs Villains cannot start is in Chinese") {
    namespace proto = coop::protocol;
    for (const char* code : {"zh-Hans", "zh-Hant"}) {
        Walk walk{code, CoopI18n::ForCode(code), {}};
        std::vector<proto::HvPreflight> checks;
        for (std::uint16_t bit = 1; bit <= proto::kHvCheckAll; bit = static_cast<std::uint16_t>(bit << 1)) {
            for (const std::uint8_t who : {std::uint8_t{1}, std::uint8_t{2}}) {
                proto::HvPreflight p;
                p.players.push_back({who, bit});
                checks.push_back(p);
            }
        }
        for (const std::uint8_t bit : {proto::kHvSessionRace, proto::kHvSessionSides, proto::kHvSessionAlone,
                                       proto::kHvSessionPlace}) {
            proto::HvPreflight p;
            p.session = bit;
            checks.push_back(p);
        }
        checks.push_back({});   // (every check passed: the Place's own two reasons, with no save and not yet entered)
        checks.push_back({});
        // (Join a game's save-first helps sit behind a typed room, a last game or a public list: checked as they are;
        // the Rules row's presets)
        std::vector<const char*> plain{kJoinSavesHelp, kPasteSavesHelp, kRejoinSavesHelp};
        for (const auto& name : proto::kHvPresetNames) plain.push_back(name);
        for (const char* en : plain) {
            walk.Check("as is", en, CoopI18n::Tr(walk.lang, en));
        }
        for (std::size_t c = 0; c < checks.size(); ++c) {
            const proto::HvPreflight& p = checks[c];
            for (const bool host : {false, true}) {
                Session s;
                s.state = host ? Session::State::kHosting : Session::State::kJoined;
                s.hosting = host, s.rules = true, s.players = 2, s.self_number = 1;
                s.hv.on = true;
                s.hv_stage = proto::HvStage::staged;
                s.hv_preflight = p;
                Menu m;
                CoopI18n::ForceLanguage("en");
                Feed(m, s, false, 0);
                if (host) {   // (the host's page reads its own settings: the mode on, or there is no Start)
                    CoopTitleMenu::Options o;
                    o.name = "Saria", o.hv.on = true;
                    if (p.players.empty() && p.session == 0) o.hv.place = "ForestTemple";
                    if (c + 1 == checks.size()) s.hv_entered = 0;
                    m.Show(o);
                    m.SetSession(s);
                }
                m.Open(Page::kHvSetup);
                for (std::size_t i = 0; i < m.view().rows.size(); ++i) {
                    Menu at = m;
                    at.Select(i);
                    walk.Look(host ? "hv setup, host" : "hv setup, guest", at);
                }
            }
        }
        CoopI18n::ForceLanguage(nullptr);
        std::string all;
        for (const auto& [shown, where] : walk.bad) all += "\n" + shown + "  <=  " + where;
        CHECK_MESSAGE(walk.bad.empty(), code << " " << walk.bad.size() << " lines:" << all);
    }
}

// The setup page in the states its own checks above never open, and its Players and Checklist pages.
TEST_CASE("coop i18n walk: the Heroes vs Villains setup's pages and states are in Chinese") {
    namespace proto = coop::protocol;
    for (const char* code : {"zh-Hans", "zh-Hant"}) {
        Walk walk{code, CoopI18n::ForCode(code), {}};
        std::vector<std::optional<proto::HvPreflight>> checks{std::nullopt};
        checks.emplace_back(proto::HvPreflight{});   // (every check passed, both players listed below)
        checks.back()->players = {{1, 0}, {2, 0}};
        for (std::uint16_t bit = 1; bit <= proto::kHvCheckAll; bit = static_cast<std::uint16_t>(bit << 1)) {
            proto::HvPreflight p;
            p.players = {{1, bit}, {2, bit}};
            checks.emplace_back(p);   // (no session rows: the page holds 5, and the player rows must be on it)
        }
        checks.emplace_back(proto::HvPreflight{});
        checks.back()->session = static_cast<std::uint8_t>(proto::kHvSessionRace | proto::kHvSessionSides |
                                                           proto::kHvSessionAlone | proto::kHvSessionPlace);
        for (const bool host : {false, true}) {
            for (const bool in : {false, true}) {
                if (!in && !host) continue;   // (a guest is always in a session)
                for (std::size_t c = 0; c < checks.size(); ++c) {
                    for (const int variant : {0, 1, 2, 3}) {   // (ready, running, host assigns, starting)
                        Session s;
                        s.state = !in ? Session::State::kOff
                                  : host ? Session::State::kHosting
                                         : Session::State::kJoined;
                        s.hosting = in && host, s.rules = in, s.players = in ? 2 : 0, s.self_number = 1;
                        s.hv.on = true, s.hv.host_sides = variant == 2;
                        s.hv_stage = variant == 1 ? proto::HvStage::started : proto::HvStage::staged;
                        s.hv_starting = variant == 3;
                        s.hv_preflight = checks[c];
                        s.hv_entered = 0xFFFF;
                        if (in) s.sides = {{1, "Saria", proto::HvSide::hero}, {2, "Mido", proto::HvSide::villain}};
                        CoopTitleMenu::Options o;
                        o.name = "Saria", o.hv.on = true, o.hv.host_sides = variant == 2;
                        Menu m;
                        CoopI18n::ForceLanguage("en");
                        Feed(m, s, !in, 0);
                        m.Show(o);
                        m.SetSession(s);
                        m.Open(Page::kHvSetup);
                        for (int page = 0; page < 3; ++page) {
                            for (std::size_t i = 0; i < m.view().rows.size(); ++i) {
                                Menu at = m;
                                at.Select(i);
                                walk.Look(std::string(host ? "host" : "guest") + " page " + std::to_string(page), at);
                            }
                            m.Select(0);
                            m.Press(Input::kRight);
                        }
                    }
                }
            }
        }
        CoopI18n::ForceLanguage(nullptr);
        // One Tr() call: a guest's Start help with another player's line.
        const std::string one = CoopI18n::Tr(walk.lang, "Only the host starts it. Mido: checking...");
        CHECK(one.find("Only") == std::string::npos);
        CHECK(one.find("checking") == std::string::npos);
        std::string all;
        for (const auto& [shown, where] : walk.bad) all += "\n" + shown + "  <=  " + where;
        CHECK_MESSAGE(walk.bad.empty(), code << " " << walk.bad.size() << " lines:" << all);
    }
}

TEST_CASE("coop i18n walk: the Lobby tab has no English left in Chinese") {
    using CoopLobbyTab::Lobby;
    using CoopLobbyTab::Player;
    for (const char* code : {"zh-Hans", "zh-Hant"}) {
        Walk walk{code, CoopI18n::ForCode(code), {}};
        for (const bool hosting : {false, true}) {
            for (const bool connected : {false, true}) {
                Lobby l;
                l.connected = connected;
                l.hosting = hosting;
                l.public_game = true;   // (a public game's own row: Vote to kick)
                l.max_players = 4;
                Player me;
                me.number = 1, me.name = "Saria", me.self = true, me.host = hosting;
                Player other;
                other.number = 2, other.name = "Mido", other.host = !hosting, other.ms = 40,
                other.life = Player::Life::downed, other.talking = true;
                Player third;
                third.number = 3, third.name = "Nabooru", third.life = Player::Life::out, third.own_mutes = 0xFF;
                l.players = {me, other, third};
                l.asking = {"Mido", "Saria"};
                l.bans.received = true, l.bans.rules = hosting;
                CoopI18n::ForceLanguage(code);
                CoopLobbyTab::Tab top;
                top.Show();
                top.Set(l);
                walk.Look("lobby top", top);
                const std::size_t rows = top.view().rows.size();
                for (std::size_t i = 0; i < rows; ++i) {
                    CoopI18n::ForceLanguage(code);
                    CoopLobbyTab::Tab t = top;
                    t.Select(i);
                    walk.Look("lobby top", t);
                    t.Press(CoopPauseMenu::Input::kDecide);
                    t.TakeRequest();
                    const std::string where = "lobby page " + std::to_string(static_cast<int>(t.page()));
                    const std::size_t inner = t.view().rows.size();
                    for (std::size_t j = 0; j < inner; ++j) {
                        CoopLobbyTab::Tab u = t;
                        u.Select(j);
                        walk.Look(where, u);
                        u.Press(CoopPauseMenu::Input::kDecide);
                        u.TakeRequest();
                        const std::string deeper = "lobby page " + std::to_string(static_cast<int>(u.page()));
                        walk.Look(deeper, u);
                        const std::size_t third_rows = u.view().rows.size();
                        for (std::size_t k = 0; k < third_rows; ++k) {
                            CoopLobbyTab::Tab w = u;
                            w.Select(k);
                            walk.Look(deeper, w);
                        }
                    }
                }
            }
        }
        CoopI18n::ForceLanguage(nullptr);
        std::string all;
        for (const auto& [shown, where] : walk.bad) all += "\n" + shown + "  <=  " + where;
        CHECK_MESSAGE(walk.bad.empty(), code << " " << walk.bad.size() << " lines:" << all);
    }
}
