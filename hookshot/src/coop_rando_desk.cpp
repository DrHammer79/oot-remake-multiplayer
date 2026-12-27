// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rando_desk.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define COOP_RANDO_DESK_EXPORT __declspec(dllexport)
#else
#include <cerrno>
#include <csignal>
#include <sys/types.h>
#include <unistd.h>
#define COOP_RANDO_DESK_EXPORT __attribute__((visibility("default")))
#endif

#include "coop_mods.h"
#include "coop_profile_mods.h"
#include "coop_rando_tool.h"

namespace fs = std::filesystem;

namespace CoopRandoDesk {
namespace {

using CoopMods::FromUtf8;
using CoopMods::ToUtf8;

std::optional<std::string> Slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string Trim(std::string_view s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string_view::npos ? std::string() : std::string(s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1));
}

std::string Flat(std::string s) {   // one line of the answer
    for (char& c : s) {
        if (c == '\r' || c == '\n') c = ' ';
    }
    return s;
}

template <class Fn>
void Lines(std::string_view text, Fn&& fn) {
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.remove_prefix(3);
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        if (const std::size_t eq = line.find('='); eq != std::string_view::npos && line[0] != '#') {
            fn(Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
        }
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + 1);
    }
}

// Whole or not at all: the launcher reads it while it changes.
void WriteAnswer(const fs::path& file, const Answer& a) {
    if (file.empty()) return;
    fs::path fresh = file;
    fresh += ".new";
    {
        std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
        out << AnswerText(a);
        if (!out.flush()) return;
    }
    for (int i = 0; i < 20; ++i) {   // (the launcher has it open for a moment)
        std::error_code ec;
        fs::rename(fresh, file, ec);
        if (!ec) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

struct Places {
    fs::path profile, mods, control;
    explicit Places(const Request& r) : profile(r.home / "profile"), mods(profile / "mods"), control(mods / CoopRando::kFolder) {}
};

std::string Effective(const Answer& a) {
    const std::string s = CoopRando::SettingsString(a.settings);
    return !s.empty() ? s : a.preset.empty() ? "default" : a.preset;
}

// The small files a make changes, put back when no seed came of it.
class Before {
public:
    explicit Before(const Places& p) {
        for (const fs::path& f : {p.mods / CoopMods::kSettingsFile, p.control / CoopRando::kMergeSeedFile,
                                  p.control / CoopRando::kHostOffFile, p.control / CoopRando::kHostOnFile,
                                  CoopProfileMods::SwitchFile(p.profile)}) {
            files_.emplace_back(f, Slurp(f));
        }
    }
    bool PutBack() const {
        bool ok = true;
        for (const auto& [file, text] : files_) {
            std::error_code ec;
            if (Slurp(file) == text) continue;
            if (!text) {
                fs::remove(file, ec);
                ok = ok && !ec;
                continue;
            }
            fs::path fresh = file;
            fresh += ".desk-new";
            {
                std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
                out << *text;
                if (!out.flush()) {   // (a full drive: nothing half written stays)
                    ok = false;
                    out.close();
                    fs::remove(fresh, ec);
                    continue;
                }
            }
            fs::rename(fresh, file, ec);
            ok = ok && !ec;
        }
        return ok;
    }

private:
    std::vector<std::pair<fs::path, std::optional<std::string>>> files_;
};

}  // namespace

Request ParseRequest(std::string_view text) {
    Request r;
    Lines(text, [&](const std::string& key, const std::string& value) {
        if (key == "action") r.action = value;
        else if (key == "home") r.home = FromUtf8(value);
        else if (key == "kit") r.kit = FromUtf8(value);
        else if (key == "answer") r.answer = FromUtf8(value);
        else if (key == "stop") r.stop = FromUtf8(value);
        else if (key == "seed") r.seed = value;
        else if (key == "preset") r.preset = value;
        else if (key == "settings") r.settings = value;
        else if (key == "parent" && !value.empty() && value.size() < 10 &&
                 value.find_first_not_of("0123456789") == std::string::npos) r.parent = std::stoul(value);
    });
    return r;
}

std::string AnswerText(const Answer& a) {
    std::string s;
    const auto line = [&](const char* key, const std::string& value) { s += std::string(key) + " = " + Flat(value) + "\n"; };
    line("state", a.state);
    line("kind", CoopRando::KindWord(a.now.kind));
    line("now_seed", a.now.seed);
    line("now_preset", a.now.preset);
    line("step", std::to_string(a.now.step));
    line("seconds", std::to_string(a.now.seconds));
    line("reason", a.now.reason);
    line("text", a.text);
    line("on", a.on ? "1" : "0");
    line("seed", a.seed);
    line("preset", a.preset);
    line("settings", a.settings);
    line("folder", a.folder);
    line("built", a.built ? "1" : "0");
    line("playing", a.playing ? "1" : "0");
    line("made_seed", a.made_seed);
    line("made_settings", a.made_settings);
    line("spoiler", a.spoiler);
    line("release", a.release);
    line("ootrr", a.ootrr);
    line("game", a.game);
    line("blocked", a.blocked);
    for (const auto& [value, name] : a.choices) line("choice", value + "\t" + name);
    return s;
}

std::string NewerRelease(const fs::path& kit, const fs::path& home, const std::string& have) {
    std::string pin;
    Lines(Slurp(kit / "hookshot" / "OOTRR.txt").value_or(""), [&](const std::string& key, const std::string& value) {
        if (key == "release") pin = value;
    });
    if (pin.empty() || pin == have) return {};
    const std::string said = Slurp(home / "tools" / CoopRando::kOotrrStatusFile).value_or("");
    return said.rfind("failed " + pin, 0) == 0 ? std::string() : pin;
}

Answer Read(const Request& r) {
    const Places p(r);
    Answer a;
    a.state = "read";
    // The rows as the Mods tab shows them: the control mod's manifest, or the one the game would write at its start.
    const std::vector<CoopMods::Mod> mods = CoopMods::Scan(p.mods);
    std::vector<std::string> problems;
    const CoopMods::State state = CoopMods::Load(p.mods, &problems);
    CoopMods::Mod control;
    std::string problem;
    if (auto m = CoopMods::ParseManifest(CoopRando::OfferedManifest(p.control), CoopRando::kFolder, &problem)) {
        control.manifest = std::move(*m);
    }
    std::string ootrr_setting, game_setting;
    for (const CoopMods::Setting& s : control.manifest.settings) {
        const std::string value = CoopMods::ValueOf(control, s, state);
        if (s.key == "on") a.on = value == "1";
        if (s.key == "seed") a.seed = value;
        if (s.key == "settings") a.settings = value;
        if (s.key == "ootrr") ootrr_setting = value;
        if (s.key == "game_folder") game_setting = value;
        if (s.key == "preset") {
            a.preset = value;
            a.choices = s.choices;
        }
    }
    if (!a.seed.empty()) {
        a.folder = CoopRando::FolderFor(a.seed, Effective(a));
        for (const CoopRando::Built& b : CoopRando::Scan(p.mods)) {
            if (!CoopMods::NameSame(b.name, a.folder) || b.seed != CoopRando::SeedWord(a.seed) || b.preset.empty()) continue;
            a.built = true;
            a.made_seed = b.seed;
            const fs::path dir = p.mods / FromUtf8(b.name);
            a.made_settings = Trim(Slurp(dir / CoopRando::kSettingsFile).value_or(""));
            std::error_code ec;
            if (fs::is_regular_file(dir / CoopRando::kSpoilerFile, ec)) a.spoiler = ToUtf8(dir / CoopRando::kSpoilerFile);
        }
    }
    // On for the next start: profile.json, or a switch that waits for it (coop-switch.txt).
    const CoopProfileMods::List list = CoopProfileMods::Read(p.profile);
    const std::string path = "mods/" + a.folder;
    if (a.built) {
        for (const CoopProfileMods::Entry& e : list.entries) {
            if (CoopMods::NameSame(e.path, path)) a.playing = e.on;
        }
        for (const CoopProfileMods::Switch& s : CoopProfileMods::ReadSwitches(p.profile)) {
            if (CoopMods::NameSame(s.path, path)) a.playing = s.on;
        }
    }
    CoopRando::StateIn in;
    in.on = a.on;
    in.built = a.built;
    in.seed = a.seed;
    in.preset = Effective(a);
    const std::vector<CoopRando::Built> built = CoopRando::Scan(p.mods);
    for (const CoopProfileMods::Entry& e : list.entries) {   // (a seed folder put in by hand, on: it plays)
        const std::string name = e.path.rfind("mods/", 0) == 0 ? e.path.substr(5) : std::string();
        const bool ours = std::any_of(built.begin(), built.end(), [&](const CoopRando::Built& b) {
            return CoopMods::NameSame(b.name, name) && !b.preset.empty();
        });
        std::error_code hec;
        if (e.on && CoopRando::AnySeed(name, e.id) && !ours && fs::is_directory(p.mods / FromUtf8(name), hec)) in.hand = name;
    }
    a.now = CoopRando::StateFrom(in);
    // Why no seed can be made now, first cause first.
    const auto ootrr = CoopRando::FindOotrr(ootrr_setting, r.home, p.mods, r.home);
    if (ootrr) {
        a.release = CoopRandoTool::ReleaseOf(*ootrr);
        a.ootrr = ToUtf8(*ootrr);
    }
    const auto game = CoopRando::FindGame(game_setting, r.home, CoopProfileMods::GameFile(p.profile));
    if (game) a.game = ToUtf8(*game);
    std::error_code ec;
    if (!fs::is_regular_file(p.profile / CoopProfileMods::kFile, ec)) {
        a.blocked = "The game has not been set up on this PC yet. Press Play once, then make a seed here.";
    } else if (!list.ok) {
        a.blocked = "The game's mods list (profile.json) cannot be read. Press Play once: the start repairs it or says why.";
    } else if (!ootrr) {
        a.blocked = CoopRando::NoOotrrLine(ootrr_setting, r.home, r.home);
    } else if (!game) {
        a.blocked = CoopRando::NoGameLine(game_setting, r.home);
    } else if (const std::string pin = fs::equivalent(ootrr->parent_path(), r.home / "tools" / "ootrr", ec)   // (not the player's own)
                                          ? NewerRelease(r.kit, r.home, a.release)
                                          : std::string();
               !pin.empty()) {
        a.blocked = "This kit brings a newer randomizer (OOTRR " + pin + "). Press Play once so the kit puts it in, then make "
                    "your seed: one made now would be another world.";
    }
    return a;
}

int Run(const Request& r, const Hooks& hooks) {
    Answer a = Read(r);
    if (r.action != "make" && r.action != "on" && r.action != "off") {
        WriteAnswer(r.answer, a);
        return 0;
    }
    const bool make = r.action == "make";
    const Places p(r);
    const Before before(p);
    std::atomic<bool> own_stop{false};
    std::atomic<bool>& stop = hooks.stop != nullptr ? *hooks.stop : own_stop;
    const auto finish = [&](const char* state, std::string text) {
        Answer end = Read(r);
        end.state = state;
        end.text = std::move(text);
        if (end.state == "failed") {
            end.now.kind = CoopRando::State::Kind::failed;
            end.now.reason = end.text;
        }
        WriteAnswer(r.answer, end);
        return end.state == "done" ? 0 : 1;
    };
    if (r.action == "on" && !a.built) return finish("failed", "That seed is not there any more: make it again.");
    if (make) {
        if (!a.blocked.empty()) return finish("failed", a.blocked);
        if (!r.settings.empty() && CoopRando::SettingsString(r.settings).empty()) {
            return finish("failed", "That is not a settings string of OOTRR's: it starts with OOTRR1- and has letters, digits "
                                    "and - only. Copy it again, or empty the box to use a preset.");
        }
        std::error_code ec;
        const fs::space_info space = fs::space(p.mods.parent_path(), ec);
        if (!ec && space.available < 500ull * 1024 * 1024) {
            return finish("failed", "There is too little free space for a seed (it needs about 500 MB where Squadala's files "
                                    "are). Free some space, then try again.");
        }
    }
    std::mutex log_mutex;
    fs::create_directories(p.control);
    std::ofstream log_file(p.control / "last-launcher.txt", std::ios::binary | std::ios::trunc);
    const auto log = [&](const std::string& l) {
        const std::lock_guard lock(log_mutex);
        log_file << l << "\n";
        log_file.flush();
    };
    a.state = "working";
    a.text = "";
    WriteAnswer(r.answer, a);
    bool ready = false;
    std::string why, said;
    {
        if (!CoopRando::WriteOfferedManifest(p.control)) return finish("failed", "The randomizer's folder cannot be written.");
        // No game runs, so nothing is "on now" (an empty start list), and a code mod's crash mark is the next game's to read.
        CoopMods::Loader::Profile v4{p.profile, nullptr, [] { return CoopProfileMods::List{true, true, {}, {}}; }};
        CoopMods::Loader loader(p.mods, CoopMods::Loader::Hooks{log, 0, [](unsigned long) { return true; }, nullptr},
                                std::move(v4));
        loader.Start();
        CoopRando::Rando::Hooks rh = hooks.rando;
        rh.log = log;
        rh.game_dir = r.home;
        rh.squadala_home = r.home;
        rh.game_file = CoopProfileMods::GameFile(p.profile);
        rh.check_at_start = !make;   // (a make starts nothing but its own seed)
        const bool set = make || loader.Set(CoopRando::kFolder, "on", r.action == "on" ? "1" : "0", &why);
        if (set) {
            CoopRando::Rando rando(loader, std::move(rh));
            rando.Start();
            bool going = true;
            if (make) going = rando.Make({r.preset, r.settings, r.seed}, &why);
            while (going && rando.Building()) {
                std::error_code ec;
                if (!stop && ((!r.stop.empty() && fs::exists(r.stop, ec)) ||
                              (r.parent != 0 && hooks.runs && !hooks.runs(r.parent))) &&
                    make) {
                    stop = rando.Cancel();   // (too late: its seed is there and counts)
                }
                a.now = rando.State();
                a.text = rando.Status();
                if (const std::string text = AnswerText(a); text != said) WriteAnswer(r.answer, a), said = text;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            rando.Wait();
            loader.Refresh();
            const CoopRando::State end = rando.State();
            const Answer now = Read(r);
            if (r.action == "off") {
                ready = CoopRando::SeedRowsOff(loader, {}, &why);
            } else if (going && !stop && end.kind == CoopRando::State::Kind::ready && now.built) {
                // Every other seed folder off, one put in by hand too: two seeds in one game do not work (AdoptSeed's rule).
                ready = CoopRando::SeedRowsOff(loader, now.folder, &why) && loader.AskOn(now.folder, true, &why);
            } else if (why.empty()) {
                why = end.reason.empty() ? rando.Status() : end.reason;
            }
        }
    }
    if (!ready) {
        const bool back = before.PutBack();
        if (stop) return finish("stopped", "Stopped. Nothing was changed.");
        std::error_code ec;
        const fs::space_info space = fs::space(p.mods, ec);
        if (!ec && space.available < 100ull * 1024 * 1024) why = "The drive is full. Free some space, then try again. (" + why + ")";
        // (no chat here: the file's whole place instead)
        if (const std::size_t at = why.find(" in the game's mods folder, "); at != std::string::npos) {
            why = why.substr(0, at) + " in " + ToUtf8(p.control);
        }
        log("not made: " + why + (back ? "" : " (and a settings file could not be put back)"));
        return finish("failed", why.empty() ? "The seed could not be made." : why);
    }
    // The switches into profile.json now (the game's own boot step), so the next start plays the seed with no extra restart.
    // What it may not make stays in coop-switch.txt for that start.
    const std::unique_ptr<CoopStartMerge::Io> io = hooks.io ? hooks.io() : CoopStartMerge::RealIo();
    for (const std::string& l : CoopStartMerge::BootSwitches(p.profile, false, *io)) log(l);
    return finish("done", "");
}

}  // namespace CoopRandoDesk

namespace {

std::atomic<bool> g_stop{false};

unsigned long OwnPid() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}

bool Runs(unsigned long pid) {
#ifdef _WIN32
    HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (p == nullptr) return false;
    const bool runs = WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
    CloseHandle(p);
    return runs;
#else
    return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
}

}  // namespace

