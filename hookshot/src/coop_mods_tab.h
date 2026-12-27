// The Mods tab of Hookshot's menu, right after Multiplayer (docs/mods.md "The
// Mods tab"): every mod as a row with its switch (the randomizer's row: its
// name and a Settings button), its own page (on/off, up and down, its
// settings; the randomizer's status on its page), what needs a restart, and
// how this game's mods differ from the co-op host's. The tab's logic (Tab) works
// on a Loader and two lines of text, so the tests drive it in a temporary
// mods folder; the module's part (Page, Input, Key, Char) hands it to
// Hookshot through hos_coop_menu.h as tab 2 (after Multiplayer and the Lobby).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop_mods.h"
#include "coop_mods_rando_editor.h"
#include "coop_pause_menu.h"
#include "coop_rando.h"
#include "hos_coop_menu.h"

namespace CoopModsTab {

// A paragraph as the rows a NOTE line is: Hookshot draws a row as one line over
// the row's width and ends what does not fit with "…", so a longer text is cut
// here instead — after a full stop or a comma when one is near the end, at a
// space otherwise, and between characters for the scripts that have no spaces.
// A '\n' in the text starts a new line; empty lines are dropped.
// Each line holds at most kNoteLetters letters of width and bytes: a line of the - page's list with no value
// (CoopPauseTab::kListLineChars, the same number: tests/hookshot/mods_tab_test.cpp), so the native list never cuts one.
inline constexpr std::size_t kNoteLetters = 46;
// `letters`: another line's room (a title button's).
std::vector<std::string> NoteLines(const std::string& text, std::size_t letters = kNoteLetters);

enum class Input { kUp, kDown, kLeft, kRight, kDecide, kBack, kErase };

class Tab {
public:
    struct Sources {
        CoopMods::Loader* loader = nullptr;
        // Co-op's word on the mods (CoopModShare::Now): lines shown on the list. Empty: none.
        std::function<std::vector<std::string>()> coop{};
        // Where the randomizer stands (CoopRando::Rando::State): its page's status row and main button. Empty: no seed.
        std::function<CoopRando::State()> rando_state{};
        // What a valid settings string holds, in words (design-rando-settings-menu-0143 phase 1: CoopModsRuntime::
        // RandoSettingsSummary), shown first in the Settings row's help; "" while unknown. Empty: none.
        std::function<std::string(const std::string& settings_string)> rando_settings{};
        // design-rando-settings-menu-0143 phase 2: the installed OOTRR's schema, decode and encode (CoopRandoTool::Tool
        // in the game): the randomizer's page's Settings row opens every page of OOTRR's settings.
        // Not set: the row is fixed and says why.
        RandoTool rando_tool{};
        // Co-op is on (CoopModShare: connected): Generate seed's help says every player restarts. Empty: off.
        std::function<bool()> coop_on{};
        // The page's Generate seed and Cancel (CoopRando::Rando::Make / Cancel).
        std::function<bool(const CoopRando::Draft& draft, std::string* problem)> rando_make{};
        std::function<bool()> rando_cancel{};
    };
    explicit Tab(Sources sources);
    // Rows 472 + 473 (design-restart-472 phase 3): the list's last row "Reset game"; native-tabs P4: A on it asks first
    // (a question page "Reset the game?", No, stay under the cursor; B is No), its Yes calls `restart`
    // (the module: CoopPause::WantRestart, Longshot's own Restart through the kit's start file, patch 0072). Not set (the
    // tests that do not ask for it): no row.
    void OnReset(std::function<void()> restart) { restart_ = std::move(restart); }

