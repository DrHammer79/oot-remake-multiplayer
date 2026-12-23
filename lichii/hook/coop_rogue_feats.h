// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the feats (reports/design-design-trial-feats-0153.md, phases 1 and 2). Pure: numbers in, events out, and
// the text of the records file; the module's side is hookshot/src/coop_rogue_feats_game.h.
//
// A feat is a goal over one run or many ("Reach wave 10", "Defeat 1000 enemies"). Every game keeps its own, solo and
// in a party alike, from numbers it already has: the run's (trial_run: a guest mirrors the owner's), its own Link and
// its own picks. Nothing is sent. Only what happens while we are in the arena counts.
//
// The lasting part is lines of coop-trial-records.txt (coop_rogue_records.h):
//   "feat1 <id> <count> <yyyy-mm-dd|->"   one per feat touched; the date is the day it was done, "-" while open.
// <count> is the counter (feat 8: a bit per arena id). Every other line is kept byte for byte where it is.
//
// What a done feat gives (phase 2) is asked in ONE place, Opened(feat): a boon of this table, a pick row of the arsenal
// (its `feat`), whatever else names a feat. Nothing that was open before the feats came waits for one
// (tests/lichii/rogue_feats_test.cpp). Each player's own switch "Feat rewards: All open" (coop-options.ini
// trial_feat_rewards = all) gives everything without the feats; it never marks one done.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop_rogue_level.h"