// Called by "Squadala.exe --seed-work", never by the game. 0: done; 1: not (the answer file says why); 2: no request.
extern "C" COOP_RANDO_DESK_EXPORT int hos_coop_rando_desk(const char* request_utf8) {
    try {
        if (request_utf8 == nullptr) return 2;
        const auto text = CoopRandoDesk::Slurp(CoopMods::FromUtf8(request_utf8));
        if (!text) return 2;
        const CoopRandoDesk::Request r = CoopRandoDesk::ParseRequest(*text);
        if (r.home.empty() || r.answer.empty()) return 2;
        CoopRandoDesk::Hooks h;
        h.stop = &g_stop;
        h.runs = Runs;
        h.rando.run = [](const fs::path& program, const std::vector<std::string>& args, const fs::path& log) {
            return CoopRando::RunProgram(program, args, log, CoopRando::kRunLimit, &g_stop);
        };
        h.rando.probe_run = [](const fs::path& program, const std::vector<std::string>& args, const fs::path& log) {
            return CoopRando::RunProgram(program, args, log, CoopRando::kProbeLimit, &g_stop);
        };
        h.rando.entropy = [] {
            return static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) * 31 + OwnPid();
        };
        return CoopRandoDesk::Run(r, h);
    } catch (...) {   // (never through the C call; the launcher says the seed was not made)
        return 1;
    }
}
