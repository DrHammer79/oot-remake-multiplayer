// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer's desk (hookshot/src/coop_rando_desk.h): the launcher makes a seed while no game runs, with the module's
// own Loader and Rando on Squadala's profile. OOTRR is a fake here; tools/rando has the real one.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../test_temp.h"
#include "coop_profile_mods.h"
#include "coop_rando_desk.h"

using namespace CoopRandoDesk;
namespace fs = std::filesystem;

namespace {

void Put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
std::string Get(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

const char* kOn = "randomizer-OLD1";

struct Desk {
    fs::path root, home, profile, mods, control;
    Request r;
    Hooks h;
    std::atomic<bool> stop{false};
    int generates = 0, builds = 0;
    int build_code = 0;
    std::string stop_at;   // the command during which the player stops

    explicit Desk(const char* name)
        : root(ModTestDir(name)), home(root / fs::path(u8"Squad ala \u00e9\u7a2e")), profile(home / "profile"), mods(profile / "mods"),
          control(mods / CoopRando::kFolder) {
        Put(home / "tools" / "ootrr" / CoopRando::OotrrName(), "exe");
        Put(home / "tools" / "ootrr" / "coop-ootrr.txt", "v0.9.1 abc\n");
        Put(root / "kit" / "hookshot" / "OOTRR.txt", "# pin\nrelease=v0.9.1\n");
        Put(home / "game.nup", "x");
        List("");
        r.home = home;
        r.kit = root / "kit";
        r.answer = root / "answer.txt";
        r.stop = root / "stop";
        r.action = "make";
        h.stop = &stop;
        h.rando.probe_presets = false;
        h.rando.entropy = [] { return 12345u; };
        h.rando.run = [this](const fs::path&, const std::vector<std::string>& a, const fs::path& log) {
            if (a[0] == stop_at) {
                Put(r.stop, "");
                while (!h.rando.cancel->load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                return CoopRando::kStopped;
            }
            if (a[0] == "generate") {
                ++generates;
                Put(CoopMods::FromUtf8(a[3]), "{\"seed\": \"" + a[2] + "\", \"settings\": \"OOTRR1-AB" + a[2] + "\"}");
                for (std::size_t i = 4; i + 1 < a.size(); ++i)
                    if (a[i] == "--spoiler") Put(CoopMods::FromUtf8(a[i + 1]), "spoils");
                return 0;
            }
            ++builds;
            Put(log, "error: no\n");
            if (build_code != 0) return build_code;
            const fs::path to = CoopMods::FromUtf8(a[3]) / CoopMods::FromUtf8(a[4]);
            std::string word = CoopMods::ToUtf8(CoopMods::FromUtf8(a[1]).stem()).substr(11);
            word = word.substr(0, word.find('-'));
            Put(to / CoopRando::kSeedFile, word + "\n");
            Put(to / "romfs" / "Pack" / "a.bin", "seed");
            return 0;
        };
    }
    void List(const std::string& mods_text) {
        std::string game = CoopMods::ToUtf8(home / "game.nup");
        Put(profile / "profile.json", "{\n  \"v\": 1,\n  \"game\": \"" + game + "\",\n  \"mods_recorded\": true,\n  \"mods\": [" +
                                          mods_text + "]\n}\n");
    }
    // A seed the game made before, on.
    void Old() {
        Put(mods / kOn / CoopRando::kSeedFile, "OLD1\n");
        Put(mods / kOn / CoopRando::kPresetFile, "default\n");
        Put(mods / kOn / CoopRando::kSettingsFile, "OOTRR1-OLD\n");
        Put(mods / kOn / "romfs" / "a.bin", "x");
        Put(mods / CoopMods::kSettingsFile, "{\"settings\": {\"oot-remake-randomizer\": {\"on\": \"1\", \"seed\": \"OLD1\"}}}\n");
        Put(control / CoopRando::kMergeSeedFile, std::string(kOn) + "\n");
        List("{\"id\": \"local/randomizer-OLD1\", \"path\": \"mods/randomizer-OLD1\", \"on\": true}");
    }
    int Go() { return Run(r, h); }
    bool On(const std::string& folder) const {
        for (const auto& e : CoopProfileMods::Read(profile).entries)
            if (e.path == "mods/" + folder) return e.on;
        return false;
    }
};

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST_CASE("rando desk: the request and the answer are key = value lines") {
    const Request r = ParseRequest("\xEF\xBB\xBF" "action = make\r\nhome=C:/S q\r\nseed = AB = C\nparent = 12\nparent = x1\n# seed = no\n");
    CHECK(r.action == "make");
    CHECK(r.home == fs::path("C:/S q"));
    CHECK(r.seed == "AB = C");
    CHECK(r.parent == 12);
    Answer a;
    a.text = "one\ntwo";
    a.choices = {{"default", "Default"}};
    CHECK(Has(AnswerText(a), "text = one two\n"));
    CHECK(Has(AnswerText(a), "choice = default\tDefault\n"));
}

TEST_CASE("rando desk: looking writes nothing, and the randomizer is off by default") {
    Desk d("desk-read");
    d.r.action = "show";
    CHECK(d.Go() == 0);
    CHECK_FALSE(fs::exists(d.mods));
    const Answer a = Read(d.r);
    CHECK_FALSE(a.on);
    CHECK(a.blocked == "");
    CHECK(a.release == "v0.9.1");
    REQUIRE(a.choices.size() == std::size(CoopRando::kPresets));
    CHECK(a.choices[0].second == "Default");
    CHECK(a.choices[1].first == "races");
    CHECK(d.generates == 0);
}

TEST_CASE("rando desk: a seed is made as in the game and is on in the list for the next start") {
    Desk d("desk-make");
    d.r.seed = "KOKIRI";
    CHECK(d.Go() == 0);
    INFO(Get(d.r.answer));
    const Answer a = Read(d.r);
    CHECK(a.on);
    CHECK(a.seed == "KOKIRI");
    CHECK(a.folder == "randomizer-KOKIRI");
    CHECK(a.built);
    CHECK(a.playing);
    CHECK(a.made_settings == "OOTRR1-ABKOKIRI");
    CHECK(a.spoiler != "");
    CHECK(d.On("randomizer-KOKIRI"));
    CHECK_FALSE(fs::exists(CoopProfileMods::SwitchFile(d.profile)));
    CHECK(Has(Get(d.r.answer), "state = done\n"));
    CHECK_FALSE(fs::exists(d.control / "_seed-build"));
    // The same again: it is there, nothing is made.
    CHECK(d.Go() == 0);
    CHECK(d.generates == 1);
    // No word: a new one.
    d.r.seed = "";
    CHECK(d.Go() == 0);
    CHECK(Read(d.r).seed.size() == 8);
    CHECK_FALSE(d.On("randomizer-KOKIRI"));
}

TEST_CASE("rando desk: another seed goes off once the new one is made, one put in by hand too") {
    Desk d("desk-other");
    d.Old();
    Put(d.mods / "OOTRR-HAND" / "romfs" / "a.bin", "x");
    d.List("{\"id\": \"local/randomizer-OLD1\", \"path\": \"mods/randomizer-OLD1\", \"on\": true},"
           "{\"id\": \"local/OOTRR-HAND\", \"path\": \"mods/OOTRR-HAND\", \"on\": true}");
    d.r.seed = "NEW2";
    d.r.preset = "keysanity";
    CHECK(d.Go() == 0);
    INFO(Get(d.r.answer));
    CHECK(d.On("randomizer-NEW2-keysanity"));
    CHECK_FALSE(d.On(kOn));
    CHECK_FALSE(d.On("OOTRR-HAND"));
    CHECK(fs::exists(d.mods / kOn / CoopRando::kSeedFile));   // (kept)
}

TEST_CASE("rando desk: a failed or stopped make leaves the seed before it as it was") {
    for (const std::string how : {"fail", "generate", "build", "launcher closed"}) {
        CAPTURE(how);
        Desk d("desk-back");
        d.Old();
        const std::string store = Get(d.mods / CoopMods::kSettingsFile), list = Get(d.profile / "profile.json");
        d.r.seed = "NEW2";
        if (how == "fail") d.build_code = 3;
        else if (how == "launcher closed") {
            d.stop_at = "build";
            d.r.stop.clear();
            d.r.parent = 77;
            d.h.runs = [](unsigned long pid) { return pid != 77; };
            d.r.stop = d.root / "never" / "stop-is-not-read";
        } else d.stop_at = how;
        fs::create_directories(d.r.stop.parent_path());
        CHECK(d.Go() == 1);
        CHECK(Has(Get(d.r.answer), how == "fail" ? "state = failed\n" : "state = stopped\n"));
        CHECK(Get(d.mods / CoopMods::kSettingsFile) == store);
        CHECK(Get(d.profile / "profile.json") == list);
        CHECK(Get(d.control / CoopRando::kMergeSeedFile) == std::string(kOn) + "\n");
        CHECK_FALSE(fs::exists(CoopProfileMods::SwitchFile(d.profile)));
        CHECK_FALSE(fs::exists(d.mods / "randomizer-NEW2"));
        CHECK_FALSE(fs::exists(d.control / "_seed-build"));
        if (how != "fail") CHECK_FALSE(fs::exists(d.control / "randomizer-NEW2.ootrr"));
        const Answer a = Read(d.r);
        CHECK(a.seed == "OLD1");
        CHECK(a.playing);
    }
}

TEST_CASE("rando desk: off switches every seed off and keeps its folder") {
    Desk d("desk-off");
    d.r.seed = "A1";
    CHECK(d.Go() == 0);
    d.r.action = "off";
    CHECK(d.Go() == 0);
    const Answer a = Read(d.r);
    CHECK_FALSE(a.on);
    CHECK(a.built);
    CHECK_FALSE(a.playing);
    CHECK_FALSE(d.On("randomizer-A1"));
    CHECK(a.now.kind == CoopRando::State::Kind::off);
    d.r.action = "on";
    CHECK(d.Go() == 0);
    CHECK(d.On("randomizer-A1"));
    CHECK(Read(d.r).now.kind == CoopRando::State::Kind::ready);
    CHECK(d.generates == 1);
}

TEST_CASE("rando desk: a stored seed whose folder is gone is not made beside the one asked for") {
    Desk d("desk-gone");
    d.Old();
    fs::remove_all(d.mods / kOn);
    d.List("");
    d.r.seed = "NEW2";
    CHECK(d.Go() == 0);
    CHECK(d.generates == 1);
    CHECK(Read(d.r).seed == "NEW2");
    CHECK_FALSE(fs::exists(d.mods / kOn));
}

TEST_CASE("rando desk: what is missing is said and nothing is written") {
    const auto blocked = [](Desk& d) {
        CHECK(d.Go() == 1);
        CHECK(d.generates == 0);
        CHECK_FALSE(fs::exists(d.control));
        CHECK(Has(Get(d.r.answer), "state = failed\n"));
        return Read(d.r).blocked;
    };
    {
        Desk d("desk-first");
        fs::remove(d.profile / "profile.json");
        CHECK(Has(blocked(d), "Press Play once"));
    }
    {
        Desk d("desk-no-ootrr");
        fs::remove(d.home / "tools" / "ootrr" / CoopRando::OotrrName());
        Put(d.home / "tools" / "ootrr-setup.txt", "failed v0.9.1: an antivirus took it\n");
        CHECK(Has(blocked(d), "an antivirus took it"));
    }
    {
        Desk d("desk-no-game");
        fs::remove(d.home / "game.nup");
        CHECK(Has(blocked(d), ".nup"));
    }
    {
        Desk d("desk-newer");
        Put(d.root / "kit" / "hookshot" / "OOTRR.txt", "release=v0.9.2\n");
        CHECK(Has(blocked(d), "OOTRR v0.9.2"));
        // Its setup failed (offline): this PC plays with the one it has.
        Put(d.home / "tools" / "ootrr-setup.txt", "failed v0.9.2: offline\n");
        CHECK(Read(d.r).blocked == "");
    }
    {
        Desk d("desk-string");
        d.r.settings = "hello there";
        CHECK(d.Go() == 1);
        CHECK(Has(Get(d.r.answer), "not a settings string"));
        CHECK_FALSE(fs::exists(d.control));
    }
}

TEST_CASE("rando desk: a crash mark of a code mod is left for the next game to read") {
    Desk d("desk-mark");
    Put(d.mods / "coop-mods.starting", "pid 999999\nmod x\n");
    d.r.seed = "A1";
    CHECK(d.Go() == 0);
    CHECK(fs::exists(d.mods / "coop-mods.starting"));
}
