// coop_mods_tab.h: the list page and a mod's page, built fresh from the
// Loader at every view; the module's glue at the end.
#include "coop_mods_tab.h"

#include "coop_forms_switch.h"
#include "coop_mods_rando_editor.h"
#include "coop_rando.h"
#include "coop_i18n.h"
#include "coop_menu_tint.h"
#include "coop_text_fit.h"
#include "coop_pause_tab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <tuple>
#include <utility>


namespace CoopModsTab {

namespace {

using CoopPauseMenu::Row;
using CoopPauseMenu::RowKind;

std::string NumberText(double v) {
    if (v == std::floor(v) && std::fabs(v) < 1e15) {
        return std::to_string(static_cast<long long>(v));
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

void AppendUtf8(std::string& s, std::uint32_t cp) {
    if (cp < 0x80) {
        s += static_cast<char>(cp);
    } else if (cp < 0x800) {
        s += static_cast<char>(0xC0 | (cp >> 6));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        s += static_cast<char>(0xE0 | (cp >> 12));
        s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        s += static_cast<char>(0xF0 | (cp >> 18));
        s += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

void EraseUtf8(std::string& s) {
    while (!s.empty()) {
        const unsigned char c = static_cast<unsigned char>(s.back());
        s.pop_back();
        if ((c & 0xC0) != 0x80) return;
    }
}

// Text from the clipboard made fit for one setting: valid UTF-8 only (a broken byte is dropped), no control
// characters (a pasted line break or tab is dropped, so a string copied over two lines joins), no spaces at
// either end. It stops on a character's edge, never inside one, once it passes `room` bytes (`cut` says so).
std::string CleanPaste(std::string_view in, std::size_t room, bool* cut) {
    std::string out;
    std::size_t i = 0;
    while (i < in.size()) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        const std::size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c < 0xE0) ? 2 : (c >= 0xE0 && c < 0xF0) ? 3
                              : (c >= 0xF0 && c < 0xF5) ? 4 : 0;
        bool ok = n != 0 && i + n <= in.size();
        for (std::size_t k = 1; ok && k < n; ++k) ok = (static_cast<unsigned char>(in[i + k]) & 0xC0) == 0x80;
        if (ok && n >= 3) {   // no overlong forms, no surrogates, nothing past U+10FFFF
            const unsigned char d = static_cast<unsigned char>(in[i + 1]);
            if (n == 3) ok = !(c == 0xE0 && d < 0xA0) && !(c == 0xED && d >= 0xA0);
            else ok = !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d >= 0x90);
        }
        if (!ok || (n == 1 && (c < 0x20 || c == 0x7F))) {
            ++i;
            continue;
        }
        if (out.size() + n > room) {
            if (cut != nullptr) *cut = true;
            break;
        }
        out.append(in.substr(i, n));
        i += n;
    }
    std::size_t b = 0, e = out.size();
    while (b < e && out[b] == ' ') ++b;
    while (e > b && out[e - 1] == ' ') --e;
    return out.substr(b, e - b);
}

// The text's characters (code points) as start offsets, for cutting a long value on a character's edge.
std::vector<std::size_t> CharStarts(const std::string& s) {
    std::vector<std::size_t> at;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) at.push_back(i);
    }
    return at;
}

constexpr std::size_t kShownChars = 40;   // a long value shows this many characters, not the whole of it

// While typing: the END of the text (that is where the next character goes), "..." before it when cut.
std::string TailShown(const std::string& s) {
    const std::vector<std::size_t> at = CharStarts(s);
    if (at.size() <= kShownChars) return s;
    return "..." + s.substr(at[at.size() - (kShownChars - 3)]);
}

// Not typing: a long value shows its start and its end, so one pasted string can be told from another.
std::string EndsShown(const std::string& s) {
    const std::vector<std::size_t> at = CharStarts(s);
    if (at.size() <= kShownChars) return s;
    const std::size_t part = (kShownChars - 3) / 2;
    return s.substr(0, at[part]) + "..." + s.substr(at[at.size() - part]);
}

// `before` + a seed word + `after` in at most `room` letters, in the player's language: the middle of a long word is left
// out ("Seed ABCDE...WXYZ is ready"), never the words around it.
std::string SeedIn(const std::string& before, const std::string& seed, const std::string& after, std::size_t room) {
    const auto fits = [&](const std::string& text) {
        const std::string said = CoopI18n::Tr(text);
        return CoopTextFit::Fit(said, room) == said;
    };
    std::string text = before + seed + after;
    const std::vector<std::size_t> at = CharStarts(seed);
    for (std::size_t n = std::min<std::size_t>(room, at.size() - (at.empty() ? 0 : 1)); n >= 2 && !fits(text); --n) {
        text = before + seed.substr(0, at[n - n / 2]) + "..." + seed.substr(at[at.size() - n / 2]) + after;
    }
    return text;
}

Row Make(std::string name, std::string value, RowKind kind) {
    Row r;
    r.name = std::move(name);
    r.value = std::move(value);
    r.kind = kind;
    return r;
}

// A glyph and what it means for a break: its bytes, the cells it takes (a Chinese
// character is two), and whether a line may end after it.
struct Piece {
    std::string bytes;
    int cells = 1;
    bool space = false;
    bool stops = false;
    bool ends = false;   // a sentence's end (. ! ? and the Chinese ones): HelpPages' page break of choice
};

bool Ends(std::uint32_t cp) {
    return cp == '.' || cp == '!' || cp == '?' || cp == 0x3002 || cp == 0xFF01 || cp == 0xFF1F;
}


bool Stops(std::uint32_t cp) {
    switch (cp) {
    case ',':
    case '.':
    case ';':
    case ':':
    case '!':
    case '?':
    case 0x3001:   // 、
    case 0x3002:   // 。
    case 0xFF0C:   // ，
    case 0xFF1B:   // ；
    case 0xFF1A:   // ：
    case 0xFF01:   // ！
    case 0xFF1F:   // ？
    case 0x300D:   // 」
    case 0x300F:   // 』
    case 0x3011:   // 】
    case 0xFF09:   // ）
    case 0xFF3D:   // ］
        return true;
    default:
        return false;
    }
}

std::vector<Piece> Pieces(const std::string& text) {
    std::vector<Piece> out;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char b = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = b;
        std::size_t n = 1;
        if ((b & 0xE0) == 0xC0 && i + 1 < text.size()) {
            cp = b & 0x1Fu;
            n = 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < text.size()) {
            cp = b & 0x0Fu;
            n = 3;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < text.size()) {
            cp = b & 0x07u;
            n = 4;
        }
        for (std::size_t k = 1; k < n; ++k) {
            cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
        }
        Piece p;
        p.bytes = text.substr(i, n);
        p.cells = CoopTextFit::Half(cp);   // (half-letters: the native list's own measure, coop_text_fit.h)
        p.space = cp == ' ';
        p.stops = Stops(cp);
        p.ends = Ends(cp);
        out.push_back(std::move(p));
        i += n;
    }
    return out;
}

// A note's line is a line of the - page's list with no value (row 139, ui-fit-139-2): CoopPauseTab cuts it to
// kNoteLetters letters of width and bytes (CoopTextFit::Fit), so a line is broken here within both, never cut there.
// (0.11.10 broke at 76 cells, the Insert menu's ImGui row, and the native list then cut each line at 30 letters.)

}  // namespace

