// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the feats' side in the module (coop_rogue_feats_game.h).
#include "coop_rogue_feats_game.h"

#include <array>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <system_error>
#include <utility>

#include "common/logging.h"
#include "coop_file_write.h"
#include "coop_hook.h"
#include "coop_mod_data.h"
#include "coop_rogue_effects_game.h"
#include "coop_rogue_feats.h"
#include "coop_rogue_level.h"

namespace CoopRogueFeatsGame {
namespace {

namespace fs = std::filesystem;
namespace ft = CoopRogueFeats;

constexpr std::uint64_t kLookMs = 250;      // a look at the run
constexpr std::uint64_t kPathMs = 2000;     // the menu asks for a path again (none known yet)
constexpr std::uint64_t kAgainMs = 5000;    // a write that failed is tried again; and a feat's progress line in the log

struct State {
    ft::Engine engine = {};
    fs::path file = {};              // the file read into the engine ("" none yet)
    ft::Book written = {};           // what the file holds of ours
    bool due = false;                // a write is owed
    std::uint64_t write_at = 0;      // not before this (a write failed)
    std::uint64_t path_at = 0;
    std::uint64_t look_at = 0;
    bool looked = false;
    std::optional<std::uint32_t> run = {};
    bool waves = false;              // at the last look
    ft::Book logged = {};
    std::array<std::uint64_t, ft::kFeats.size()> logged_at = {};
    ft::Tally tally = {};            // our run's: counted here (its owner), or as heard from the owner
    std::uint16_t boss_wave = 0;     // the boss wave whose bosses are counted
    unsigned bosses = 0;             // ... those that fell
};
State g;

// The feats of the last run that did one, for the result card (its own lock: the card is another thread's).
std::mutex g_card_mutex;
std::uint32_t g_card_run = 0;
std::vector<std::uint8_t> g_card;

void Tell() { ft::SetDone(ft::DoneBits(g.engine.book())); }

void Log(const std::string& line) { LOG_INFO(Core, "coop: rogue: {}", line); }

std::string Today() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[16] = {};
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

// The file at 'path' joined into the engine, once per path.
void Load(const fs::path& path) {
    if (path.empty() || path == g.file) return;
    const auto text = ReadWhole(path);
    if (!text) return;   // (there, not readable now: asked again at the next look)
    g.file = path;
    const ft::Book file = ft::ReadFeats(*text);
    g.written = file;
    g.engine.Join(file);
    g.logged = g.engine.book();
    Tell();
    std::size_t ours = 0, others = 0;
    for (std::size_t at = 0; at < text->size();) {
        const std::size_t end = text->find('\n', at);
        const std::string_view line = std::string_view(*text).substr(at, end == std::string::npos ? end : end - at);
        at = end == std::string::npos ? text->size() : end + 1;
        if (line.empty() || line == "\r") continue;
        const auto feat = ft::ParseFeat(line);
        ++(feat && ft::IndexOf(feat->id) ? ours : others);
    }
    Log("feats file: " + std::to_string(ours) + " lines read, " + std::to_string(others) + " kept as they are");
}

// What we have, into the file (its other lines as they are now: the result writes its record there too).
void Write(std::uint64_t now) {
    if (g.file.empty() || now < g.write_at) return;
    const auto text = ReadWhole(g.file);
    CoopFileWrite::Failure why;
    if (text) {
        g.engine.Join(ft::ReadFeats(*text));   // (another game of this PC may have written its own meanwhile)
        Tell();
        const std::string next = ft::PutFeats(*text, g.engine.book());
        if (next == *text || CoopFileWrite::WriteWhole(g.file, next, &why)) {
            g.written = g.engine.book();
            g.due = false;
            return;
        }
    }
    g.write_at = now + kAgainMs;
    Log("feats NOT written: " + (text ? why.Text() : std::string("the records file cannot be read")) + ": tried again");
}

void LogProgress(std::uint64_t now, bool all) {
    const ft::Book& book = g.engine.book();
    for (std::size_t i = 0; i < book.size(); ++i) {
        if (book[i] == g.logged[i]) continue;
        if (!all && g.logged_at[i] != 0 && now - g.logged_at[i] < kAgainMs) continue;
        g.logged[i] = book[i];
        g.logged_at[i] = now;
        Log("feat " + std::to_string(ft::kFeats[i].id) + " " + std::to_string(ft::Shown(ft::kFeats[i], book[i])) + "/" +
            std::to_string(ft::kFeats[i].need));
    }
}

void RunEnds(std::uint64_t now) {
    LogProgress(now, true);
    if (g.engine.book() != g.written) g.due = true;
}

// Our own count of run 'run_id' (another run: from nothing).
ft::Tally& Mine(std::uint32_t run_id) {
    if (g.tally.run_id != run_id) {
        g.tally = ft::Tally{};
        g.tally.run_id = run_id;
        g.boss_wave = 0;
        g.bosses = 0;
    }
    return g.tally;
}

ft::PickFacts MyPicks() {
    const auto value = CoopModData::Get(0, CoopModData::kCoopModId, CoopRogueLevel::kModKey);   // (0: ours, solo too)
    const auto picks = value ? CoopRogueLevel::UnpackPicks(*value) : std::nullopt;
    return picks ? ft::FactsOf(*picks) : ft::PickFacts{};
}

}  // namespace

std::optional<std::string> ReadWhole(const fs::path& file) {
    std::error_code ec;
    const auto st = fs::status(file, ec);
    if (st.type() == fs::file_type::not_found) return std::string();
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) return std::nullopt;
    return text;
}

