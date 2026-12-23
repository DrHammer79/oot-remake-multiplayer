// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the feats (coop_rogue_feats.h).
#include "coop_rogue_feats.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <charconv>
#include <limits>

namespace CoopRogueFeats {
namespace {

constexpr std::string_view kTag = "feat1";

std::vector<std::string_view> Words(std::string_view line) {
    std::vector<std::string_view> out;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        const std::size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
        if (i > start) out.push_back(line.substr(start, i - start));
    }
    return out;
}

template <typename T>
bool Num(std::string_view s, T& v) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}

bool IsDate(std::string_view s) {
    if (s.size() != 10) return false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const bool dash = i == 4 || i == 7;
        if (dash ? s[i] != '-' : s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

// The next line of 'text' from 'at', with its line end.
std::string_view NextLine(std::string_view text, std::size_t& at) {
    const std::size_t end = text.find('\n', at);
    const std::size_t stop = end == std::string_view::npos ? text.size() : end + 1;
    const std::string_view line = text.substr(at, stop - at);
    at = stop;
    return line;
}

std::string_view Bare(std::string_view line) {
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.remove_suffix(1);
    return line;
}

Have Further(const Row& row, const Have& a, const Have& b) {
    Have out;
    out.count = row.counts == Counts::arenas ? (a.count | b.count) : std::max(a.count, b.count);
    if (a.Done() && b.Done()) {
        out.date = std::min(a.date, b.date);
    } else {
        out.date = a.Done() ? a.date : b.date;
    }
    return out;
}

// How far a feat is, in the number its row needs.
std::uint32_t Reached(const Row& row, std::uint32_t count) {
    return row.counts == Counts::arenas ? static_cast<std::uint32_t>(std::popcount(count)) : count;
}

}  // namespace

std::optional<std::size_t> IndexOf(std::uint8_t id) {
    for (std::size_t i = 0; i < kFeats.size(); ++i) {
        if (kFeats[i].id == id) return i;
    }
    return std::nullopt;
}

std::string_view GivesText(const Row& row) {
    switch (row.gives) {
    case Gives::reroll: return "+1 reroll each run.";
    case Gives::fairy: return "A bottled fairy at the start of each run.";
    case Gives::mark: break;
    }
    return {};
}

namespace {
std::atomic<std::uint32_t> g_done{0};
std::atomic<bool> g_all_open{false};
}  // namespace

std::uint32_t DoneBits(const Book& book) {
    std::uint32_t bits = 0;
    for (std::size_t i = 0; i < book.size(); ++i) {
        if (book[i].Done()) bits |= std::uint32_t{1} << kFeats[i].id;
    }
    return bits;
}

void SetDone(std::uint32_t bits) { g_done.store(bits, std::memory_order_relaxed); }
void SetAllOpen(bool all) { g_all_open.store(all, std::memory_order_relaxed); }
bool AllOpen() { return g_all_open.load(std::memory_order_relaxed); }
std::uint32_t OpenedBits() { return AllOpen() ? ~std::uint32_t{0} : g_done.load(std::memory_order_relaxed); }

bool Opened(std::uint8_t feat) {
    return feat == 0 || AllOpen() || (feat < 32 && ((OpenedBits() >> feat) & 1u) != 0);
}

bool Has(Gives boon) {
    return std::any_of(kFeats.begin(), kFeats.end(), [boon](const Row& r) { return r.gives == boon && Opened(r.id); });
}

std::string DoneLine(std::span<const std::uint8_t> ids, const std::string& feats, const std::string& more) {
    if (ids.empty()) return {};
    const auto i = IndexOf(ids.back());
    if (!i) return {};
    std::string line = feats + ": " + kFeats[*i].goal;
    if (ids.size() > 1) line += " (+" + std::to_string(ids.size() - 1) + " " + more + ")";
    return line;
}

namespace {
void Up(std::uint16_t& v) {
    if (v != std::numeric_limits<std::uint16_t>::max()) ++v;
}
std::uint32_t More(std::uint16_t now, std::uint16_t was) { return now > was ? std::uint32_t{now} - was : 0u; }

// What 'row' got between two tallies of a run (a lower value: another owner's, counted from there on).
std::uint32_t Gain(const Row& row, const Tally& was, const Tally& now) {
    switch (row.counts) {
    case Counts::elites: return More(now.elites, was.elites);
    case Counts::boss_waves: return More(now.boss_waves, was.boss_waves);
    case Counts::kinds: {
        std::uint32_t n = 0;
        for (std::size_t i = 0; i < now.kind.size(); ++i) {
            if (((row.kinds >> i) & 1u) != 0) n += More(now.kind[i], was.kind[i]);
        }
        return n;
    }
    default: return 0;
    }
}

void Add(std::uint32_t& count, std::uint32_t n) {
    count += std::min(n, std::numeric_limits<std::uint32_t>::max() - count);
}
}  // namespace

void Tally::Kill(std::uint8_t kind_index, bool elite) {
    if (kind_index < CoopRogueWaves::kKinds.size()) {   // (a boss's index is past them: its wave counts, BossWave)
        if (kind_index < kind.size()) Up(kind[kind_index]);
        if (CoopRogueWaves::kKinds[kind_index].tier == CoopRogueWaves::Tier::champion) Up(champions);
    }
    if (elite) Up(elites);
}

void Tally::BossWave() { Up(boss_waves); }

std::vector<std::uint8_t> PackTally(const Tally& t) {
    std::vector<std::uint8_t> b;
    b.reserve(kTallyBody);
    const auto u16 = [&b](std::uint16_t v) {
        b.push_back(static_cast<std::uint8_t>(v & 0xffu));
        b.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    u16(static_cast<std::uint16_t>(t.run_id & 0xffffu));
    u16(static_cast<std::uint16_t>(t.run_id >> 16));
    u16(t.elites);
    u16(t.champions);
    u16(t.boss_waves);
    for (const std::uint16_t v : t.kind) u16(v);
    b.resize(kTallyBody, 0);
    return b;
}

std::optional<Tally> UnpackTally(std::span<const std::uint8_t> body) {
    if (body.size() < kTallyBody) return std::nullopt;
    const auto u16 = [body](std::size_t at) {
        return static_cast<std::uint16_t>(body[at] | (std::uint32_t{body[at + 1]} << 8));
    };
    Tally t;
    t.run_id = u16(0) | (std::uint32_t{u16(2)} << 16);
    if (t.run_id == 0) return std::nullopt;
    t.elites = u16(4);
    t.champions = u16(6);
    t.boss_waves = u16(8);
    for (std::size_t i = 0; i < t.kind.size(); ++i) t.kind[i] = u16(10 + 2 * i);
    return t;
}

std::uint32_t Shown(const Row& row, const Have& have) {
    return have.Done() ? row.need : std::min(Reached(row, have.count), row.need);
}

std::optional<Line> ParseFeat(std::string_view line) {
    const auto w = Words(Bare(line));
    if (w.size() != 4 || w[0] != kTag) return std::nullopt;
    Line out;
    if (!Num(w[1], out.id) || out.id == 0 || !Num(w[2], out.have.count)) return std::nullopt;
    if (w[3] != "-") {
        if (!IsDate(w[3])) return std::nullopt;
        out.have.date = std::string(w[3]);
    }
    return out;
}

std::string FormatFeat(const Line& line) {
    return std::string(kTag) + " " + std::to_string(line.id) + " " + std::to_string(line.have.count) + " " +
           (line.have.Done() ? line.have.date : std::string("-"));
}

Book ReadFeats(std::string_view file_text) {
    Book out;
    for (std::size_t at = 0; at < file_text.size();) {
        const auto line = ParseFeat(NextLine(file_text, at));
        if (!line) continue;
        if (const auto i = IndexOf(line->id)) out[*i] = Further(kFeats[*i], out[*i], line->have);
    }
    return out;
}

std::string PutFeats(std::string_view file_text, const Book& book) {
    std::string out;
    std::array<bool, kFeats.size()> put{};
    std::string_view line_end = "\n";
    for (std::size_t at = 0; at < file_text.size();) {
        const std::string_view raw = NextLine(file_text, at);
        const std::string_view bare = Bare(raw);
        if (raw.size() > bare.size()) line_end = raw.substr(bare.size());
        const auto line = ParseFeat(raw);
        const auto i = line ? IndexOf(line->id) : std::nullopt;
        if (!i || !book[*i].Touched()) {
            out += raw;
            continue;
        }
        if (put[*i]) continue;
        put[*i] = true;
        out += FormatFeat({line->id, book[*i]});
        out += raw.substr(bare.size());
    }
    for (std::size_t i = 0; i < kFeats.size(); ++i) {
        if (put[i] || !book[i].Touched()) continue;
        if (!out.empty() && out.back() != '\n') out += line_end;
        out += FormatFeat({kFeats[i].id, book[i]});
        out += line_end;
    }
    return out;
}

Book Merged(const Book& a, const Book& b) {
    Book out;
    for (std::size_t i = 0; i < kFeats.size(); ++i) out[i] = Further(kFeats[i], a[i], b[i]);
    return out;
}

PickFacts FactsOf(const CoopRogueLevel::Picks& picks) {
    PickFacts out;
    for (const auto& [id, level] : picks.rows) {
        const CoopRogueLevel::Row* row = CoopRogueLevel::Find(id);
        if (row == nullptr || row->kit != 0) continue;   // (a kit's bonus grows by itself: no pick)
        if (row->kind == CoopRogueLevel::Kind::combo) out.combo = true;
        // (a grant is a gift of the game's own, some with one level only: having it is no climb)
        const bool climbs = !row->filler && row->kind != CoopRogueLevel::Kind::grant && row->max_level > 1;
        if (climbs && level >= row->max_level) out.top = true;
    }
    return out;
}

std::vector<std::uint8_t> Engine::Step(const RunFacts& f, const std::string& today) {
    if (run_.id != f.run_id) {
        run_ = Run{};
        run_.id = f.run_id;
    }
    if (f.waves) {
        if (!f.in_arena) {
            run_.in = false;
            return {};
        }
        if (!run_.in) {
            // (in from wave 1 on: a whole run, every kill of it ours too; later, or back again: from here on)
            run_.whole = !run_.was_in && f.wave <= 1;
            run_.kills = run_.whole ? 0 : f.kills;
            run_.tally = run_.whole ? std::optional<Tally>(Tally{}) : f.tally;
            run_.in = run_.was_in = true;
        }
    } else if (!run_.in) {
        return {};
    }
    // (the run over: a guest's last kills come with the owner's last value)
    run_.fell = run_.fell || f.fell;
    const std::uint32_t kills = f.kills > run_.kills ? f.kills - run_.kills : 0;
    run_.kills = f.kills;   // (lower: another owner took the run over; counted from its number on)
    const Tally tally = f.tally.value_or(Tally{});
    const Tally was = run_.tally.value_or(tally);
    if (f.tally) run_.tally = f.tally;

    std::vector<std::uint8_t> done;
    for (std::size_t i = 0; i < kFeats.size(); ++i) {
        const Row& row = kFeats[i];
        Have& have = book_[i];
        if (have.Done()) continue;
        switch (row.counts) {
        case Counts::best_wave:
            if (run_.whole) have.count = std::max(have.count, f.wave);
            break;
        case Counts::wave_no_fall:
            if (run_.whole && !run_.fell) have.count = std::max(have.count, f.wave);
            break;
        case Counts::kills:
            Add(have.count, kills);
            break;
        case Counts::kinds:
        case Counts::elites:
        case Counts::boss_waves:
            if (f.tally) Add(have.count, Gain(row, was, tally));
            break;
        case Counts::arenas:
            if (run_.whole && f.wave >= kArenaWave && f.arena < 32) have.count |= std::uint32_t{1} << f.arena;
            break;
        case Counts::level:
            if (run_.whole) have.count = std::max(have.count, f.level);
            break;
        case Counts::top_pick:
            if (f.picks.top) have.count = 1;
            break;
        case Counts::combo:
            if (f.picks.combo) have.count = 1;
            break;
        }
        if (Reached(row, have.count) >= row.need) {
            have.date = today;
            done.push_back(row.id);
        }
    }
    return done;
}

}  // namespace CoopRogueFeats