std::vector<std::string> NoteLines(const std::string& text, std::size_t letters) {
    const std::size_t most_cells = 2 * letters;   // half-letters
    std::vector<std::string> out;
    std::size_t start = 0;
    for (;;) {
        const std::size_t nl = text.find('\n', start);
        std::vector<Piece> left = Pieces(text.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
        while (!left.empty()) {
            std::size_t cells = 0;
            std::size_t bytes = 0;
            std::size_t stop = 0;
            std::size_t space = 0;
            std::size_t take = 0;
            for (; take < left.size(); ++take) {
                if ((cells + static_cast<std::size_t>(left[take].cells) > most_cells ||
                     bytes + left[take].bytes.size() > letters) &&
                    take > 0) {
                    break;
                }
                cells += static_cast<std::size_t>(left[take].cells);
                bytes += left[take].bytes.size();
                if (left[take].stops) stop = take + 1;
                if (left[take].space) space = take + 1;
            }
            std::size_t cut = take;
            if (take < left.size()) {
                // A break that reads: after a full stop or a comma near the end, else at a space.
                if (stop > 0 && stop * 2 >= take) {
                    cut = stop;
                } else if (space > 0 && space * 2 >= take) {
                    cut = space;
                }
            }
            if (cut == 0) {
                cut = 1;
            }
            std::string line;
            for (std::size_t i = 0; i < cut; ++i) {
                line += left[i].bytes;
            }
            while (!line.empty() && line.back() == ' ') {
                line.pop_back();
            }
            if (!line.empty()) {
                out.push_back(std::move(line));
            }
            left.erase(left.begin(), left.begin() + static_cast<std::ptrdiff_t>(cut));
            while (!left.empty() && left.front().space) {
                left.erase(left.begin());
            }
        }
        if (nl == std::string::npos) {
            break;
        }
        start = nl + 1;
    }
    return out;
}

namespace {
// native-tabs P4 (D7): a setting the co-op host sets, on a guest's page (the same words as the guest's Game rules note)
const char* const kHostSetsThis = "The host sets this";
// The randomizer's page while its seed is made: the rows that wait for it.
const char* const kMakingWait = "A seed is being made: wait for it, or press Cancel.";

const char* const kRestartHelp = "Save first. The game restarts with your seed: then choose New Game, not an old save.";
const char* const kRestartOffHelp = "Closes the game and starts it again without the seed. Save first.";

// What each preset is, in our own words (design-rando-page-simple-0152); "" one we do not know.
std::string PresetHelp(std::string_view id) {
    static constexpr std::pair<std::string_view, const char*> kHelp[] = {
        {"default", "Chests, gifts and rewards are shuffled. Keys stay in their dungeon."},
        {"races", "For racing: open start, songs anywhere, shops and scrubs shuffled."},
        {"easy", "A good first seed: mostly open, no boss keys, short goals."},
        {"keysanity", "Dungeon keys can be anywhere in the world. You start with maps and compasses."},
        {"full_shuffle", "Everything is shuffled, keys in any dungeon. Long and hard."},
        {"open_world", "Nothing blocks your way. Ganon's bridge is open."},
        {"open", "Forest, Kakariko, Zora, fortress and Door of Time open. No boss keys or trials."},
        {"open_fast", "As Open areas, but free one carpenter in the fortress."},
        {"full_open", "Every kind of item spot is shuffled, and all areas are open."},
        {"dungeons_hard", "Dungeon doors lead to other dungeons. Enemies are 1.25x stronger. Experimental."},
    };
    for (const auto& [name, help] : kHelp) {
        if (name == id) return help;
    }
    return {};
}

// Why a seed was not made, as one cause and one thing to do. The whole reason (it may name folders) is in the log.
// `guest`: the host's seed, which only the host can change.
std::string FailureHelp(const std::string& reason, bool guest) {
    const auto has = [&](std::string_view part) { return reason.find(part) != std::string::npos; };
    if (has("sets the randomizer up")) return "OOTRR is missing. Close the game and start it with Start Squadala.";
    if (has("not version 1.1.1")) {
        return "Your game files are not version 1.1.1. Add your 1.1.1 file in Start Squadala.";
    }
    if (has("too long a path")) return "The mods folder's path is too long. Move Squadala nearer the drive's root.";
    if (guest && !has("setting)") && !has("game file") && !has("could not be moved") && !has("could not copy") &&
        !has("could not be copied")) {
        return "This game could not make it. Restart with Start Squadala, or ask the host.";
    }
    if (has("Silver Rupee")) {
        return "OOTRR cannot build Silver Rupee shuffle yet. Turn it off in Settings, or pick a preset.";
    }
    if (has("(the OOTRR program setting)")) return "OOTRR is not where Advanced says. Empty OOTRR program there.";
    if (has("(the Game folder setting)")) return "No game files where Advanced says. Empty Game folder there.";
    if (has("game file (the .nup") || has("the game's files (romfs")) {
        return "Your game files were not found. Add your 1.1.1 file in Start Squadala.";
    }
    if (has("could not be moved") || has("could not copy") || has("could not be copied")) {
        return "The seed could not be saved. Close programs that use the mods folder, then try again.";
    }
    if (has("OOTRR could not")) return "OOTRR could not make this seed. Try again, or pick another preset.";
    return reason;
}

// Does the text fit the help box whole (no cut, no "...")? A fifth line would show as a cut.
bool FitsHelp(const std::string& text) {
    const std::string shown = CoopPauseTab::HelpText(text, CoopPauseTab::kHelpWidth, CoopPauseTab::kHelpLines + 1);
    return std::count(shown.begin(), shown.end(), '\n') + 1 <= static_cast<std::ptrdiff_t>(CoopPauseTab::kHelpLines);
}

// The mod's about text: the note first (what to do: build it, rename the folder), then the description, each put in
// the player's language by itself for the kit's own mod (the pair is no line of the table); a mod's own words as they are.
std::string AboutText(const CoopMods::Row& m, bool kit) {
    const auto say = [&](const std::string& t) { return kit ? CoopI18n::Tr(t) : t; };
    std::string out;
    if (!m.note.empty()) out = say(m.note);
    if (!m.description.empty()) out += (out.empty() ? "" : "\n") + say(m.description);
    return out;
}
}  // namespace

std::vector<std::string> HelpPages(const std::string& text, std::size_t lead) {
    std::vector<std::string> pages;
    const std::vector<Piece> pieces = Pieces(text);
    std::size_t i = 0, before = 0;   // (before: the bytes on the pages made so far)
    while (i < pieces.size()) {
        if (pieces[i].space) {
            before += pieces[i].bytes.size();
            ++i;
            continue;
        }
        std::string cur;
        std::size_t took = 0;
        while (i + took < pieces.size() && FitsHelp(cur + pieces[i + took].bytes)) cur += pieces[i + took++].bytes;
        if (i + took < pieces.size()) {
            // The best place to end the page: a sentence's end in its second half, else a comma, colon or the like
            // there, else an earlier sentence's end (not in the first quarter: "1.", "e.g."), else a word's end in the
            // second half. No end inside the lead counts when a fair part of what follows it fits: the callers that
            // show the first page alone put a notice in front, and a page of only that said nothing about the row.
            const std::size_t skip = before + cur.size() > lead && (before + cur.size() - lead) * 4 >= cur.size() ? lead : 0;
            std::size_t word = 0, end = 0, clause = 0, at = before;
            for (std::size_t n = 1; n <= took; ++n) {
                const Piece& p = pieces[i + n - 1];
                at += p.bytes.size();
                if (at <= skip) continue;
                if (p.space || p.stops || p.bytes == "\n") word = n;
                // (a stop with a space, a line end or nothing after it, or a Chinese one; "1.1.1" is none)
                const bool next_breaks = i + n >= pieces.size() || pieces[i + n].space || pieces[i + n].bytes == "\n";
                const bool breaks = next_breaks || p.bytes.size() > 1;
                if ((p.ends && breaks) || p.bytes == "\n") end = n;
                if (p.stops && breaks) clause = n;
            }
            const std::size_t brk = end * 2 >= took      ? end
                                    : clause * 2 >= took ? clause
                                    : end * 4 >= took    ? end
                                    : word * 2 >= took   ? word
                                                         : 0;
            if (brk > 0) {
                cur.clear();
                for (std::size_t k = 0; k < brk; ++k) cur += pieces[i + k].bytes;
                took = brk;
            }
        }
        if (took == 0) {
            took = 1;
            cur = pieces[i].bytes;
        }
        before += cur.size();
        while (!cur.empty() && (cur.back() == ' ' || cur.back() == '\n')) cur.pop_back();
        if (!cur.empty()) pages.push_back(std::move(cur));
        i += took;
    }
    return pages;
}

const std::vector<std::string>& Tab::AboutPages(const std::string& text) const {
    if (text != pages_for_) {
        pages_ = HelpPages(text);
        pages_for_ = text;
    }
    return pages_;
}

Tab::Tab(Sources sources) : src_(std::move(sources)), editor_(src_.rando_tool) {}

void Tab::Say(std::string line) {
    note_ = std::move(line);
}

void Tab::Poll() {
    if (src_.loader == nullptr) return;
    FollowMake();
    std::string said;
    for (const std::string& line : src_.loader->PollEdits()) said += (said.empty() ? "" : "\n") + line;
    if (!said.empty()) Say(std::move(said));
    if (editor_hidden_) {
        PollCopy();
    } else if (editor_.open()) {  // (OOTRR's answers: the schema, a decode, the picked settings' string)
        editor_.Poll();
        FollowEditor();
    }
}

void Tab::Show() {
    if (src_.loader != nullptr) src_.loader->Refresh();
    note_.clear();
    asking_ = false;
    Clamp();   // (row 355 (d): the row picked where it is now; the rows may have changed while hidden)
}

const std::string* Tab::PendingFor(const CoopMods::SettingRow& s) const {
    if (pending_key_.empty() || pending_mod_ != mod_ || pending_key_ != s.setting.key || s.locked ||
        pending_base_ != s.value) {
        return nullptr;  // (the stored value changed meanwhile, as by the host's: the browse is over)
    }
    return &pending_value_;
}

void Tab::Hide() {
    DropPending();
    CloseEditor();   // (design 4.2: its changes are dropped when the tab is left or the menu closes; the page's picks stay)
    asking_ = false;
    typing_ = false;
    typed_.clear();
    paste_wanted_ = false;
    paste_for_.clear();
}

std::vector<Tab::Line> Tab::Lines() const {
    std::vector<Line> out;
    if (src_.loader == nullptr) return out;
    const std::vector<CoopMods::Row> rows = src_.loader->Rows();
    // (`own`: a mod's own words, or text already in the player's language: shown as they are, never looked up. The kit's
    // own mod, the randomizer, is the one whose words are in the table.)
    const auto note = [&](std::string text, bool own = false) {
        Line l;
        l.row = Make(std::move(text), "", RowKind::kNote);
        l.row.own_name = own;
        l.act = Act::kNote;
        out.push_back(std::move(l));
    };
    if (asking_) {   // native-tabs P4 (N11, A13): the question page, as co-op's menu's (No, stay first; B is No)
        Line title;
        title.row = Make("Reset the game?", "", RowKind::kHeading);
        out.push_back(title);
        const std::string help = mod_.empty()
            ? "Closes the game, lets Squadala bring it up to date with your mods and randomizer, and starts it again. Save "
              "first."
            : Rando().on ? kRestartHelp : kRestartOffHelp;   // (the randomizer's page: its Restart the game)
        Line no;
        no.row = Make("No, stay", "", RowKind::kAction);
        no.act = Act::kNo;
        no.help = help;
        out.push_back(no);
        Line yes;
        yes.row = Make("Yes", "", RowKind::kAction);
        yes.act = Act::kYes;
        yes.help = help;
        out.push_back(yes);
        return out;
    }
    if (EditorShown() && !mod_.empty()) {   // design-rando-settings-menu-0143 phase 2: the Customize settings pages
        for (RandoEditor::Line& e : editor_.Lines()) {
            if (e.row.kind == RowKind::kNote) {   // (a long note is broken into the rows a note is)
                for (const std::string& line : NoteLines(e.row.name)) note(line, e.row.own_name);
                continue;
            }
            Line l;
            l.act = e.row.kind == RowKind::kHeading ? Act::kNone : Act::kEdit;
            l.row = std::move(e.row);
            l.name = std::move(e.key);
            l.help = std::move(e.help);
            l.own_help = e.own_help;
            out.push_back(std::move(l));
        }
        return out;
    }
    if (mod_.empty()) {
        // fix-rc-mods-tab-0141 (owner 12-11 on the 0.14.1 rc: "it's flooded with incoherent messages. It should only
        // have the mods"): the list is the mods alone. What needs a restart and co-op's word on the mods were note rows
        // here, each sentence broken into rows over the list (7 of them pushed the mods to page 2 of 3); they are one
        // short line at the top of the help box now (ListNotice, view()), never rows.
        if (rows.empty()) {
            for (const std::string& line : NoteLines("No mods in " + CoopMods::ToUtf8(src_.loader->Root()) +
                                                     ". Put each mod in its own folder there.")) {
                note(line);
            }
        }
        for (const CoopMods::Row& m : rows) {
            Line l;
            bool rando_locked = false;   // (the randomizer's row bound to a host-locked "on": a guest's)
            // (the others' title, version and text are the mod author's own; the kit's own two have table lines)
            const bool kit = m.id == CoopRando::kId || m.id == CoopFormsSwitch::kId;
            if (m.id == CoopRando::kId || m.id == CoopFormsSwitch::kId) {
                // The randomizer's row is its name and a Settings button: its own switch ("Randomizer") is on its
                // page, so an Off / On here (the mod's) would read as the randomizer's. The same for Enemy forms
                // (forms-default-off-0140: its own "Enemy forms" toggle is the switch, the row is always on;
                // design-form-kill-gate-on-0143, owner 12-13 Q3: the same row rule as the randomizer's, below, A opens
                // its page with "Enemy forms" and "Unlock forms").
                l.row = Make(m.title, "Settings", RowKind::kAction);
                l.row.own_name = false;  // (the kit's: its name has table lines)
                // native-tabs P4 (B9: every mod row is an On/Off box): the randomizer's row is its own switch, its
                // setting "on" (Left / Right flip it; in co-op the host's: a press says so), A opens its page. Enemy
                // forms' row the same (its setting "on", CoopFormsSwitch::kKey).
                for (const CoopMods::SettingRow& s : src_.loader->Settings(m.name)) {
                    if (s.setting.key != "on" ||
                        s.setting.type != CoopMods::SettingType::Toggle) {
                        continue;
                    }
                    l.row = Make(m.title, "", RowKind::kToggle);
                    l.row.own_name = false;
                    l.row.on = s.value == "1";
                    // (a guest's: the host's switch, locked; the row looks fixed and says so, as Enemy forms' row)
                    l.row.fixed = s.locked;
                    rando_locked = s.locked;
                    l.key = s.setting.key;
                    l.mod = m.name;
                }
            } else {
                l.row = Make(m.title + (m.version.empty() || m.version == "0" ? "" : " " + m.version), "",
                             RowKind::kToggle);
                l.row.own_name = !kit;
                l.row.on = m.on;
                l.row.fixed = !m.can_switch;
            }
            l.act = Act::kMod;
            l.name = m.name;
            // (what to do first, then what the mod is, whole: the help box pages a long one, CoopPauseTab::HelpPager;
            // its first page alone, handed over here, stopped in the middle of the mod's description)
            l.help = AboutText(m, kit);
            if (!kit && m.note.empty() && !m.coop_note.empty()) {   // (the list only: the mod's page needs no row for it)
                l.help = m.coop_note + (l.help.empty() ? "" : "\n") + l.help;
            }
            if (l.help.empty()) l.help = CoopI18n::Tr("This mod came without a description.");
            l.own_help = true;   // (already in the player's language where it is the table's)
            if (rando_locked) l.help = CoopI18n::Tr(kHostSetsThis);   // (A still opens its page, with its About)
            out.push_back(std::move(l));
        }
        if (restart_) {   // (rows 472 + 473: last, below every mod; pressed twice, as Longshot's Gameplay Restart)
            Line r;
            r.row = Make("Reset game", "", RowKind::kAction);
            r.act = Act::kReset;
            r.help = "Closes the game, lets Squadala bring it up to date with your mods and randomizer, and starts it "
                     "again. Save first.";
            out.push_back(std::move(r));
        }
        return out;
    }
    const auto it = std::find_if(rows.begin(), rows.end(), [&](const CoopMods::Row& r) { return r.name == mod_; });
    if (it == rows.end()) {
        note("This mod is gone from the folder.");
        return out;
    }
    const CoopMods::Row& m = *it;
    // (only the kit's own mod, the randomizer, has its words in the table; every other mod's title, description, author,
    // note and settings are its author's own text, shown as they are: a mod called "Swords" is not 剑)
    const bool kit = m.id == CoopRando::kId || m.id == CoopFormsSwitch::kId;  // (Enemy forms: also the kit's own)
    // native-tabs P4 (review 1: a mod's page fits the sheet's 7 slots): the mod's name is the page's title in the left
    // column (view(): PageTitle), not a heading row, and its By line goes first in its About (the help), not a note row.
    std::string by;
    if (!m.author.empty()) {
        // The table's words around the author and the version, and the author's own
        // text through it too (the kit's randomizer writes a sentence there, which
        // the table has; a mod's own name is not in it and stays as it is).
        // (the words around the author are in the player's language, the author's are its own)
        by = CoopI18n::Tr("By") + " " + (kit ? CoopI18n::Tr(m.author) : m.author);
        if (!m.version.empty()) {
            by += CoopI18n::Tr(", version") + " " + m.version;
        }
    }
    if (m.id == CoopRando::kId) {   // its own pages (design-rando-page-simple-0152)
        const RandoNow now = Rando();
        const std::vector<CoopMods::SettingRow> rando = src_.loader->Settings(mod_);
        if (advanced_) {
            const std::string text = AboutText(m, kit);
            AdvancedLines(out, now, rando, by.empty() ? text : text.empty() ? by : by + "\n" + text);
        } else {
            RandoLines(out, now, rando);
        }
        return out;
    }
    // owner6 (2026-12-09, "buttons that don't do anything"): an About of one page is no row (A on it did nothing);
    // its text is the help of the page's rows with none of their own, and goes before the On row's.
    std::string about_once;
    const std::size_t about_at = out.size();   // (where the About row stands; its text as notes here when no row takes it)
    {   // About: the note, then the description, a page of the help box at a time (A or Left / Right turns the page)
        const std::string text = AboutText(m, kit);
        const std::vector<std::string>& pages = AboutPages(by.empty() ? text : text.empty() ? by : by + "\n" + text);
        if (pages.size() == 1) about_once = pages.front();
        if (pages.size() > 1) {
            const std::size_t at = std::min(about_page_, pages.size() - 1);
            Line a;
            a.row = Make("About", pages.size() > 1 ? std::to_string(at + 1) + "/" + std::to_string(pages.size()) : "",
                         RowKind::kAction);
            a.act = Act::kAbout;
            a.help = pages[at];
            a.own_help = true;   // (a mod's own words, or already in the player's language)
            a.pages = pages.size();
            out.push_back(std::move(a));
        }
    }
    // owner6 (2026-12-09): no row here that does nothing. The kit's own mods (the randomizer, Enemy forms) are pinned
    // on: their switch is their own setting below, so a mod On row (fixed) was a second, dead control. No Move up /
    // Move down either ("they don't do anything": the Squadala window's list is the order a v4 game plays).
    // owner6: a mod that cannot be switched has no On row (A on it did nothing): its state shows on its list row
    if (!kit && m.can_switch) {
        Line on;
        on.row = Make("On", "", RowKind::kToggle);
        on.row.on = m.on;
        on.act = Act::kOn;
        on.help = "Off: the game leaves this mod out from its next start.";
        out.push_back(on);
    }
    // (native-tabs P4: no "Settings" heading row: it took one of the sheet's 7 slots and named nothing to pick; the
    // settings follow the On row, as on co-op's own pages)
    const std::vector<CoopMods::SettingRow> settings = src_.loader->Settings(mod_);
    for (const CoopMods::SettingRow& s : settings) {
        Line l;
        l.act = Act::kSetting;
        l.name = s.setting.key;
        const std::string caption = s.setting.name.empty() ? s.setting.key : s.setting.name;
        const std::string* pending = PendingFor(s);   // (row 359: browsed, not set yet)
        const std::string& value = pending != nullptr ? *pending : s.value;
        switch (s.setting.type) {
        case CoopMods::SettingType::Toggle:
            l.row = Make(caption, "", RowKind::kToggle);
            l.row.on = s.value == "1";
            break;
        case CoopMods::SettingType::Choice: {
            std::string shown = value;
            std::size_t at = 0;
            for (std::size_t i = 0; i < s.setting.choices.size(); ++i) {
                if (s.setting.choices[i].first == value) {
                    shown = s.setting.choices[i].second.empty() ? value : s.setting.choices[i].second;
                    at = i;
                }
            }
            l.row = Make(caption, shown, RowKind::kChoice);
            l.row.left = at > 0;
            l.row.right = at + 1 < s.setting.choices.size();
            break;
        }
        case CoopMods::SettingType::Number: {
            l.row = Make(caption, value, RowKind::kChoice);
            const double v = std::atof(value.c_str());
            l.row.left = v > s.setting.min;
            l.row.right = v < s.setting.max;
            break;
        }
        case CoopMods::SettingType::Text:
            l.row = Make(caption, s.value.empty() ? CoopI18n::Tr("(empty)") : EndsShown(s.value), RowKind::kAction);
            break;
        }
        l.row.fixed = s.locked;
        // (a setting of another mod: its caption, choice words and text are its author's own, shown as they are)
        l.row.own_name = !kit;
        l.row.own_value = !kit || s.setting.type == CoopMods::SettingType::Text;
        // The setting's own help and the restart note are two lines of the table,
        // put together here: the joined paragraph ("... (for it). Counts after a
        // restart.") is not a line of any table, so it would stay English.
        l.help = s.locked ? CoopI18n::Tr(kHostSetsThis) : s.setting.help;
        l.own_help = !kit && !s.locked;
        if (s.setting.restart) {
            l.help += (l.help.empty() ? "" : " ") + CoopI18n::Tr("Counts after a restart.");
        }
        if (m.id == CoopFormsSwitch::kId && s.setting.key == CoopFormsSwitch::kButtonKey && !s.locked) {
            // design-form-buttons-0143 phase 4: the controls as the game has them now (patch 0093 / v4 0054); an older
            // game has none and keeps the fixed help above (in the player's language)
            if (std::string live = CoopFormsSwitch::ButtonHelpNow(); !live.empty()) {
                l.help = std::move(live);
                l.own_help = true;
            }
        }
        if (pending != nullptr) {
            // (row 359: A sets it; the line is already in the player's language, shown as it is)
            l.help = CoopI18n::Tr("Press again to confirm");
            l.own_help = true;
        }
        out.push_back(std::move(l));
    }
    if (!about_once.empty()) {
        bool taken = false;
        for (Line& l : out) {
            if (!Selectable(l)) continue;
            if (l.help.empty()) {
                l.help = about_once, l.own_help = true, taken = true;
            } else if (l.act == Act::kOn) {   // (its own line is the table's: put in the player's language first)
                l.help = about_once + " " + (l.own_help ? l.help : CoopI18n::Tr(l.help)), l.own_help = true, taken = true;
            }
        }
        // (owner6 review: no row took it: a mod that cannot be switched and has no settings, or whose rows all have
        // their own help, as the randomizer's. Its note (why it is fixed) and description then stand on the page as
        // notes where the About row was, so the page never loses them and is never only its title.)
        if (!taken) {
            std::vector<Line> notes;
            for (const std::string& line : NoteLines(about_once)) {
                Line n;
                n.row = Make(line, "", RowKind::kNote);
                n.row.own_name = true;   // (a mod's own words, or already in the player's language)
                n.act = Act::kNote;
                notes.push_back(std::move(n));
            }
            out.insert(out.begin() + static_cast<std::ptrdiff_t>(about_at), notes.begin(), notes.end());
        }
    }
    return out;
}

bool Tab::Selectable(const Line& l) {
    return l.act != Act::kStatus && l.row.kind != RowKind::kHeading && l.row.kind != RowKind::kNote;
}

namespace {
// The row that can be picked nearest `from` in `lines` (at it, else the first after it, else the last before it).
template <class L, class Pick>
std::size_t NearestPickable(const std::vector<L>& lines, std::size_t from, Pick pick) {
    if (lines.empty()) return 0;
    from = std::min(from, lines.size() - 1);
    if (pick(lines[from])) return from;
    for (std::size_t i = from; i < lines.size(); ++i) {
        if (pick(lines[i])) return i;
    }
    for (std::size_t i = from; i-- > 0;) {
        if (pick(lines[i])) return i;
    }
    return from;
}
}  // namespace

std::size_t Tab::Resolve(const std::vector<Line>& lines) const {
    if (picked_known_) {
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const Line& l = lines[i];
            // (the randomizer's main button stays the one picked while its word changes with the state)
            if (Selectable(l) && l.act == picked_act_ && l.name == picked_name_ &&
                (l.act == Act::kMain || l.row.name == picked_caption_)) {
                return i;
            }
        }
    }
    return NearestPickable(lines, selected_, &Tab::Selectable);
}