    // The tab came to show: the folder is read again (a mod dropped in shows). The page stays.
    void Show();
    void Hide();  // typing ends, its text dropped
    // Longshot v4: the Squadala window's answers to this page's edits (Loader::PollEdits) as the page's note; the rows
    // read profile.json again after one. At every page build, before view().
    void Poll();
    bool Press(Input input);  // false: nothing took it (Back on the list: the menu closes)
    void Select(std::size_t row);
    void Click(std::size_t row, int side);  // side -1 / 1: the value's halves, 0: the name
    bool Char(std::uint32_t cp);            // into the text being typed
    bool SetTyped(const std::vector<std::uint32_t>& text);   // the text being typed, whole (emptied, then each Char)
    // Paste. A text row not being typed into asks for the clipboard on Left / Right / a click on its sides
    // (TakePasteRequest: the module reads the clipboard, which may come a moment later, and hands it to Paste
    // with into_typing false: the row takes it whole as its value). While typing, Ctrl+V / Shift+Insert (the
    // module) hand it with into_typing true: it joins the typed text. nullopt: the clipboard could not be read.
    // Text that comes after the player left the field is dropped. The setting's max_length holds in both.
    bool TakePasteRequest();
    void Paste(const std::optional<std::string>& clip, bool into_typing);
    // design-rando-settings-menu-0143 phase 5: Customize settings' Copy settings string: the string for the clipboard
    // (once known; taken once), and how the copy went (the page's note).
    // (the Advanced page's Copy settings string too)
    std::optional<std::string> TakeCopyRequest() {
        return copy_ ? std::exchange(copy_, std::nullopt) : editor_.TakeCopy();
    }
    void Copied(bool ok);
    // The Host page's Randomizer settings row (Q4): the tab opens on the mod `id`'s page (the list's place kept for
    // Back), any Customize settings draft dropped. Nothing when no loader.
    void OpenMod(const std::string& id);
    bool typing() const { return typing_ || editor_.typing(); }
    // A page under the list shows (a mod's, or the Reset game question): Back goes back, it does not close the menu.
    bool on_mod_page() const { return !mod_.empty() || asking_; }
    // Press(kBack) would be taken: typing ends, a mod's page goes back to the list, the question is No (coop_menu_handoff.h).
    bool BackTaken() const { return src_.loader != nullptr && (typing_ || !mod_.empty() || asking_); }
    CoopPauseMenu::View view() const;
    // native-tabs P4: the page's title for the left column: a mod's page its name ("" the list or the question page:
    // the tab's own name)
    std::string PageTitle() const;

private:
    // kCustomize: the randomizer's Settings row; kEdit: a row of its pages (RandoEditor, name its key).
    // The randomizer's page (design-rando-page-simple-0152): kStatus its first row (never picked), kDraft a row of what
    // the player picks (name: "preset", "seed" or "settings"; nothing of it is stored before Generate seed), kMain its one
    // main button (Main says which), kAdvanced its second page, kCopyString that page's Copy settings string.
    enum class Act { kNone, kNote, kMod, kOn, kSetting, kAbout, kReset, kNo, kYes, kCustomize, kEdit, kStatus, kDraft,
                     kMain, kAdvanced, kCopyString };
    enum class Main { kNone, kGenerate, kCancel, kRestart, kRetry };
    struct Line {
        CoopPauseMenu::Row row;
        Act act = Act::kNone;
        std::string name;  // kMod: the mod; kSetting, kDraft: the setting's key
        std::string mod;   // kSetting on the list (Enemy forms' own row): its mod; empty: the page's mod (mod_)
        // kMod whose switch is its own toggle setting (the randomizer's "on", native-tabs P4: every mod row on the
        // list is an On/Off box): that setting's key; empty: the mod's own on/off (Loader::SetOn)
        std::string key;
        std::string help;
        std::size_t pages = 0;   // kAbout: how many pages its text has
        bool own_help = false;   // the help is a mod author's own text: never looked up in the translation table
    };
    std::vector<Line> Lines() const;
    // The list page's one notice for the help box (a restart is needed, else co-op's first word on the mods); "" none
    // or not the list. Never a row (fix-rc-mods-tab-0141).
    std::string ListNotice() const;
    const std::vector<std::string>& AboutPages(const std::string& text) const;
    static bool Selectable(const Line& l);
    // Row 355 (d): the row picked, by what it is (its act, name and caption), not only by its place: the rows above it
    // come and go on their own (a "Restart needed: ..." note on the list; before fix-mods-rando-page-fit-0141 the
    // randomizer's status note on its page, now its switch row's help), and a place alone then picked another row (rc8: the Settings heading, no cursor, A did nothing).
    // Resolve: its place in `lines` now (the remembered row where it is, else the nearest row that can be picked from
    // the place it had); Sync puts selected_ there before a press reads it, Remember notes the row at selected_.
    std::size_t Resolve(const std::vector<Line>& lines) const;
    void Sync(const std::vector<Line>& lines) { selected_ = Resolve(lines); }
    void Remember(const std::vector<Line>& lines);
    void Clamp();
    void Move(int step);
    void Change(const Line& l, int step);  // Left / Right
    void Decide(const Line& l);
    void Say(std::string line);
    static bool IsText(const Line& l);
    std::size_t MaxLength(const std::string& key) const;  // the text setting's max_length (and kMaxSettingValue)
    // Why this page's text setting cannot take `text` (the randomizer's Settings string: not one); "" it can.
    std::string Refused(const std::string& key, const std::string& text) const;
    void AskPaste(const Line& l);

