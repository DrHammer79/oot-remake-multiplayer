// SPDX-License-Identifier: GPL-3.0-or-later
// The mods list on Longshot v4: `"mods"` of `<LONGSHOT_PROFILE>/profile.json` (design-longshot4-p4 2.9 P-A).
//
// v4 has one list, read by its loader at the game's start and by its builder for the build stamp
// (game/crates/api/src/loader/list.rs head): array order, "a mod lower in it wins a file two mods have", `"on"` missing
// = on, an id twice = its first entry counts, unknown keys kept. `"path": "mods/<folder>"` marks a manual mod (a folder
// in the profile's mods/); an entry without it is a store mod. The module reads the file strictly by those rules and
// fills the same list the Mods page, Original game and the randomizer use (HosCoopModsList, hos_coop_mods.h) in OUR
// order: first row wins, so rows are the array reversed.
//
// The module never writes profile.json while the game runs (the loader owns it; edits go through mods-host, the
// squadala-ui pipe's mods_set / mods_move). The one exception is the boot fix-up of Original game, before the loader
// opens the file (coop_start_merge): SetOnText / AddEntryText edit the text and keep every other byte.
#ifndef COOP_PROFILE_MODS_H
#define COOP_PROFILE_MODS_H
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hos_coop_mods.h"