void Tab::Remember(const std::vector<Line>& lines) {
    picked_known_ = selected_ < lines.size() && Selectable(lines[selected_]);
    if (!picked_known_) return;
    const Line& l = lines[selected_];
    picked_act_ = l.act, picked_name_ = l.name, picked_caption_ = l.row.name;
}

void Tab::Clamp() {
    // (row 355 (d): by the row's identity first: a press may itself add or take away a note line above it, e.g. a
    // mod switched on the list brings the "Restart needed" note; by place only for a row that is gone)
    const std::vector<Line> lines = Lines();
    selected_ = Resolve(lines);
    Remember(lines);
}

void Tab::Move(int step) {
    DropPending();   // (row 359: a browsed value not confirmed is dropped)
    const std::vector<Line> lines = Lines();
    const auto n = static_cast<std::ptrdiff_t>(lines.size());
    for (std::ptrdiff_t i = static_cast<std::ptrdiff_t>(selected_) + step; i >= 0 && i < n; i += step) {
        if (Selectable(lines[static_cast<std::size_t>(i)])) {
            selected_ = static_cast<std::size_t>(i);
            Remember(lines);   // (row 355 (d): the row moved to, by identity)
            return;
        }
    }
}

void Tab::Change(const Line& l, int step) {
    CoopMods::Loader& loader = *src_.loader;
    std::string problem;
    bool ok = true;
    switch (l.act) {
    case Act::kMod:
    case Act::kOn: {
        // native-tabs P4 (D4, N10): an On/Off box flips on Left and on Right alike (both ways always work)
        if (l.row.kind != RowKind::kToggle) break;
        if (!l.key.empty()) {   // (the randomizer's row: its own switch setting)
            // (no seed to switch on: its page, where one is made; nothing is set)
            if (l.mod == CoopRando::kFolder && !l.row.on && !l.row.fixed && !Rando().state.built) {
                Decide(l);
                return;
            }
            FlipSetting(l.mod, l.key, l.row.on);
            return;
        }
        const std::string name = l.act == Act::kMod ? l.name : mod_;
        ok = loader.SetOn(name, !l.row.on, &problem);
        break;
    }
    case Act::kAbout:
        if (l.pages > 1) about_page_ = (about_page_ + l.pages + static_cast<std::size_t>(step > 0 ? 1 : l.pages - 1)) % l.pages;
        break;
    case Act::kEdit:
        editor_.Change(l.name, step);
        FollowEditor();
        return;
    case Act::kDraft:   // (the text rows ask for a Paste: Press, Click)
        if (l.row.fixed) {
            Say(Blocked(l));
        } else if (l.name == "preset") {
            StepPreset(step, false);
        }
        return;
    case Act::kSetting: {
        const std::string mod = l.mod.empty() ? mod_ : l.mod;   // (Enemy forms' row on the list: its own mod)
        for (const CoopMods::SettingRow& s : loader.Settings(mod)) {
            if (s.setting.key != l.name) continue;
            if (s.locked) {
                ok = false;
                problem = kHostSetsThis;
                break;
            }
            // Row 359: a "restart" choice or number is browsed (pending_*), set by A (Decide) only.
            const bool browse = s.setting.restart && (s.setting.type == CoopMods::SettingType::Choice ||
                                                      s.setting.type == CoopMods::SettingType::Number);
            const std::string* pending = PendingFor(s);
            const std::string from = pending != nullptr ? *pending : s.value;
            std::string value = from;
            if (s.setting.type == CoopMods::SettingType::Toggle) {
                value = l.row.on ? "0" : "1";   // (native-tabs P4, D4: Left and Right both flip it)
            } else if (s.setting.type == CoopMods::SettingType::Choice) {
                const auto& c = s.setting.choices;
                auto at = std::find_if(c.begin(), c.end(), [&](const auto& p) { return p.first == from; });
                const std::ptrdiff_t i = at == c.end() ? 0 : (at - c.begin()) + step;
                if (i < 0 || i >= static_cast<std::ptrdiff_t>(c.size())) break;
                value = c[static_cast<std::size_t>(i)].first;
            } else if (s.setting.type == CoopMods::SettingType::Number) {
                const double v = std::clamp(std::atof(from.c_str()) + step * s.setting.step, s.setting.min,
                                            s.setting.max);
                value = NumberText(v);
            } else {
                break;
            }
            if (browse) {
                if (value == s.value) {
                    DropPending();   // back on the value set: nothing to confirm
                } else {
                    pending_mod_ = mod, pending_key_ = l.name, pending_value_ = value, pending_base_ = s.value;
                }
            } else if (value != s.value) {
                ok = loader.Set(mod, l.name, value, &problem);
            }
        }
        break;
    }
    default:
        break;
    }
    if (!ok) Say(problem);
}

