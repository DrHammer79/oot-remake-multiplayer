// SPDX-License-Identifier: GPL-3.0-or-later
// Every row, value, help, title and prompt of co-op's menus, in both Chinese tables: nothing may be left in English,
// whole or half (A390). The walk opens every page of the pause menu in many sessions, steps every choice, and does the
// same for the Lobby tab; a new row with no Chinese line fails here.
#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "coop_i18n.h"
#include "coop_lobby_tab.h"
#include "coop_pause_menu.h"
#include "coop_pause_tab.h"
#include "coop_test_paths.hpp"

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

// The menu's note lines: they are set by the module's glue (coop_pause.cpp, not in this program), so each is listed
// here as it is shown, and the glue's own source is read: a new SetNote or LocalNotice text must be added.
TEST_CASE("coop i18n walk: the menu's note lines are in Chinese") {
    const std::vector<std::string> notes{
        "The connection was lost and could not be made again. Co-op stopped: choose Join again to retry.",
        "Your game could not save, so you have not joined. Choose Join again: it asks to join without saving.",
        "The game's autosave is off, so your game was not saved. Save in System, then Join again.",
        "The menu stayed open, so your game could not save. Join again and close the menu.",
        "Your game could not save. Leave your enemy form, then Join again.",
        "Saving your game, then joining. Close the menu.",
        "Close the menu: your game saves first, then you join.",
        "Your game saved a moment ago: you join in about 12 s, keep the menu closed.",
        "Your game saved a moment ago: you join in a moment, keep the menu closed.",
        "this is not a code (letters A-Z and 2-9 in groups of five; paste all of it)",
        "a letter of the code is wrong or missing; copy and paste it again",
        "the code does not make sense; ask for a new one",
        "the address in the code is not an internet address",
        "this is an answer code, not an invite code: ask your friend for the code on their Host page",
        "the code is from a newer co-op version: close the game, start Squadala again and say yes to the update",
        "the code is from a newer co-op version: close the game, start start-squadala.sh from a terminal and say yes to the update",
        "Co-op stopped. Back to the title screen and your own saves.",
        "Join cancelled.",
        "Reading this PC's networks: press this again in a moment.",
        "There is no invite code this time, so no answer code: friends on the same network or a VPN paste your address line instead.",
        "The code could not be copied: no clipboard tool. Type it into your chat, or install wl-clipboard (Wayland) or xclip (X11).",
        "Start the game from the kit to choose a model.",
        "The model choice could not be saved (12).",
        "Applies at the next start.",
        "Asked the host for their save again.",
        "Trial of Courage: close this menu to save, then the title screen.",
        "Trial of Courage: again.",
        "Trial of Courage: back to your story file.",
        "Trial of Courage: saving, then the title screen.",
        "Randomizer settings: the Mods tab (R), OoT Remake Randomizer.",
        "Close the menu to use Unstuck",
        "Race: close this menu, then 3, 2, 1.",
        "Let them in or refuse them: the Lobby tab (L / R), Let in.",
        "Who is in your game: the Lobby tab (L / R).",
        "That room line has no password after it. Ask the host for the join password, then type the room and the password in Join a game.",
        "Join password: 6 to 128 characters, no spaces. It was not changed.",
        "Pick what it is about, or type at least 10 letters, first.",
        "Sending...",
        "Sent (report #12). Thank you!",
        "Sent. Thank you!",
        "No internet: kept on this PC, sent later.",
        "Kept on this PC: sent at the next start with Squadala.",
        "A test build: kept on this PC, not sent.",
        "Too many reports from this PC: try again later.",
        "Not sent. Please use collect-logs and /bugreport on Discord.",
        "You just sent one: try again in 12 min.",
        "3 reports this hour: try again in 12 min.",
        "The report could not be written on this PC.",
        "Problem report #12 sent. Thank you!",
        "Problem report sent. Thank you!",
        "No internet: report kept on this PC.",
        "Problem report kept on this PC.",
        "Test build: report kept on this PC.",
        "Report not sent: try again later.",
        "Report not sent: use /bugreport.",
        "The report could not be written.",
        "Answer code taken: connecting your friend...",
        "No answer code found in what you copied: copy the whole code from your friend's message.",
        "A letter of that answer code is wrong or missing: ask your friend to copy and send it again.",
        "That is an invite code, not an answer code: copy the code your friend's game shows them.",
        "Your friend's co-op is newer than yours: close the game, start Squadala again and say yes to the update.",
        "Your friend's co-op is newer than yours: close the game, start start-squadala.sh from a terminal and say yes to the update.",
        "That answer code does not make sense: ask your friend for a new one.",
        "That answer code was made for another invite code (an old one?): send your friend your code again.",
        "That answer code is over 10 minutes old (or a PC's clock is wrong): ask your friend to join again and send the new one.",
        "That answer code has no internet address: on the same network or VPN, use Same network or VPN.",
        "That answer code didn't work: ask your friend to copy it again.",
        "Your clipboard is empty: copy your friend's answer code first, then press this again.",
        "That is your own invite code: copy the answer code your friend sends back to you.",
        "No game answered at a PC called forest: trying the room forest on your relay.",
        "Your name is in use in that game: joined with (2) after it.",
        "Co-op is on already in this game: stop it first, or start the game again.",
        "Co-op did not start.",
        "No PC called forest was found. To join a room by its name, set a relay first: Co-op Settings, Relay. Or type the host's IP address.",
        "Paste or type the invite code your host sent you first.",
        "That invite code is not right; ask the host to copy it again.",
        "The join password after the address: no spaces, at most 128 characters.",
        "That is not an invite code or a server address.",
        "A settings file could not be written.",
        "No co-op kit found with this game: only your name was saved (coop.ini).",
        "Saved. Your new name counts now.",
        "Saved. Co-op is on: some settings count the next time you host or join.",
        "A settings file could not be written: the choice counts until the game closes.",
        "No co-op kit found with this game: the choice counts until the game closes.",
        "The server is not running yet.",
        "Only this PC can join.",
        "Who is in, the join password, the rules, and Stop hosting.",
        "Host a game first: a friend's answer code is pasted while you host.",
        "That answer code could not be used: host again and ask your friend to join again.",
        "The clipboard could not be read (another program had it open): press this again.",
        "The clipboard could not be read: no clipboard tool. Press Ctrl+V here, or install wl-clipboard (Wayland) or xclip (X11), then press this again.",
        "The clipboard could not be read: no clipboard tool. Press Ctrl+V while typing, install wl-clipboard (Wayland) or xclip (X11), or type the code.",
        "The clipboard could not be used: write the code down instead.",
        "No answer code yet.",
        "No Heroes vs Villains setup yet.",
        "Copied: ABC",
        "Link wears it when this menu closes.",
        "Saves can only be switched in this game's own menu.",
        "Go back to the title screen first: the saves switch there.",
        "Leave the multiplayer game first: the saves switch with no session.",
        "The game has not opened its saves yet.",
        "Multiplayer saves.",
        "Solo saves.",
        "New join password: players who join from now on need it.",
        "The join password was not changed.",
        "Not sent: co-op is not connected.",
        "Letting Saria in.",
        "Saria was turned away.",
        "Sent: the chat says what changed.",
        "Only the host can change the difficulty, while hosting.",
        "New Game+ off.",
        "New Game+ 2: start a new file to play it (your hearts carry over).",
        "No game found on this network. Pick one in Browse games, or host one.",
        "Copy your friend's code first, then choose Paste code and join.",
        "No relay is set in coop-options.ini (relay = ...), so a room name has nowhere to be found. Ask your host for their whole room@relay line and paste it.",
        "No last game to join again: paste your friend's code.",
        "This game needs the host's password. Type it, then Join.",
        "Relay: host or host:port (letters, digits, . and -; a port from 1 to 65535). It was not changed.",
        "Your name: 1 to 16 characters. It was not changed.",
        "IP address: enter a valid IP address or host name (with optional :port). It was not changed.",
        "Password: no spaces, at most 128 characters. It was not changed.",
        "Port: enter a number from 1 to 65535. It was not changed.",
        "Not now.",
        "Nothing to paste: copy the room name or address first. You can also type it.",
        "Applies at your next Host: stop hosting, then start again.",
    };
    // shown in English until a translator adds them (then they move to the list above): the launcher's Trial request
    const std::vector<std::string> untranslated{
        "Trial of Courage: the title took too long. Start it from the menu.",
        "Trial of Courage: in local co-op, start it from the menu.",
        "Trial of Courage: Not on this version.",
        "coop-options.ini could not be read: close the program that has it open, then Host again.",
    };
    // names of files, tools and keys a note names
    static const std::set<std::string> more{"coop", "ini", "options", "txt", "wl", "clipboard", "Wayland", "xclip",
                                            "X11", "collect", "logs", "bugreport", "start", "squadala", "sh", "OoT",
                                            "Remake", "Randomizer", "room", "relay", "port", "that"};
    for (const char* code : {"zh-Hans", "zh-Hant"}) {
        CoopI18n::ForceLanguage(code);
        for (const std::string& en : notes) {
            std::string shown = CoopI18n::Tr(en);
            INFO(code << ": " << en << " -> " << shown);
            CHECK(shown != en);
            for (std::string word = Latin(shown); !word.empty(); word = Latin(shown)) {
                if (more.count(word) == 0) {
                    CHECK(word == "");
                    break;
                }
                shown.erase(shown.find(word), word.size());
            }
        }
    }
    CoopI18n::ForceLanguage("en");

    std::ifstream in(COOP_TEST_SOURCE_DIR + "/../hookshot/src/coop_pause.cpp");
    REQUIRE(in.good());
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::regex call("(SetNote|LocalNotice)\\(([^;]*);"), literal("\"([^\"]*)\"(\\s*\"([^\"]*)\")*");
    for (std::sregex_iterator c(src.begin(), src.end(), call), none; c != none; ++c) {
        const std::string args = (*c)[2].str();
        for (std::sregex_iterator l(args.begin(), args.end(), literal); l != none; ++l) {
            // adjacent pieces are one line
            const std::string whole = l->str();
            const std::string text = std::regex_replace(whole.substr(1, whole.size() - 2), std::regex("\"\\s*\""), "");
            if (text.size() < 8 || text.find(' ') == std::string::npos) continue;
            INFO("not in the list above: " << text);
            const auto has = [&](const std::string& n) { return n.find(text) != std::string::npos; };
            CHECK((std::any_of(notes.begin(), notes.end(), has) ||
                   std::any_of(untranslated.begin(), untranslated.end(), has)));
        }
    }
}