void CountKill(std::uint32_t run_id, std::uint8_t kind, bool elite) { Mine(run_id).Kill(kind, elite); }

void CountBoss(std::uint32_t run_id, std::uint16_t wave, unsigned of) {
    ft::Tally& t = Mine(run_id);
    if (g.boss_wave != wave) {
        g.boss_wave = wave;
        g.bosses = 0;
    }
    if (++g.bosses == of) t.BossWave();   // (once a wave)
}

CoopRogueFeatures::Bytes PackTally(const CoopRogueFeatures::Now& now) {
    using RS = CoopRogue::RunState;
    if (now.run.state != RS::waves && now.run.state != RS::over && now.run.state != RS::result) return {};
    return ft::PackTally(Mine(now.run.run_id));
}

void OnTally(const CoopRogueFeatures::Now& now, std::uint8_t, std::span<const std::uint8_t> body) {
    const auto t = ft::UnpackTally(body);
    if (!t || t->run_id != now.run.run_id) return;   // (cleared, or not this run's: what we heard stands)
    Mine(t->run_id) = *t;
    g.boss_wave = 0;   // (taken over in a boss wave: its bosses are counted from there on)
}

void Step(const std::optional<CoopRogueModule::RunView>& run, std::uint64_t now, const PathOf& path) {
    using RS = CoopRogue::RunState;
    const bool on = run && !run->left && run->info.state != RS::idle && run->info.state != RS::leaving;
    const bool waves = on && run->info.state == RS::waves;
    const bool turned = waves != g.waves || (on ? g.run != run->info.run_id : g.run.has_value());
    if (!turned && g.looked && now - g.look_at < kLookMs) return;
    g.looked = true;
    g.look_at = now;
    if (!on) {
        if (g.run) RunEnds(now);
        g.run.reset();
        g.waves = false;
        g.engine.Idle();
    } else {
        if (g.run != run->info.run_id) {
            if (g.run) RunEnds(now);
            g.run = run->info.run_id;
            g.waves = false;
        }
        if (g.file.empty() || turned) Load(path());
        ft::RunFacts f;
        f.run_id = run->info.run_id;
        f.waves = waves;
        f.in_arena = run->in_arena;
        f.arena = run->info.arena;
        f.wave = run->info.wave;
        f.level = run->info.party_level;
        f.kills = run->info.kills;
        f.fell = CoopRogueEffectsGame::LinkFell(f.run_id);
        if (waves) f.picks = MyPicks();
        if (g.tally.run_id == f.run_id && f.run_id != 0) f.tally = g.tally;
        for (const std::uint8_t id : g.engine.Step(f, Today())) {
            const auto i = ft::IndexOf(id);
            if (!i) continue;
            const std::string gives(ft::GivesText(ft::kFeats[*i]));
            Log("feat done " + std::to_string(id) + " -> opens " + (gives.empty() ? "mark" : gives));
            CoopHook::LocalNotice(std::string("Feat done: ") + ft::kFeats[*i].goal + "." +
                                  (gives.empty() ? "" : " " + gives));
            g.due = true;   // (at once: a crash later in the run never takes it back)
            std::lock_guard lock(g_card_mutex);
            if (g_card_run != f.run_id) g_card.clear();
            g_card_run = f.run_id;
            g_card.push_back(id);
        }
        Tell();
        LogProgress(now, false);
        if (g.waves && !waves) RunEnds(now);
        g.waves = waves;
    }
    if (g.due) Write(now);
}

std::vector<Shown> Rows(std::uint64_t now, const PathOf& path) {
    if (g.file.empty() && (g.path_at == 0 || now - g.path_at >= kPathMs)) {
        g.path_at = now;
        Load(path());
    }
    if (g.due) Write(now);   // (a run's end that could not be written: no frame of a run comes back to it)
    std::vector<Shown> out;
    out.reserve(ft::kFeats.size());
    const ft::Book& book = g.engine.book();
    for (std::size_t i = 0; i < book.size(); ++i) {
        out.push_back({ft::kFeats[i].id, ft::Shown(ft::kFeats[i], book[i]), book[i].Done()});
    }
    return out;
}

std::vector<std::uint8_t> DoneIn(std::uint32_t run_id) {
    std::lock_guard lock(g_card_mutex);
    return g_card_run == run_id ? g_card : std::vector<std::uint8_t>{};
}

void Reset() {
    g = State{};
    Tell();
    std::lock_guard lock(g_card_mutex);
    g_card_run = 0;
    g_card.clear();
}

}  // namespace CoopRogueFeatsGame