void Tab::Decide(const Line& l) {
    std::string problem;
    switch (l.act) {
    case Act::kMod:
        list_selected_ = selected_;
        OpenPage(l.name);
        return;
    case Act::kOn:
        Change(l, l.row.on ? -1 : 1);
        return;
    case Act::kAbout:
        Change(l, 1);
        return;
    case Act::kReset:   // (native-tabs P4: asks first, on its question page; No, stay under the cursor)
        DropPending();
        asking_ = true;
        selected_ = 1;
        picked_known_ = false;
        Clamp();
        return;
    case Act::kNo:
        Answer(false);
        return;
    case Act::kYes:
        Answer(true);
        return;
    case Act::kCustomize:
        if (l.row.fixed) {
            Say(Blocked(l));
        } else {
            OpenEditor();
            FollowEditor();
        }
        return;
    case Act::kDraft:
        if (l.row.fixed) {
            Say(Blocked(l));
        } else if (l.name == "preset") {
            StepPreset(1, true);
        } else {
            typed_ = TextOf(l);
            typing_ = true;
        }
        return;
    case Act::kMain:
        if (l.row.fixed) {
            Say("This seed cannot be stopped now. It is ready soon.");
        } else {
            PressMain();
        }
        return;
    case Act::kAdvanced:
        if (l.row.fixed) {
            Say(Blocked(l));
        } else {
            ShowAdvanced(true);
        }
        return;
    case Act::kCopyString:
        CopyString();
        return;
    case Act::kEdit:
        editor_.Decide(l.name);
        FollowEditor();
        return;
    case Act::kSetting:
        if (l.row.fixed) {
            Say(kHostSetsThis);
            return;
        }
        if (l.row.kind == RowKind::kToggle) {
            Change(l, l.row.on ? -1 : 1);
        } else if (!pending_key_.empty() && pending_mod_ == mod_ && pending_key_ == l.name) {
            // Row 359: the browsed value is set now (the one Set).
            for (const CoopMods::SettingRow& s : src_.loader->Settings(mod_)) {
                if (const std::string* pending = PendingFor(s)) {
                    const std::string value = *pending;
                    DropPending();
                    if (!src_.loader->Set(mod_, l.name, value, &problem)) Say(problem);
                    return;
                }
            }
            DropPending();   // (its stored value changed meanwhile: nothing set)
        } else if (l.row.kind == RowKind::kAction) {  // text: type it
            typed_ = TextOf(l);
            typing_ = true;
        } else {
            Change(l, 1);
        }
        return;
    default:
        return;
    }
}

