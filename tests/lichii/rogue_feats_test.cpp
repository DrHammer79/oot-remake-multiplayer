// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the feats (lichii/hook/coop_rogue_feats.h; design-trial-feats-0153 phase 1): every goal's rule, who
// counts what (whole run, late joiner, rejoin, another owner), and the records file's lines.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "coop_rogue_arsenal.h"
#include "coop_rogue_feats.h"
#include "coop_rogue_records.h"
#include "coop_rogue_run.h"

namespace {

using namespace CoopRogueFeats;
using Ids = std::vector<std::uint8_t>;
const std::string kDay = "2026-12-23";

RunFacts At(std::uint32_t wave, std::uint32_t kills = 0, std::uint32_t run = 7) {
    RunFacts f;
    f.run_id = run;
    f.waves = true;
    f.in_arena = true;
    f.wave = wave;
    f.kills = kills;
    f.level = 1;
    return f;
}
RunFacts Over(RunFacts f) {
    f.waves = false;
    return f;
}
const Have& Of(const Engine& e, std::uint8_t id) { return e.book()[*IndexOf(id)]; }
bool Did(const Ids& ids, std::uint8_t id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

}  // namespace

TEST_CASE("rogue feats: the table: ids once, below the other designs', goals that fit a row") {
    std::set<int> ids;
    for (const Row& r : kFeats) {
        CHECK(ids.insert(r.id).second);
        CHECK(r.id >= 1);
        CHECK(r.id < 12);   // (12-15: phase 3; 16-31: the other 0153 designs)
        CHECK(r.need >= 1);
        CHECK(std::string_view(r.goal).size() <= 24);   // (CoopPauseTab::kRowChars)
        CHECK_FALSE(std::string_view(r.help).empty());
    }
    CHECK(kFeats[*IndexOf(8)].need <= CoopRogue::kArenas.size());
    CHECK_FALSE(IndexOf(0));
    CHECK_FALSE(IndexOf(12));
}

TEST_CASE("rogue feats: nothing that was there before the feats waits for one") {
    // (every arsenal row up to momentum's last, sure_footing: the picks of 0.15.2; later rows may name a feat)
    bool old = true;
    for (const auto& r : CoopRogueArsenal::kRows) {
        CAPTURE(r.id);
        if (old) CHECK(r.feat == 0);
        CHECK((r.feat == 0 || IndexOf(r.feat)));
        old = old && r.id != "sure_footing";
    }
    CHECK_FALSE(old);
    for (const auto& r : CoopRogueLevel::Table()) {   // (the heart, the arms, the refills: grants have none)
        CAPTURE(r.name);
        if (r.kind == CoopRogueLevel::Kind::grant) CHECK(r.feat == 0);
    }
}

TEST_CASE("rogue feats: what is open: done feats, or everything with All open, the boons and their words") {
    struct Back {   // (the module's and the options' values as they were)
        ~Back() {
            SetDone(0);
            SetAllOpen(false);
        }
    } back;
    SetDone(0);
    SetAllOpen(false);
    CHECK(Opened(0));   // (no feat)
    CHECK_FALSE(Opened(2));
    CHECK_FALSE(Has(Gives::reroll));
    CHECK_FALSE(Has(Gives::fairy));
    Book book;
    book[*IndexOf(2)] = {9, ""};   // (on its way: not done)
    CHECK(DoneBits(book) == 0);
    book[*IndexOf(2)] = {10, kDay};
    CHECK(DoneBits(book) == 1u << 2);
    SetDone(DoneBits(book));
    CHECK(Opened(2));
    CHECK_FALSE(Opened(5));
    CHECK(Has(Gives::reroll));
    CHECK_FALSE(Has(Gives::fairy));
    CHECK_FALSE(Opened(200));   // (another version's id)
    SetAllOpen(true);
    for (const Row& r : kFeats) CHECK(Opened(r.id));
    CHECK(Has(Gives::fairy));
    CHECK(OpenedBits() == ~std::uint32_t{0});
    SetAllOpen(false);
    CHECK_FALSE(Opened(5));     // (the switch marks nothing done)
    int boons = 0;
    for (const Row& r : kFeats) {
        CHECK((r.gives == Gives::mark) == GivesText(r).empty());
        boons += r.gives != Gives::mark ? 1 : 0;
    }
    CHECK(boons == 2);
}

TEST_CASE("rogue feats: the result card's line") {
    CHECK(DoneLine({}, "Feats", "more").empty());
    CHECK(DoneLine(Ids{1}, "Feats", "more") == "Feats: Reach wave 5");
    CHECK(DoneLine(Ids{1, 8, 2}, "Feats", "more") == "Feats: Reach wave 10 (+2 more)");
}

TEST_CASE("rogue feats: best wave: done once, at its wave, in a whole run") {
    Engine e;
    CHECK(e.Step(At(1), kDay).empty());
    CHECK(e.Step(At(4), kDay).empty());
    CHECK(Of(e, 1).count == 4);
    CHECK(e.Step(At(5), kDay) == Ids{1});
    CHECK(Of(e, 1).date == kDay);
    CHECK(e.Step(At(6), kDay).empty());   // (said once)
    CHECK(Shown(kFeats[0], Of(e, 1)) == 5);
    CHECK(Shown(kFeats[1], Of(e, 2)) == 6);
    // the next run does not add up: the best counts
    CHECK(e.Step(At(1, 0, 8), kDay).empty());
    CHECK(Of(e, 2).count == 6);
    const Ids ten = e.Step(At(10, 0, 8), kDay);
    CHECK(Did(ten, 2));
    CHECK(Did(ten, 7));
}

TEST_CASE("rogue feats: a joiner at wave 8: no whole-run goal at wave 10, the kills from there on") {
    Engine e;
    RunFacts f = At(7, 200);
    f.in_arena = false;   // (waiting for the next wave)
    CHECK(e.Step(f, kDay).empty());
    CHECK(e.Step(At(8, 210), kDay).empty());
    f = At(10, 260);
    f.level = 20;
    CHECK(e.Step(f, kDay).empty());
    CHECK_FALSE(Of(e, 2).Touched());
    CHECK_FALSE(Of(e, 7).Touched());
    CHECK_FALSE(Of(e, 8).Touched());
    CHECK_FALSE(Of(e, 9).Touched());
    CHECK(Of(e, 5).count == 50);
    CHECK(Of(e, 6).count == 50);
    // his own picks count
    f.picks = {true, true};
    const Ids got = e.Step(f, kDay);
    CHECK(got == Ids{10, 11});
}

TEST_CASE("rogue feats: out and back: from there on, never the whole run again") {
    Engine e;
    e.Step(At(1, 5), kDay);
    CHECK(Of(e, 5).count == 5);   // (in from wave 1 on: a guest's first look may come after the first kills)
    RunFacts out = At(3, 40);
    out.in_arena = false;
    e.Step(out, kDay);
    e.Step(At(5, 60), kDay);
    CHECK(Of(e, 5).count == 5);
    CHECK_FALSE(Of(e, 1).Done());
    e.Step(At(6, 63), kDay);
    CHECK(Of(e, 5).count == 8);
    // left the run and rejoined it
    e.Idle();
    e.Step(At(7, 90), kDay);
    e.Step(At(8, 91), kDay);
    CHECK(Of(e, 5).count == 9);
    CHECK_FALSE(Of(e, 1).Done());
}

TEST_CASE("rogue feats: kills: over runs, the last ones with the run's end, another owner's lower number is no minus") {
    Engine e;
    e.Step(At(1), kDay);
    e.Step(At(2, 30), kDay);
    e.Step(Over(At(2, 34)), kDay);
    CHECK(Of(e, 5).count == 34);
    e.Step(Over(At(2, 34)), kDay);
    CHECK(Of(e, 5).count == 34);
    e.Step(At(1, 0, 8), kDay);
    e.Step(At(2, 10, 8), kDay);
    CHECK(Of(e, 5).count == 44);
    e.Step(At(2, 7, 8), kDay);    // (taken over with an older number)
    CHECK(Of(e, 5).count == 44);
    e.Step(At(2, 9, 8), kDay);
    CHECK(Of(e, 5).count == 46);
    const Ids got = e.Step(At(3, 2000, 8), kDay);
    CHECK(got == Ids{5});
    CHECK(Of(e, 6).count > 1000);
    // a run watched from outside to its end: nothing
    Engine out;
    RunFacts f = At(5, 100);
    f.in_arena = false;
    out.Step(f, kDay);
    out.Step(Over(At(5, 120)), kDay);
    CHECK(out.book() == Book{});
}

TEST_CASE("rogue feats: a fall ends wave 10 without falling for this run, not for the next") {
    Engine e;
    e.Step(At(1), kDay);
    e.Step(At(6), kDay);
    RunFacts f = At(7);
    f.fell = true;
    e.Step(f, kDay);
    Ids got = e.Step(At(10), kDay);
    CHECK(Did(got, 2));
    CHECK_FALSE(Did(got, 7));
    CHECK(Of(e, 7).count == 6);
    e.Step(At(1, 0, 8), kDay);
    CHECK(Did(e.Step(At(10, 0, 8), kDay), 7));
}

TEST_CASE("rogue feats: wave 5 in three arenas: each arena once, and party level 15") {
    Engine e;
    std::uint32_t run = 1;
    for (const std::uint8_t arena : {0, 0, 3}) {
        RunFacts f = At(1, 0, ++run);
        f.arena = arena;
        e.Step(f, kDay);
        f.wave = 5;
        CHECK_FALSE(Did(e.Step(f, kDay), 8));
    }
    CHECK(Shown(kFeats[*IndexOf(8)], Of(e, 8)) == 2);
    RunFacts f = At(1, 0, ++run);
    f.arena = 1;
    e.Step(f, kDay);
    f.wave = 5;
    CHECK(Did(e.Step(f, kDay), 8));
    CHECK(Shown(kFeats[*IndexOf(8)], Of(e, 8)) == 3);
    f.level = 14;
    CHECK_FALSE(Did(e.Step(f, kDay), 9));
    f.level = 15;
    CHECK(Did(e.Step(f, kDay), 9));
}

TEST_CASE("rogue feats: picks: a row with levels at its top, a combo, no gift or refill") {
    namespace lv = CoopRogueLevel;
    const lv::Row* climbs = nullptr;
    const lv::Row* combo = nullptr;
    for (const lv::Row& r : lv::Table()) {
        if (climbs == nullptr && r.kind == lv::Kind::weapon && r.max_level > 1) climbs = &r;
        if (combo == nullptr && r.kind == lv::Kind::combo) combo = &r;
    }
    REQUIRE(climbs != nullptr);
    REQUIRE(combo != nullptr);
    lv::Picks p;
    CHECK_FALSE(FactsOf(p).top);
    p.rows = {{climbs->id, static_cast<std::uint8_t>(climbs->max_level - 1)}, {lv::kGrantBombs, 1}, {lv::kGrantHammer, 1}, {250, 9}};
    CHECK_FALSE(FactsOf(p).top);
    CHECK_FALSE(FactsOf(p).combo);
    p.rows[0].second = static_cast<std::uint8_t>(climbs->max_level);
    CHECK(FactsOf(p).top);
    p.rows = {{combo->id, 1}};
    CHECK(FactsOf(p).combo);
}

TEST_CASE("rogue feats: a line of the file, and what is none") {
    CHECK(ParseFeat("feat1 5 340 -") == Line{5, {340, ""}});
    CHECK(ParseFeat("feat1 1 5 2026-12-23\r\n") == Line{1, {5, "2026-12-23"}});
    CHECK(FormatFeat({5, {340, ""}}) == "feat1 5 340 -");
    CHECK(FormatFeat({1, {5, kDay}}) == "feat1 1 5 2026-12-23");
    for (const char* bad : {"", "feat1", "feat1 5 340", "feat1 5 340 - x", "feat2 5 340 -", "feat1 0 1 -", "feat1 300 1 -",
                            "feat1 5 -1 -", "feat1 5 3x -", "feat1 5 3 today", "feat1 5 3 2026/12/23", "# feat1 5 3 -"}) {
        CAPTURE(bad);
        CHECK_FALSE(ParseFeat(bad));
    }
}

TEST_CASE("rogue feats: the file: old v1 + v2 + feat1 lines in any order: all kept, feat1 replaced in place") {
    const std::string text = "# mine\r\n"
                             "v1 BarinadeStage 1 6 242000 21 4 2026-12-14\n"
                             "feat1 5 340 -\n"
                             "\n"
                             "v2 rank 3 something new\n"
                             "feat1 14 12 -\n"          // (a feat this version does not know)
                             "feat1 1 5 2026-12-20\n"
                             "feat1 5 100 -\n"          // (the same feat twice: the further counts)
                             "v1 GanondorfStage 2 3 90000 9 2 2026-12-15";
    Book book = ReadFeats(text);
    CHECK(book[*IndexOf(5)].count == 340);
    CHECK(book[*IndexOf(1)].Done());
    book[*IndexOf(5)] = {1000, kDay};
    book[*IndexOf(2)] = {7, ""};
    const std::string next = PutFeats(text, book);
    CHECK(next == "# mine\r\n"
                  "v1 BarinadeStage 1 6 242000 21 4 2026-12-14\n"
                  "feat1 5 1000 2026-12-23\n"
                  "\n"
                  "v2 rank 3 something new\n"
                  "feat1 14 12 -\n"
                  "feat1 1 5 2026-12-20\n"
                  "v1 GanondorfStage 2 3 90000 9 2 2026-12-15\n"
                  "feat1 2 7 -\n");
    CHECK(PutFeats(next, ReadFeats(next)) == next);
    CHECK(PutFeats("", Book{}).empty());
    CHECK(PutFeats("a\r\n", book).find("feat1 2 7 -\r\n") != std::string::npos);   // (the file's own line ends)
    // the result's record beside them: both line types stay
    const auto rec = CoopRogue::AddRecord(next, CoopRogue::Record{"BarinadeStage", 1, 9, 300000, 60, 8, kDay});
    CHECK(ReadFeats(rec.text) == ReadFeats(next));
    CHECK(rec.text.find("feat1 14 12 -\n") != std::string::npos);
    CHECK(rec.text.find("v2 rank 3 something new\n") != std::string::npos);
}

TEST_CASE("rogue feats: two games of one PC: the further of both, the first day it was done") {
    Book a{}, b{};
    a[*IndexOf(5)] = {300, ""};
    b[*IndexOf(5)] = {200, ""};
    a[*IndexOf(8)] = {0b0001, ""};
    b[*IndexOf(8)] = {0b1000, ""};
    a[*IndexOf(1)] = {4, ""};
    b[*IndexOf(1)] = {5, "2026-12-21"};
    a[*IndexOf(2)] = {10, "2026-12-22"};
    b[*IndexOf(2)] = {10, "2026-12-20"};
    const Book m = Merged(a, b);
    CHECK(m == Merged(b, a));
    CHECK(m[*IndexOf(5)].count == 300);
    CHECK(m[*IndexOf(8)].count == 0b1001);
    CHECK(m[*IndexOf(1)].date == "2026-12-21");
    CHECK(m[*IndexOf(2)].date == "2026-12-20");
    // a done feat read back is never counted or said again
    Engine e;
    e.Join(m);
    e.Step(At(1), kDay);
    CHECK_FALSE(Did(e.Step(At(5), kDay), 1));
    CHECK(Of(e, 1).date == "2026-12-21");
}