namespace CoopRogueFeats {

enum class Counts : std::uint8_t {
    best_wave,      // the highest wave of a whole run
    wave_no_fall,   // the same, our Link never down or dead in it
    kills,          // the party's kills while we are in the arena, over every run
    arenas,         // a bit per arena in which a whole run reached kArenaWave
    level,          // the highest party level of a whole run
    top_pick,       // a pick of ours at its top level
    combo,          // a combo among our picks
};
inline constexpr std::uint32_t kArenaWave = 5;

// What a done feat gives its player, for good: small, and only these; the rest is new pick rows (arsenal Row::feat).
enum class Gives : std::uint8_t {
    mark,     // the mark on the list
    reroll,   // one more reroll in each run
    fairy,    // a bottled fairy as each run begins for him
};

struct Row {
    std::uint8_t id = 0;   // in the file: never given to another goal
    Counts counts = Counts::best_wave;
    std::uint32_t need = 1;
    const char* goal = "";   // the page's row and the banner (at most 24 letters: CoopPauseTab::kRowChars)
    const char* help = "";
    Gives gives = Gives::mark;
};

// The one table: ids are stable, the numbers may be balanced. Ids 12-15 are phase 3's (kinds, elites, boss waves),
// 16-31 the other 0153 designs'.
inline constexpr std::array<Row, 11> kFeats{{
    {1, Counts::best_wave, 5, "Reach wave 5", "In one run, in the arena from wave 1 on."},
    {2, Counts::best_wave, 10, "Reach wave 10", "In one run, in the arena from wave 1 on.", Gives::reroll},
    {3, Counts::best_wave, 20, "Reach wave 20", "In one run, in the arena from wave 1 on."},
    {4, Counts::best_wave, 30, "Reach wave 30", "In one run, in the arena from wave 1 on."},
    {5, Counts::kills, 1000, "Defeat 1000 enemies",
     "Every enemy the party defeats while you are in the arena, over all your runs.", Gives::fairy},
    {6, Counts::kills, 5000, "Defeat 5000 enemies",
     "Every enemy the party defeats while you are in the arena, over all your runs."},
    {7, Counts::wave_no_fall, 10, "Wave 10 without falling",
     "In one run, in the arena from wave 1 on: your Link never goes down, a fairy's help counts as a fall."},
    {8, Counts::arenas, 3, "Wave 5 in three arenas",
     "Reach wave 5 in three different arenas, each in a run you are in from wave 1 on."},
    {9, Counts::level, 15, "Party level 15 in a run", "In one run, in the arena from wave 1 on."},
    {10, Counts::top_pick, 1, "A pick at its top level", "Take the same upgrade until it can go no higher."},
    {11, Counts::combo, 1, "Make a combo", "Bring two picks that belong together to their top level, then take their combo."},
}};

// What it gives, in words ("+1 reroll each run."); "" for a mark.
std::string_view GivesText(const Row& row);

// What we have of one feat.
struct Have {
    std::uint32_t count = 0;
    std::string date = {};   // the day it was done ("" open)
    bool Done() const { return !date.empty(); }
    bool Touched() const { return count != 0 || Done(); }
    bool operator==(const Have&) const = default;
};
using Book = std::array<Have, kFeats.size()>;   // by kFeats index

// The feat's place in kFeats, or nothing.
std::optional<std::size_t> IndexOf(std::uint8_t id);
// The count as the page shows it ("6 / 10"): arenas counted, never past the number needed; a done feat: that number.
std::uint32_t Shown(const Row& row, const Have& have);

struct Line {
    std::uint8_t id = 0;
    Have have = {};
    bool operator==(const Line&) const = default;
};
// One line of the file, or nothing (another line type, another version's feat line, a hand edit that does not read).
std::optional<Line> ParseFeat(std::string_view line);
std::string FormatFeat(const Line& line);
// Every feat of kFeats in the file (a feat with two lines: the further of both).
Book ReadFeats(std::string_view file_text);
// The file's text with 'book' in it: a feat's line replaced where it is (a second one of the same feat dropped), a new
// one at the end, everything else byte for byte as it was (a feat id this version does not know too).
std::string PutFeats(std::string_view file_text, const Book& book);
// The further of the two for each feat (two games of one PC share the file: neither takes from the other).
Book Merged(const Book& a, const Book& b);

// ---- what the feats open (any thread) ----
static_assert([] {
    for (const Row& r : kFeats) {
        if (r.id == 0 || r.id > 31) return false;
    }
    return true;
}(), "a feat's id is its bit");
// The done feats of a book, bit = id.
std::uint32_t DoneBits(const Book& book);
// The module's: what is done now; the options': the player's switch.
void SetDone(std::uint32_t bits);
void SetAllOpen(bool all);
bool AllOpen();
// What is open for this player now, bit = id (All open: every bit), as CoopRogueLevel::Me::opened takes it.
std::uint32_t OpenedBits();
// Whether what waits for 'feat' is open (0, no feat: always).
bool Opened(std::uint8_t feat);
// Whether a feat that gives this is open.
bool Has(Gives boon);

// The result card's line of the feats done in a run, in the order they were done: "Feats: Reach wave 10 (+2 more)", the
// last one named; "" none.
std::string DoneLine(std::span<const std::uint8_t> ids, const std::string& feats, const std::string& more);

// What our picks say.
struct PickFacts {
    bool top = false;     // one is at its top level (a row with levels: no refill, no gift)
    bool combo = false;   // one is a combo
};
PickFacts FactsOf(const CoopRogueLevel::Picks& picks);

// The run as our game knows it now.
struct RunFacts {
    std::uint32_t run_id = 0;
    bool waves = false;      // the waves are on (else: before them, or the run is over)
    bool in_arena = false;   // we are in the arena
    std::uint8_t arena = 0;  // CoopRogue::kArenas index
    std::uint32_t wave = 0;
    std::uint32_t level = 0;
    std::uint32_t kills = 0;
    bool fell = false;       // our Link was down or dead at some time in this run's waves
    PickFacts picks = {};
};

class Engine {
public:
    const Book& book() const { return book_; }
    // What the file holds, joined with ours.
    void Join(const Book& file) { book_ = Merged(book_, file); }
    // A look at the run (any rate; a value that comes late only counts later). today: "yyyy-mm-dd". The ids done now.
    std::vector<std::uint8_t> Step(const RunFacts& f, const std::string& today);
    // No run is on.
    void Idle() { run_ = Run{}; }

private:
    struct Run {
        std::optional<std::uint32_t> id = {};
        bool was_in = false;   // in the arena at some time of its waves
        bool in = false;       // at the last look at its waves
        bool whole = false;    // from wave 1 on, never out
        bool fell = false;
        std::uint32_t kills = 0;   // the run's kills we have looked at
    };
    Run run_;
    Book book_ = {};
};

}  // namespace CoopRogueFeats