Tab::RandoNow Tab::Rando() const {
    RandoNow now;
    if (src_.loader == nullptr) return now;
    CoopRando::Draft stored;
    std::string host_seed;
    for (const CoopMods::SettingRow& s : src_.loader->Settings(CoopRando::kFolder)) {
        const std::string& key = s.setting.key;
        if (key == "on") now.on = s.value == "1";
        if (key == "seed") host_seed = s.value;
        if (key == "settings") stored.settings = CoopRando::SettingsString(s.value);
        if (key == "preset") {
            stored.preset = s.value;
            for (const auto& [id, name] : s.setting.choices) now.offered.emplace_back(id, name.empty() ? id : name);
        }
        if (s.locked && (key == "on" || key == "seed" || key == "preset" || key == "settings")) now.guest = true;
    }
    using Kind = CoopRando::State::Kind;
    if (src_.rando_state) now.state = src_.rando_state();
    Kind& kind = now.state.kind;
    if (kind == Kind::guest || kind == Kind::guest_none) now.guest = true;
    if (now.guest && kind != Kind::making && kind != Kind::guest && kind != Kind::guest_none) {
        kind = now.on && !host_seed.empty() ? Kind::guest : Kind::guest_none;   // (the rows were locked just now)
        now.state.seed = CoopRando::SeedWord(host_seed);
        now.state.reason.clear();
    }
    now.picks = draft_ && !now.guest ? *draft_ : stored;
    now.changed = now.picks.preset != stored.preset || now.picks.settings != stored.settings || !now.picks.seed.empty();
    if (now.guest) {
        now.main = Main::kNone;
    } else if (kind == Kind::making) {
        now.main = Main::kCancel;
    } else if (kind == Kind::failed) {
        now.main = Main::kRetry;
    } else if ((kind == Kind::ready || kind == Kind::turning_off) && !now.changed && restart_) {
        now.main = Main::kRestart;
    } else {
        now.main = Main::kGenerate;
    }
    return now;
}