    Sources src_;
    std::function<void()> restart_;   // OnReset's
    bool asking_ = false;             // native-tabs P4: the question page "Reset the game?" shows (over the list)
    void Answer(bool yes);            // its No (or B) / Yes: back on the Reset game row; Yes resets
    std::string mod_;  // the mod whose page shows; empty: the list
    std::size_t selected_ = 0;
    bool picked_known_ = false;      // (Row 355 (d)) a row remembered: picked_act_, picked_name_, picked_caption_
    Act picked_act_ = Act::kNone;
    std::string picked_name_, picked_caption_;
    std::size_t list_selected_ = 0;  // where the list was, for Back
    bool typing_ = false;
    std::string typed_;
    bool paste_wanted_ = false;  // a Paste on a text row waits for the module to read the clipboard
    std::string paste_for_;      // mod + "\n" + key of the row that asked
    std::size_t about_page_ = 0;   // the page of the mod's About text on show (the help box takes 40 x 4)
    mutable std::string pages_for_;                // the text pages_ was cut from (Lines() runs often)
    mutable std::vector<std::string> pages_;
    std::string note_;  // the answer to the last press ("The host sets this")
    // Flip a toggle setting of `mod` (the row's on/off as shown); locked: says so. false: not changed.
    bool FlipSetting(const std::string& mod, const std::string& key, bool on);
    // Row 359: a "restart" choice / number setting is browsed with Left / Right
    // and set only by A (Decide): every Set of it reaches the mod at once (and, hosting, the guests). The value on show until then, for pending_mod_'s pending_key_, while its
    // stored value is still pending_base_; dropped on a move, Back, Hide or another row.
    std::string pending_mod_, pending_key_, pending_value_, pending_base_;
    void DropPending() { pending_mod_.clear(), pending_key_.clear(), pending_value_.clear(), pending_base_.clear(); }
    // The pending value of setting s on this page, if one is browsed (nullptr: none).
    const std::string* PendingFor(const CoopMods::SettingRow& s) const;
    // design-rando-settings-menu-0143 phase 2: the Customize settings pages (open over the randomizer's page).
    RandoEditor editor_;
    void OpenEditor();
    // After the editor took a press or an answer: its note to the foot, the cursor where it asks (back on the
    // Customize settings row when it closed).
    void FollowEditor();
    bool editor_was_open_ = false;
    bool EditorShown() const { return editor_.open() && !editor_hidden_; }
    void CloseEditor() { editor_.Close(), editor_was_open_ = editor_hidden_ = copy_asked_ = false; }