namespace CoopProfileMods {

inline constexpr const char* kFile = "profile.json";
inline constexpr const char* kProfileEnv = "LONGSHOT_PROFILE";
inline constexpr std::size_t kMaxText = 1u << 20;   // list.rs LIST_MAX: a file this long or longer is not a list
inline constexpr const char* kRecorded = "mods_recorded";   // list.rs RECORDED

// The co-op puppet pack, ONE place for its folder and row name (design-v4-kit-mods P2, R1). Longshot 4 (LONGSHOT_PROFILE
// set): <profile>/mods/coop-puppet, the kit's `local/coop-puppet`, row name "coop-puppet" (NameOf: the entry's
// "path": "mods/coop-puppet"). Longshot v3: <game>/mods/contents/0400486024DEC000/coop-puppet, row name the same path.
inline constexpr const char* kPackV3 = "contents/0400486024DEC000/coop-puppet";
inline constexpr const char* kPackV4 = "coop-puppet";
inline std::filesystem::path ProfileFromEnv() {
    const char* p = std::getenv(kProfileEnv);
    if (p == nullptr || *p == '\0') return {};
    const std::string s(p);
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}
// The pack's row name (relative to the mods folder the game reads, '/' between parts).
inline std::string PackName() { return ProfileFromEnv().empty() ? kPackV3 : kPackV4; }
// The pack's folder: v4 <profile>/mods/coop-puppet, v3 under `game_dir`.
inline std::filesystem::path PackDir(const std::filesystem::path& game_dir) {
    if (const std::filesystem::path profile = ProfileFromEnv(); !profile.empty()) return profile / "mods" / kPackV4;
    return game_dir / "mods" / "contents" / "0400486024DEC000" / "coop-puppet";
}

struct Entry {
    std::string id;
    std::string path;   // "mods/<folder>" for a manual mod; empty for a store mod
    bool on = true;
};

struct List {
    bool ok = false;         // false: not a list (nothing of it is used; the page says it cannot be read)
    bool recorded = false;   // "mods_recorded" present: a mods/ folder the list does not name starts OFF (loader/mod.rs:1840)
    std::vector<Entry> entries;   // the file's order (the last one wins); an id twice: only its first entry
    std::string why;              // !ok: what is wrong, for the one log line
};

// The list by list.rs's rules: one JSON object (a UTF-8 byte order mark before it allowed), `"mods"` at most once and
// an array of objects, each with exactly one `"id"` string and at most one `"on"` that is true or false. No `"mods"`:
// an empty list (ok).
List Parse(std::string_view text);

// The folder name of a manual mod ("mods/<folder>" -> "<folder>"), empty when the entry has no such path.
std::string Folder(const Entry& e);
// The name the page shows and the module compares: the folder for a manual mod, else the id.
std::string NameOf(const Entry& e);

// The list in our order (first row wins): entries reversed, off = !on. Over HOS_COOP_MODS_MAX entries: the winning
// ones are kept. A list that is not ok fills an empty one.
void Fill(const List& list, HosCoopModsList* out);

// Whether a mod folder holds a code file as mods-stamp names one (Part::of_file, mods-stamp/src/lib.rs:65-78):
// `sites.toml`, `exefs/<x>.ips`, `exefs/<x>.pchtxt`, `exefs/subsdk<digit>`. Such a mod's switch is in the build stamp,
// so the boot fix-up never switches it (design 2.9 P-A, review G7 CHANGES 3).
bool HasCode(const std::filesystem::path& folder);
bool IsCodeFile(std::string_view rel);   // rel: the path under the mod's folder, '/' between parts

// The text with the FIRST entry of `id` switched: `"on": <on>` replaced in place, or added after its `"id"` member when
// it has none. Every other byte kept. nullopt when the text is not a list or has no such entry.
std::optional<std::string> SetOnText(std::string_view text, std::string_view id, bool on);
// The text with one entry added at the END of `"mods"` (a `"mods"` array is added when there is none):
// `{ "id": ..., "path": ..., "on": ... }`. Every other byte kept. nullopt when the text is not a list.
std::optional<std::string> AddEntryText(std::string_view text, const Entry& e);

// Reads <profile>/profile.json (no file: an ok empty list).
List Read(const std::filesystem::path& profile);
// Longshot 4's game file: <profile>/profile.json's top-level "game" string (the kit writes the player's .nup there,
// longshot-install.ps1 New-SquadalaProfile), a relative one taken under <profile>. Empty when there is no file, it is
// not one JSON object, it has no "game" or "game" is not a non-empty string (design-v4-kit-mods-p2b). Never writes.
std::filesystem::path GameFile(const std::filesystem::path& profile);

// The list the game starts with (design 2.9 P-A "what this run uses"): kept by the boot call (hos_coop_before_mods,
// before v4's loader reads the file); the Mods page's "Restart needed" compares today's list with it. nullopt: no boot
// call came (an older game), and the Loader's own read at its start stands in.
void SetBoot(List list);
std::optional<List> Boot();

// The module's own switches (CoopMods::Loader::AskOn: a randomizer seed, the seed gate) asked while no Squadala window
// could make them: a game the kit starts has no window, so they wait for the next start, whose boot call
// (CoopStartMerge::BootSwitches) makes them in profile.json before the game reads it. One a line,
// "on<TAB><id><TAB><path>" or "off<TAB><id><TAB><path>" (path: the entry's "mods/<folder>"); the last line of an id wins.
// In <profile>/squadala/ (CoopStartMerge::SavedHome), each profile its own (local co-op's profileB-D too).
inline constexpr const char* kSwitchFile = "coop-switch.txt";
struct Switch {
    std::string id;
    std::string path;
    bool on = false;
};
std::filesystem::path SwitchFile(const std::filesystem::path& profile);
std::vector<Switch> ParseSwitches(std::string_view text);
std::string SwitchesText(const std::vector<Switch>& switches);
std::vector<Switch> ReadSwitches(const std::filesystem::path& profile);
// One switch added to the profile's file (an earlier one of the same id replaced). false and `error`: not written.
bool AskAtStart(const std::filesystem::path& profile, const Switch& s, std::string* error);
// Those ids taken out of the profile's file (the file removed when none is left): a switch made since (the window, the
// page's SetOn, profile.json has it now) is the last choice, so the next boot must not make an older ask. true when
// there was nothing to take out; false and `error`: the file could not be written.
bool ForgetAtStart(const std::filesystem::path& profile, const std::vector<std::string>& ids, std::string* error);

}  // namespace CoopProfileMods
#endif