void Tab::RandoLines(std::vector<Line>& out, const RandoNow& now,
                     const std::vector<CoopMods::SettingRow>& settings) const {
    using Kind = CoopRando::State::Kind;
    const CoopRando::State& st = now.state;
    const auto with_seed = [&](const char* before, const char* after) {
        return SeedIn(before, st.seed, after, CoopPauseTab::kListNameChars);
    };
    const bool making = st.kind == Kind::making;
    const bool failed_guest = now.guest && !making && !st.reason.empty();
    const auto tr = [](const std::string& s) { return CoopI18n::Tr(s); };
    // Every help here is put together from whole lines of the table, already in the player's language.
    const auto add = [&](Act act, std::string name, Row row, std::string help) {
        Line l;
        l.act = act;
        l.name = std::move(name);
        l.row = std::move(row);
        l.help = std::move(help);
        l.own_help = true;
        out.push_back(std::move(l));
        return &out.back();
    };

    // 1. Where it stands, and what to do next
    std::string left, right;
    switch (st.kind) {
    case Kind::none: left = "No seed yet", right = "Pick, then generate"; break;
    case Kind::making:
        left = with_seed("Making seed ", "");
        right = st.step <= 0 ? "Checking presets, " + std::to_string(st.seconds) + " s"
                             : "Step " + std::to_string(st.step) + " of 3, " + std::to_string(st.seconds) + " s";
        break;
    case Kind::ready: left = with_seed("Seed ", " is ready"), right = "Restart, then New Game"; break;
    case Kind::playing: left = with_seed("Playing seed ", ""), right = "Use its own save"; break;
    case Kind::off: left = with_seed("Seed ", " is off"), right = "Turn on to play it"; break;
    case Kind::turning_off: left = "Randomizer turns off", right = "Restart the game"; break;
    case Kind::failed: left = "Seed was not made", right = "See why, try again"; break;
    case Kind::guest: left = with_seed("Host's seed ", ""), right = failed_guest ? "Not made here" : "Nothing to do"; break;
    case Kind::guest_none: left = "Host plays without it", right = "Nothing to do"; break;
    case Kind::hand: left = "Playing your own seed", right = "Mods tab turns it off"; break;
    }
    Line* status = add(Act::kStatus, "status", Make(std::move(left), std::move(right), RowKind::kAction), {});
    status->row.fixed = true;
    status->row.tint = CoopMenuTint::kGold;

    // 2. Preset
    const CoopRando::Draft picks = !making ? now.picks
                                   : CoopRando::IsSettingsString(st.preset) ? CoopRando::Draft{now.picks.preset, st.preset, {}}
                                                                            : CoopRando::Draft{st.preset, {}, {}};
    const bool custom = !picks.settings.empty();
    std::size_t at = 0;
    std::string shown = picks.preset;
    for (std::size_t i = 0; i < now.offered.size(); ++i) {
        if (now.offered[i].first == picks.preset) at = i, shown = now.offered[i].second;
    }
    std::string help;
    if (now.guest) {
        help = failed_guest ? tr(FailureHelp(st.reason, true))
               : st.kind == Kind::guest_none
                   ? tr("The host plays without a seed. There is nothing to make here.")
                   : tr("You play the host's seed. There is nothing to make here.");
    } else {
        help = tr(making ? std::string(kMakingWait)
                  : custom ? std::string("Your own settings. Left or Right picks a preset instead.")
                           : PresetHelp(picks.preset));
    }
    Line* preset = add(Act::kDraft, "preset", Make("Preset", custom ? "Custom" : shown, RowKind::kChoice), help);
    preset->row.fixed = now.guest || making;
    preset->row.left = !preset->row.fixed && (custom || at > 0);
    preset->row.right = !preset->row.fixed && (custom || at + 1 < now.offered.size());

    // 3. Settings: every setting of OOTRR's, over the preset
    help = tr(now.guest ? "The host sets this: A shows the host's settings."
              : making  ? kMakingWait
                        : "Every setting of OOTRR's website, page by page.");
    if (!src_.rando_tool) help = tr("Needs the kit's OOTRR.");
    if (custom && !making && src_.rando_settings) {   // (what a string changes, in OOTRR's own English words: Q2)
        if (const std::string words = src_.rando_settings(picks.settings); !words.empty()) help = words + "\n" + help;
    }
    Line* custom_row = add(Act::kCustomize, "customize",
                           Make("Settings", now.guest ? tr("View") : tr(SettingsValue(picks)), RowKind::kAction), help);
    custom_row->row.own_value = true;
    custom_row->row.fixed = making || !src_.rando_tool;

    if (!now.guest) {
        // 4. Seed
        const std::string seed = !making && picks.seed.empty() ? tr("(random)") : SeedIn("", making ? st.seed : picks.seed, "", 16);
        Line* s = add(Act::kDraft, "seed", Make("Seed", seed, RowKind::kAction),
                      tr(making ? kMakingWait
                                : "Letters and digits. Empty: a random one. Same word and settings: same world."));
        s->row.own_value = true;
        s->row.fixed = making;

        // 5. The main button
        switch (now.main) {
        case Main::kCancel: {
            const char* what = !st.can_cancel ? "This seed cannot be stopped now. It is ready soon."
                               : st.step <= 0 ? "OOTRR's presets are checked first, once for each new OOTRR. Keep the game open."
                               : st.step == 1 ? "The items are being placed. You can keep playing; keep the game open."
                               : st.step == 2 ? "The game files are being made. You can keep playing; keep the game open."
                                              : "The seed is almost ready. Keep the game open.";
            add(Act::kMain, "main", Make("Cancel", "Stop making it", RowKind::kAction), tr(what))->row.fixed = !st.can_cancel;
            break;
        }
        case Main::kRestart:
            add(Act::kMain, "main", Make("Restart the game", "Asks first", RowKind::kAction),
                tr(now.on ? kRestartHelp : kRestartOffHelp));
            break;
        case Main::kRetry: {
            help = tr(FailureHelp(st.reason, false));
            if (const std::string both = help + "\n" + tr("Nothing else was changed."); FitsHelp(both)) help = both;
            add(Act::kMain, "main", Make("Try again", "About a minute", RowKind::kAction), help);
            break;
        }
        case Main::kGenerate:
        case Main::kNone:
            // (one help box: in co-op what everyone has to do goes before the seed made earlier)
            if (src_.coop_on && src_.coop_on()) {
                help = tr("Makes a new seed.") + " " + tr("In co-op every player restarts for it.");
            } else if (st.built && !st.seed.empty() && st.kind != Kind::hand) {
                help = tr("Makes a new seed. " + SeedIn("", st.seed, "", 12) + " stays until the new one is ready.");
            } else {
                help = tr("Makes a new seed from these picks. You can keep playing.");
            }
            add(Act::kMain, "main", Make("Generate seed", "About a minute", RowKind::kAction), help);
            break;
        }

        // 6. Its switch, once there is a seed to switch (or one that is on and could not be made)
        if (!making && (st.built || now.on)) {
            for (const CoopMods::SettingRow& r : settings) {
                if (r.setting.key != "on") continue;
                Line* sw = add(Act::kSetting, "on", Make("Randomizer", "", RowKind::kToggle),
                               tr(r.setting.help) + " " + tr("Counts after a restart."));
                sw->row.on = now.on;
            }
        }
    }

    // 7. Advanced
    add(Act::kAdvanced, "advanced", Make("Advanced", "", RowKind::kAction),
        tr(making ? kMakingWait : "Settings strings, other game files or another OOTRR, and what this is."))
        ->row.fixed = making;
}

void Tab::AdvancedLines(std::vector<Line>& out, const RandoNow& now, const std::vector<CoopMods::SettingRow>& settings,
                        const std::string& about) const {
    const auto tr = [](const std::string& s) { return CoopI18n::Tr(s); };
    const bool making = now.state.kind == CoopRando::State::Kind::making;
    {
        Line l;
        l.act = Act::kDraft;
        l.name = "settings";
        l.row = Make("Import settings string", now.picks.settings.empty() ? tr("(empty)") : EndsShown(now.picks.settings),
                     RowKind::kAction);
        l.row.own_value = true;
        l.row.fixed = now.guest || making;
        l.help = tr(now.guest ? kHostSetsThis
                    : making  ? kMakingWait
                              : "A string from OOTRR's page (OOTRR1-...). It replaces the preset and Settings.");
        l.own_help = true;
        out.push_back(std::move(l));
    }
    {
        Line l;
        l.act = Act::kCopyString;
        l.name = "copy";
        l.row = Make("Copy settings string", "", RowKind::kAction);
        l.help = "Puts these settings on the clipboard as OOTRR's string, for its website or a friend.";
        out.push_back(std::move(l));
    }
    for (const CoopMods::SettingRow& s : settings) {   // (this PC's own: never the host's)
        if (s.setting.key != "game_folder" && s.setting.key != "ootrr") continue;
        Line l;
        l.act = Act::kSetting;
        l.name = s.setting.key;
        l.row = Make(s.setting.name.empty() ? s.setting.key : s.setting.name,
                     s.value.empty() ? tr("(empty)") : EndsShown(s.value), RowKind::kAction);
        l.row.own_value = true;
        l.row.fixed = s.locked;
        l.help = s.setting.help;
        out.push_back(std::move(l));
    }
    const std::vector<std::string>& pages = AboutPages(about);
    if (pages.empty()) return;
    if (pages.size() == 1) {   // (a row whose A turns no page does nothing: owner6)
        for (const std::string& line : NoteLines(about)) {
            Line n;
            n.act = Act::kNote;
            n.row = Make(line, "", RowKind::kNote);
            n.row.own_name = true;
            out.push_back(std::move(n));
        }
        return;
    }
    const std::size_t at = std::min(about_page_, pages.size() - 1);
    Line a;
    a.act = Act::kAbout;
    a.row = Make("About", std::to_string(at + 1) + "/" + std::to_string(pages.size()), RowKind::kAction);
    a.help = pages[at];
    a.own_help = true;
    a.pages = pages.size();
    out.push_back(std::move(a));
}

std::string Tab::SettingsValue(const CoopRando::Draft& picks) const {
    if (picks.settings.empty()) return "As the preset";
    // (a string: its words from OOTRR's decode, "Custom: 3 changed: ..." -> "3 changed"; a preset's name; "Default")
    std::string words = src_.rando_settings ? src_.rando_settings(picks.settings) : std::string();
    if (const std::size_t at = words.find(". OOTRR:"); at != std::string::npos) words.resize(at);
    if (words.rfind("Custom: ", 0) == 0) {
        words = words.substr(8);
        if (const std::size_t at = words.find(':'); at != std::string::npos) words.resize(at);
        return words;
    }
    // (a preset's name or "Default" is short; OOTRR's reason it could not read the string is not: then "Custom")
    return words.empty() || words.size() > 30 || words.find("OOTRR") != std::string::npos ? "Custom" : words;
}

std::string Tab::Blocked(const Line& l) const {
    if (mod_ != CoopRando::kFolder || l.act == Act::kSetting) return kHostSetsThis;
    if (l.act == Act::kCustomize && !src_.rando_tool) return "Needs the kit's OOTRR.";
    return Rando().guest ? kHostSetsThis : kMakingWait;
}

void Tab::StepPreset(int step, bool wrap) {
    const RandoNow now = Rando();
    if (now.offered.empty()) return;
    CoopRando::Draft next = now.picks;
    const auto n = static_cast<std::ptrdiff_t>(now.offered.size());
    std::ptrdiff_t at = -1;
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        if (now.offered[static_cast<std::size_t>(i)].first == next.preset) at = i;
    }
    if (at < 0) {
        at = 0;
    } else if (next.settings.empty()) {   // (from Custom the first press shows the preset it was before)
        at += step;
        if (wrap) at = (at + n) % n;
        if (at < 0 || at >= n) return;
    }
    next.preset = now.offered[static_cast<std::size_t>(at)].first;
    next.settings.clear();
    draft_ = std::move(next);
}

void Tab::PressMain() {
    const RandoNow now = Rando();
    switch (now.main) {
    case Main::kNone: return;
    case Main::kRestart:   // (as Reset game: asks first, No, stay under the cursor)
        asking_ = true;
        selected_ = 1;
        picked_known_ = false;
        Clamp();
        return;
    case Main::kCancel:
        if (src_.rando_cancel && src_.rando_cancel()) {
            cancelled_ = true;
            Say("Stopping...");
        }
        return;
    case Main::kGenerate:
    case Main::kRetry: {
        std::string why;
        if (!src_.rando_make) return;
        if (!src_.rando_make(now.picks, &why)) {
            Say(why);
            return;
        }
        draft_ = now.picks;   // (kept for Try again)
        making_ = true;
        cancelled_ = false;
        return;
    }
    }
}