    // The randomizer's page (design-rando-page-simple-0152). What the player picks is draft_ (none: the stored rows, with
    // an empty Seed); Generate seed hands it to Rando::Make, and until its seed is ready nothing is stored or sent.
    struct RandoNow {
        CoopRando::State state;
        CoopRando::Draft picks;    // what the page shows: the draft, else what is stored (a guest: the host's)
        std::vector<std::pair<std::string, std::string>> offered;   // the presets: id, name
        bool guest = false;        // the host's rows count: nothing to pick or make here
        bool on = false;           // the stored switch
        bool changed = false;      // the picks are not what is stored
        Main main = Main::kNone;
    };
    RandoNow Rando() const;
    void RandoLines(std::vector<Line>& out, const RandoNow& now, const std::vector<CoopMods::SettingRow>& settings) const;
    void AdvancedLines(std::vector<Line>& out, const RandoNow& now, const std::vector<CoopMods::SettingRow>& settings,
                       const std::string& about) const;
    std::string SettingsValue(const CoopRando::Draft& picks) const;   // "As the preset", "3 changed"
    // Why the row cannot be used now ("The host sets this", a seed is being made).
    std::string Blocked(const Line& l) const;
    void StepPreset(int step, bool wrap);
    void PressMain();
    // The value of a text row (a setting's, or the draft's), and it stored where it belongs.
    std::string TextOf(const Line& l) const;
    bool StoreText(const Line& l, const std::string& text, std::string* problem);
    void FollowMake();     // Make's seed ended: the draft is done with (ready) or kept (failed, cancelled)
    void OpenPage(const std::string& mod);   // the page of `mod` from its start
    void ShowAdvanced(bool on);
    void CopyString();
    void PollCopy();
    std::optional<CoopRando::Draft> draft_;
    bool making_ = false;      // Generate seed was pressed here and its seed is not there yet
    bool cancelled_ = false;   // ... and Cancel after it
    bool advanced_ = false;    // the Advanced page shows
    // Copy settings string of a preset OOTRR itself must word: asked through the editor, not shown.
    bool editor_hidden_ = false, copy_asked_ = false;
    std::optional<std::string> copy_;
};

// The module's part: tab 2 of hos_coop_menu.h. Before CoopModsRuntime::Start (or with no loader): no tab.
// A text cut into pages that each fit the help box (CoopPauseTab::kHelpWidth x kHelpLines) whole, at a space or a
// stop where one is near: nothing is ever cut with "...". Empty text: no page. lead: the bytes of a notice put in front
// of the text; the first page does not end inside it when a fair part of the text after it fits.
std::vector<std::string> HelpPages(const std::string& text, std::size_t lead = 0);
bool Available();
const char* TabName();
// The tab's page as the pause menu's - page draws it (0.11.9: the Mods tab right of Map): its rows, and whether a
// mod's own page shows (Back goes to the list) rather than the list. False before the tab is made. Also the page of
// Hookshot's Mods tab, built on the game's main thread (CoopPause::Tick, coop_menu_handoff.h: row 279).
bool View(CoopPauseMenu::View* out, bool* on_mod_page);
bool MenuInput(int event, int arg, int arg2);
bool Key(std::uint32_t vk, bool repeat);  // while typing: the tab's
bool Char(std::uint32_t cp);
bool SetTyped(const std::vector<std::uint32_t>& text);   // the Squadala window's text field (Tab::SetTyped)
bool KeysTaken();
// The clipboard text for the Mods tab (coop_pause.cpp reads it): into the field being typed (Ctrl+V /
// Shift+Insert) or onto the selected text row (the pad's Paste). TakePasteRequest: a text row asked (once).
void Paste(const std::optional<std::string>& clip, bool into_typing);
bool TakePasteRequest();
// design-rando-settings-menu-0143 phase 5: Copy settings string's text, once (coop_pause.cpp copies it: CopyThen),
// and how that went; OpenRandomizer: the tab on the randomizer's page (the Host page's Randomizer settings row).
std::optional<std::string> TakeCopyRequest();
void Copied(bool ok);
void OpenRandomizer();

}  // namespace CoopModsTab