void Tab::FollowMake() {
    if (!making_ || !src_.rando_state) return;
    const CoopRando::State::Kind kind = src_.rando_state().kind;
    if (kind == CoopRando::State::Kind::making) return;
    making_ = false;
    if (std::exchange(cancelled_, false)) {   // (Cancel was in time: nothing was stored)
        Say("Stopped. Nothing was changed.");
    } else if (kind != CoopRando::State::Kind::failed) {
        draft_.reset();   // (stored now; the next seed is a new world: Seed is empty again)
    }
}

std::string Tab::TextOf(const Line& l) const {
    if (l.act == Act::kDraft) {
        const CoopRando::Draft picks = Rando().picks;
        return l.name == "seed" ? picks.seed : picks.settings;
    }
    for (const CoopMods::SettingRow& s : src_.loader->Settings(mod_)) {
        if (s.setting.key == l.name) return s.value;
    }
    return {};
}

bool Tab::StoreText(const Line& l, const std::string& text, std::string* problem) {
    if (l.act != Act::kDraft) return src_.loader->Set(mod_, l.name, text, problem);
    CoopRando::Draft next = Rando().picks;
    if (l.name == "seed") {
        const std::size_t first = text.find_first_not_of(' ');
        next.seed = first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(' ') - first + 1);
    } else {
        next.settings = CoopRando::SettingsString(text);   // (Refused let it through: valid or empty)
    }
    draft_ = std::move(next);
    return true;
}

void Tab::OpenPage(const std::string& mod) {
    mod_ = mod;
    about_page_ = 0;
    selected_ = 0;
    picked_known_ = false;   // (row 355 (d): the page's first row that can be picked)
    advanced_ = false;
    // The randomizer's page opens on what is stored; a seed being made here, or one that failed, keeps its picks.
    if (mod == CoopRando::kFolder && !making_ && Rando().state.kind != CoopRando::State::Kind::failed) draft_.reset();
    Clamp();
}

void Tab::ShowAdvanced(bool on) {
    advanced_ = on;
    about_page_ = 0;
    selected_ = 0;
    picked_known_ = false;
    if (!on) {   // (back on its row)
        const std::vector<Line> lines = Lines();
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (lines[i].act == Act::kAdvanced) selected_ = i;
        }
    }
    Clamp();
}

void Tab::CopyString() {
    const CoopRando::Draft picks = Rando().picks;
    const std::string known = picks.settings.empty() ? CoopRando::OwnPresetString(picks.preset) : picks.settings;
    if (!known.empty()) {
        copy_ = known;
    } else if (!src_.rando_tool) {
        Say("Needs the kit's OOTRR.");
    } else {   // (OOTRR's own preset: OOTRR words it, a moment later)
        OpenEditor();
        editor_hidden_ = true;
        editor_was_open_ = false;
    }
}

void Tab::PollCopy() {
    editor_.Poll();
    if (!editor_.broken().empty()) {
        Say(editor_.broken());
        CloseEditor();
    } else if (!copy_asked_) {
        if (!editor_.ready()) return;
        editor_.Decide("copy");
        copy_asked_ = true;
    } else if (!editor_.copying()) {
        copy_ = editor_.TakeCopy();
        if (std::string said = editor_.TakeNote(); !said.empty()) Say(std::move(said));
        CloseEditor();
    }
}

void Tab::OpenEditor() {
    if (src_.loader == nullptr || !src_.rando_tool) return;
    DropPending();
    CloseEditor();
    const RandoNow now = Rando();
    RandoEditor::Context c;
    c.settings = now.picks.settings;
    c.preset = now.picks.preset;
    c.locked = now.guest;
    for (const auto& [id, name] : now.offered) c.offered.push_back({id, name});
    c.set = [this](const std::string& key, const std::string& value, std::string*) {   // (the page's picks, nothing stored)
        CoopRando::Draft next = Rando().picks;
        (key == "settings" ? next.settings : next.preset) = value;
        draft_ = std::move(next);
        return true;
    };
    editor_.Open(std::move(c));
    editor_was_open_ = true;
}

void Tab::FollowEditor() {
    if (std::string said = editor_.TakeNote(); !said.empty()) Say(std::move(said));
    std::optional<std::string> focus = editor_.TakeFocus();
    if (editor_was_open_ && !editor_.open()) focus = std::string("customize");   // (closed: back on its row)
    editor_was_open_ = editor_.open();
    if (!focus) return;
    const std::vector<Line> lines = Lines();
    selected_ = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!focus->empty() && lines[i].name == *focus && Selectable(lines[i])) {
            selected_ = i;
            break;
        }
    }
    picked_known_ = false;
    Clamp();
}

void Tab::Answer(bool yes) {
    asking_ = false;
    // (back on the Reset game row, or the randomizer's main button, wherever the page has it now)
    const std::vector<Line> list = Lines();
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i].act == Act::kReset || list[i].act == Act::kMain) selected_ = i;
    }
    picked_known_ = false;
    Remember(list);
    if (yes) {
        Say("Resetting the game...");
        if (restart_) restart_();
    }
}

bool Tab::FlipSetting(const std::string& mod, const std::string& key, bool on) {
    for (const CoopMods::SettingRow& s : src_.loader->Settings(mod)) {
        if (s.setting.key != key) continue;
        if (s.locked) {
            Say(kHostSetsThis);
            return false;
        }
        std::string problem;
        if (!src_.loader->Set(mod, key, on ? "0" : "1", &problem)) {
            Say(problem);
            return false;
        }
        return true;
    }
    return false;
}

bool Tab::Press(Input input) {
    if (src_.loader == nullptr) return false;
    const std::vector<Line> lines = Lines();
    Sync(lines);   // (row 355 (d): the press is for the row the player sees picked)
    if (editor_.typing()) {   // (Excluded locations' search)
        if (input == Input::kErase) {
            EraseUtf8(editor_.typed());
        } else if (input == Input::kDecide || input == Input::kBack) {
            editor_.EndTyping(input == Input::kDecide);
            FollowEditor();
        }
        return true;
    }
    if (typing_) {
        if (input == Input::kErase) {
            EraseUtf8(typed_);
        } else if (input == Input::kDecide && selected_ < lines.size()) {
            if (const std::string why = Refused(lines[selected_].name, typed_); !why.empty()) {
                Say(why);   // (still typing: the player mends it, or B leaves the value as it was)
                return true;
            }
            std::string problem;
            if (!StoreText(lines[selected_], typed_, &problem)) Say(problem);
            typing_ = false;
        } else if (input == Input::kBack) {
            typing_ = false;
        }
        return true;
    }
    note_.clear();
    if (asking_ && input == Input::kBack) {   // (the question page: B is No, stay)
        Answer(false);
        return true;
    }
    switch (input) {
    case Input::kUp: Move(-1); break;
    case Input::kDown: Move(1); break;
    case Input::kLeft:
    case Input::kRight:
        if (selected_ < lines.size()) {
            if (IsText(lines[selected_])) {   // a text row has no sides: Left / Right is Paste (the pad's way)
                AskPaste(lines[selected_]);
            } else {
                Change(lines[selected_], input == Input::kRight ? 1 : -1);
            }
        }
        break;
    case Input::kDecide:
        if (selected_ < lines.size()) Decide(lines[selected_]);
        break;
    case Input::kBack:
        if (mod_.empty()) return false;
        DropPending();
        if (advanced_) {
            ShowAdvanced(false);
            return true;
        }
        if (EditorShown()) {   // (back one page; on its first page with a change: its question first)
            editor_.Back();
            FollowEditor();
            return true;
        }
        {
            const std::string was = mod_;
            mod_.clear();
            about_page_ = 0;
            if (editor_hidden_) CloseEditor();
            selected_ = list_selected_;
            picked_known_ = false;
            // (row 355 (d): back on the row of the mod whose page it was, wherever the list has it now)
            const std::vector<Line> list = Lines();
            for (std::size_t i = 0; i < list.size(); ++i) {
                if (list[i].act == Act::kMod && list[i].name == was) selected_ = i;
            }
            Remember(list);
        }
        break;
    case Input::kErase: break;
    }
    Clamp();
    return true;
}

void Tab::Select(std::size_t row) {
    if (typing_) return;
    const std::vector<Line> lines = Lines();
    if (row < lines.size() && Selectable(lines[row])) {
        if (row != selected_) DropPending();
        selected_ = row, Remember(lines);
    }
}

void Tab::Click(std::size_t row, int side) {
    Select(row);
    const std::vector<Line> lines = Lines();
    if (typing_ || row != selected_ || row >= lines.size()) return;
    note_.clear();
    if (side != 0 && (lines[row].row.kind == RowKind::kToggle || lines[row].row.kind == RowKind::kChoice)) {
        Change(lines[row], side);
    } else if (side != 0 && IsText(lines[row])) {
        AskPaste(lines[row]);
    } else {
        Decide(lines[row]);
    }
    Clamp();
}

bool Tab::IsText(const Line& l) {
    return (l.act == Act::kSetting || l.act == Act::kDraft) && l.row.kind == RowKind::kAction;
}

// owner-rando-settings-string-too-long-0152: the randomizer's Settings string is stored only when it is one (CoopRando::
// SettingsString), so a mangled or half string is never kept, shared with the guests, or built from: the player is
// told what is wrong with it. Empty: clearing it (the preset is used) or another setting.
std::string Tab::Refused(const std::string& key, const std::string& text) const {
    if (mod_ != CoopRando::kFolder || key != "settings") return {};
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos || !CoopRando::SettingsString(text).empty()) return {};
    const std::string_view s = std::string_view(text).substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    if (s.substr(0, 5) != "OOTRR") {
        return "That is not a settings string: one starts with OOTRR. Copy it whole from OOTRR, then paste it here.";
    }
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            return "That is not a settings string: character " + std::to_string(i + 1) + " of " +
                   std::to_string(s.size()) + " is not a letter, a digit, '-' or '_'. Copy it whole from OOTRR, then "
                   "paste it here.";
        }
    }
    return "That is not a settings string: it is too short. Copy it whole from OOTRR, then paste it here.";
}

std::size_t Tab::MaxLength(const std::string& key) const {
    if (src_.loader != nullptr) {
        for (const CoopMods::SettingRow& s : src_.loader->Settings(mod_)) {
            if (s.setting.key == key) return std::min(s.setting.max_length, CoopMods::kMaxSettingValue);
        }
    }
    return CoopMods::kMaxSettingValue;
}

void Tab::AskPaste(const Line& l) {
    if (l.row.fixed) {
        Say(Blocked(l));
        return;
    }
    paste_wanted_ = true;
    paste_for_ = mod_ + "\n" + l.name;
}

void Tab::Copied(bool ok) {
    Say(ok ? "Copied the settings string: paste it on OOTRR's website or send it to a friend."
           : "The settings string could not be copied: the clipboard is busy. Try again.");
}

void Tab::OpenMod(const std::string& id) {
    if (src_.loader == nullptr || id.empty()) return;
    CloseEditor();
    DropPending();
    asking_ = false;
    typing_ = false;
    typed_.clear();
    if (mod_ != id) {
        if (mod_.empty()) list_selected_ = selected_;
        OpenPage(id);
    } else if (advanced_) {
        ShowAdvanced(false);
    }
    Clamp();
}

bool Tab::TakePasteRequest() {
    return std::exchange(paste_wanted_, false);
}

void Tab::Paste(const std::optional<std::string>& clip, bool into_typing) {
    if (src_.loader == nullptr) return;
    const std::vector<Line> lines = Lines();
    Sync(lines);   // (row 355 (d))
    if (selected_ >= lines.size() || !IsText(lines[selected_])) return;
    const Line& l = lines[selected_];
    if (into_typing ? !typing_ : (typing_ || paste_for_ != mod_ + "\n" + l.name)) {
        return;   // the player left the field (or the row, or the page) while the text came: it is not for this one
    }
    if (!clip) {
        Say("The clipboard could not be read: copy the text again, then Paste.");
        return;
    }
    const std::size_t max = MaxLength(l.name);
    const std::size_t room = into_typing ? max - std::min(typed_.size(), max) : max;
    bool cut = false;
    const std::string text = CleanPaste(*clip, room, &cut);
    if (text.empty()) {
        Say(cut ? "No room left in this field."
                : clip->empty() ? "The clipboard has no text." : "The clipboard has no text this setting can take.");
        return;
    }
    if (into_typing) {   // Ctrl+V while typing: after what is typed, as a text field does
        typed_ += text;
        if (cut) Say("The text was longer than this setting takes (" + std::to_string(max) + "): the end was left out.");
        return;
    }
    if (cut) {   // not half a settings string: a cut one would be taken for the real thing
        Say("That text is longer than this setting takes (" + std::to_string(max) + "): nothing was changed.");
        return;
    }
    if (const std::string why = Refused(l.name, text); !why.empty()) {
        Say(why);
        return;
    }
    std::string problem;
    if (StoreText(l, text, &problem)) {
        Say("Pasted: " + std::to_string(CharStarts(text).size()) + " characters.");
    } else {
        Say(problem);
    }
}

bool Tab::SetTyped(const std::vector<std::uint32_t>& text) {
    if (!typing_ && !editor_.typing()) return false;
    typed_.clear();
    if (editor_.typing()) editor_.typed().clear();
    for (const std::uint32_t cp : text) Char(cp);
    return true;
}

bool Tab::Char(std::uint32_t cp) {
    if (!typing_ && !editor_.typing()) return false;
    if (cp < 0x20 || cp == 0x7F || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) return true;
    if (editor_.typing()) {   // (a search: a location's name is short)
        std::string one;
        AppendUtf8(one, cp);
        if (editor_.typed().size() + one.size() <= 64) editor_.typed() += one;
        return true;
    }
    const std::vector<Line> lines = Lines();
    Sync(lines);   // (row 355 (d))
    const std::size_t max = selected_ < lines.size() ? MaxLength(lines[selected_].name) : CoopMods::kMaxSettingValue;
    std::string one;
    AppendUtf8(one, cp);
    if (typed_.size() + one.size() <= max) typed_ += one;   // (the setting's own max_length, not only kMaxSettingValue)
    return true;
}

std::string Tab::PageTitle() const {
    if (src_.loader == nullptr || mod_.empty() || asking_) return {};
    if (EditorShown()) {   // (its page's or setting's label: OOTRR's words; "Customize settings": ours)
        bool own = false;
        const std::string title = editor_.Title(&own);
        return own ? title : CoopI18n::Tr(title);
    }
    if (advanced_) return CoopI18n::Tr("Advanced");
    for (const CoopMods::Row& m : src_.loader->Rows()) {
        if (m.name != mod_) continue;
        // (the kit's own mods' names have table lines; every other mod's is its author's own, shown as it is)
        const bool kit = m.id == CoopRando::kId || m.id == CoopFormsSwitch::kId;
        return kit ? CoopI18n::Tr(m.title) : m.title;
    }
    return {};
}

std::string Tab::ListNotice() const {
    if (src_.loader == nullptr || !mod_.empty() || asking_) return {};
    // (one line: the restart first, as Reset game is the answer; the reasons stay in the log and on the mod's page)
    if (src_.loader->RestartNeeded().needed) return CoopI18n::Tr("Reset the game to use the changes.");
    if (src_.coop) {
        for (const std::string& line : src_.coop()) {
            if (!line.empty()) return CoopI18n::Tr(line);
        }
    }
    return {};
}

CoopPauseMenu::View Tab::view() const {
    CoopPauseMenu::View v;
    const std::vector<Line> lines = Lines();
    for (const Line& l : lines) v.rows.push_back(l.row);
    // (row 355 (d): the row picked where it is now, not the place it had: a note above it may have come or gone)
    const std::size_t selected = Resolve(lines);
    if (selected < lines.size() && Selectable(lines[selected])) {
        v.selected = static_cast<int>(selected);
        const Line& l = lines[selected];
        // (a mod's title, caption and help are its author's own text: not looked up in the table)
        v.help_title = l.row.own_name ? l.row.name : CoopI18n::Tr(l.row.name);
        v.help = l.own_help ? l.help : CoopI18n::Tr(l.help);
        if (editor_.typing()) {
            v.rows[selected].value = TailShown(editor_.typed()) + "_";
            v.typing = true;
            v.field = editor_.typed();
            v.help = CoopI18n::Tr("Type or Ctrl+V, then Enter. Esc: as it was.");
        } else if (typing_) {
            v.rows[selected].value = TailShown(typed_) + "_";   // (the end: where the next character goes)
            v.typing = true;
            v.field = typed_;   // (the window's text field: the whole text, never the drawn end)
            v.help = CoopI18n::Tr("Type or Ctrl+V, then Enter. Esc: as it was.");   // (a line of the table: keep it whole)
            // (the module's split shape reads "12 characters (34 of 64 bytes)" whole)
            v.hint = CoopI18n::Tr(std::to_string(CharStarts(typed_).size()) + " characters (" +
                                  std::to_string(typed_.size()) + " of " + std::to_string(MaxLength(l.name)) +
                                  " bytes)");
        }
    }
    if (!typing()) {
        // (fix-rc-mods-tab-0141: the list's notice heads the help box, the row's own help after it; the box pages both)
        if (const std::string notice = ListNotice(); !notice.empty()) {
            v.help = v.help.empty() ? notice : notice + "\n" + v.help;
        }
    }
    if (!note_.empty()) {
        v.gold = note_;
    } else if (src_.loader != nullptr && src_.loader->RestartNeeded().needed) {
        v.gold = CoopI18n::Tr("Reset the game to use the changes.");
    }
    const bool on_text = !typing_ && selected < lines.size() && IsText(lines[selected]) && !lines[selected].row.fixed;
    // (the question page: Left / Right do nothing there, so no Switch prompt)
    v.change = typing() || asking_ ? "" : CoopI18n::Tr(on_text ? "Paste" : "Switch");
    v.title = PageTitle();
    const bool on_reset = !typing() && selected < lines.size() && lines[selected].act == Act::kReset;
    v.confirm = typing() ? CoopI18n::Tr("Done")
                        : CoopI18n::Tr(on_reset ? "Reset" : mod_.empty() && !asking_ ? "Open" : "Choose");
    v.back = CoopI18n::Tr(mod_.empty() && !typing() && !asking_ ? "Close" : "Back");
    return v;
}

}  // namespace CoopModsTab
