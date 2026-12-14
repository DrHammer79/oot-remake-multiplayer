// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage P0 (design-rogue-levelup): the pick screen (hookshot/src/coop_rogue_pick_ui.h) and our screens' run
// lifetime (coop_rogue_screens.h) against a pretend game: made on the dev trigger, opened, filled, A picks, closed,
// unloaded; nothing called with no trigger (mode off); refused on another build; a make that never fills.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "coop_form_swap_screen.h"
#include "coop_rogue_pick_ui.h"
#include "coop_rogue_screens.h"

namespace {

namespace nui = CoopNativeUi;
namespace rs = CoopRogueScreens;
namespace ru = CoopRoguePickUi;
namespace pk = CoopRoguePick;
namespace fsa = CoopFormSwapScreen::addr;

constexpr std::uint64_t kMain = 0x80020000;
constexpr std::uint64_t kBlock = 0x90000000, kGlobal = 0x91000000, kManager = 0x91100000, kUiGlobal = 0x91200000,
                        kUiManager = 0x91300000, kScreens = 0x92000000, kOurs = 0x93000000, kBanner = 0x93100000,
                        kLayout = 0x94000000, kBannerLayout = 0x94100000, kPart = 0x96000000, kTable = 0x97000000,
                        kOpenFn = 0x804d6100, kCloseFn = 0x802f6990;

std::uint64_t At(std::uint64_t off) { return kMain + off; }

std::uint64_t PaneOf(const std::string& path) {
    std::uint64_t h = 0;
    for (char c : path) h = (h * 31 + static_cast<unsigned char>(c)) & 0xffffff;
    return 0x98000000 + h * 0x100;
}

struct FakeGame final : nui::Game {
    std::map<std::uint64_t, std::uint8_t> mem;
    struct Made {
        std::uint64_t function;
        std::array<std::uint64_t, 5> x;
    };
    std::vector<Made> calls;
    std::map<std::uint64_t, std::string> texts;   // text pane -> what was set
    std::map<std::uint64_t, bool> visible;
    std::string last_path;
    int fill_after = 1;       // steps after the make before the slot fills (-1: never)
    int pending_fill = -1;
    bool made = false;
    std::uint64_t next_block = kBlock;

    FakeGame() {
        nui::SetSceneLoading(false);
        nui::SetRunningScreens(std::vector<std::uint64_t>{}, true);
        for (const auto& [off, word] : rs::addr::kWords) Put<std::uint32_t>(At(off), word);
        Put<std::uint64_t>(At(rs::addr::kManagerSlot), kGlobal);
        Put<std::uint64_t>(kGlobal, kManager);
        Put<std::uint64_t>(At(nui::addr::kUiManagerGot), kUiGlobal);
        Put<std::uint64_t>(kUiGlobal, kUiManager);
        Put<std::uint64_t>(kUiManager + nui::addr::kUiScreens, kScreens);
        Put<std::uint64_t>(At(nui::addr::kInfoVtable) + 5 * 8, kOpenFn);
        Put<std::uint64_t>(At(nui::addr::kInfoVtable) + 6 * 8, kCloseFn);
        for (std::uint64_t s : {kOurs, kBanner}) {
            Put<std::uint64_t>(s, At(nui::addr::kInfoVtable));
            Put<std::uint8_t>(s + nui::addr::kScreenState, 0);
            Put<std::int8_t>(s + nui::addr::kScreenRequest, 0);
        }
        Put<std::uint64_t>(kOurs + nui::addr::kScreenLayout, kLayout);
        Put<std::uint64_t>(kBanner + nui::addr::kScreenLayout, kBannerLayout);
        List();
    }
    void List() {   // the manager's table: the banner always, ours while made
        std::vector<std::uint64_t> s{kBanner};
        if (made) s.push_back(kOurs);
        Put<std::uint32_t>(kUiManager + nui::addr::kUiCount, static_cast<std::uint32_t>(s.size()));
        for (std::size_t i = 0; i < s.size(); ++i) Put<std::uint64_t>(kScreens + i * 8, s[i]);
    }
    void Frame() {   // the game's own frame: a make in flight fills its slot
        if (pending_fill > 0 && --pending_fill == 0) {
            made = true;
            List();
        }
    }
    bool Read(std::uint64_t a, void* out, std::size_t n) override {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = mem.find(a + i);
            if (it == mem.end()) return false;
            o[i] = it->second;
        }
        return true;
    }
    bool Write(std::uint64_t a, const void* in, std::size_t n) override {
        const auto* p = static_cast<const std::uint8_t*>(in);
        for (std::size_t i = 0; i < n; ++i) mem[a + i] = p[i];
        return true;
    }
    std::string Text(std::uint64_t a) {
        std::string s;
        for (char c; Read(a + s.size(), &c, 1) && c != 0;) s.push_back(c);
        return s;
    }
    template <typename T>
    void Put(std::uint64_t a, T v) {
        Write(a, &v, sizeof v);
    }
    std::optional<std::uint64_t> Call(std::uint64_t f, const std::array<std::uint64_t, 5>& x) override {
        calls.push_back({f, x});
        if (f == At(nui::addr::kMalloc)) {
            const std::uint64_t b = next_block;
            next_block += 0x10000;
            return b;
        }
        if (f == At(fsa::kFindPane)) {   // (also kPaneByName: one function)
            const std::string name = Text(x[1]);
            if (x[0] == kBannerLayout) return name == "T_Text_00" ? PaneOf("banner") : 0;
            return x[0] == kLayout ? PaneOf(name) : 0;
        }
        if (f == At(fsa::kPathFind)) {
            last_path = Text(x[0]);
            Put<std::uint64_t>(x[2], kPart);
            return 1;
        }
        if (f == At(fsa::kPaneTable)) return kTable;
        if (f == At(fsa::kTablePane)) {
            const std::uint64_t p = PaneOf(last_path);
            if (last_path.find("/T_Text_0") != std::string::npos) Put<std::uint32_t>(p + fsa::kPaneFlags, 2u << 22);
            return p;
        }
        if (f == At(fsa::kPaneSetMsg)) {
            std::uint64_t text = 0;
            Read(x[1], &text, sizeof text);
            texts[x[0]] = Text(text);
            return 1;
        }
        if (f == At(fsa::kSetVisible)) {
            visible[x[0]] = x[1] != 0;
            return 0;
        }
        if (f == At(rs::addr::kMake)) {
            if (fill_after >= 0) pending_fill = fill_after;
            return 0;
        }
        if (f == At(rs::addr::kUnload)) {
            made = false;
            pending_fill = -1;
            List();
            return 0;
        }
        if (f == kOpenFn) Put<std::uint8_t>(x[0] + nui::addr::kScreenState, nui::addr::kStateOpen);
        if (f == kCloseFn) Put<std::uint8_t>(x[0] + nui::addr::kScreenState, 3);   // (closing: closed a frame later)
        return 0;
    }
    std::uint64_t Main() const override { return kMain; }
    std::vector<Made> To(std::uint64_t f) const {
        std::vector<Made> out;
        for (const auto& c : calls) {
            if (c.function == f) out.push_back(c);
        }
        return out;
    }
    bool CalledOn(std::uint64_t screen) const {
        return std::any_of(calls.begin(), calls.end(), [&](const Made& m) {
            return (m.function == kOpenFn || m.function == kCloseFn) && m.x[0] == screen;
        });
    }
};

constexpr const char* kBuild = "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";

// Steps the dev and the pretend game until `done` or n frames (16 ms each).
template <typename F>
std::uint64_t Run(ru::Dev& dev, FakeGame& g, std::uint64_t t, int n, F done) {
    for (int i = 0; i < n && !done(); ++i, t += 16) {
        g.Frame();
        if (g.mem[kOurs + nui::addr::kScreenState] == 3) g.Put<std::uint8_t>(kOurs + nui::addr::kScreenState, 0);
        dev.Step(g, t, kBuild, true);
    }
    return t;
}

bool Has(const std::vector<std::string>& lines, const std::string& part) {
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

}  // namespace

TEST_CASE("rogue screens: the game's screen name hash (MurmurHash3 x86_32, seed 0)") {
    CHECK(rs::NameHash("CharacterMenu_00") == 0x0B98B9E5u);        // (patch 0087's)
    CHECK(rs::NameHash("CharacterCustomize_00") == 0xCCDEBFEAu);
    CHECK(rs::NameHash("LoadingFade_00") == 0x012ea343u);          // (patch 0079's)
}

TEST_CASE("rogue pick ui: the view's slots, arrows, name and lines") {
    pk::View v;
    v.slots = {pk::kNone, 0, 1};
    v.caption = "Bomb Bloom";
    v.level = 3;
    v.seconds_left = 12;
    v.arrows = true;
    const ru::Shown s = ru::ShownFor(v);
    CHECK(s.slots == std::array<bool, 3>{false, true, true});
    CHECK(s.arrows);
    CHECK(s.name == "Bomb Bloom");
    CHECK(s.lines[0] == "Level 3: choose one");
    CHECK(s.lines[1] == "12 s");
    CHECK(ru::SlotPath(2) == "Pa_RogueSlot_02");
    CHECK(ru::LineText(1, 1) == "Pa_RogueLine_1/T_Text_01");
}

TEST_CASE("rogue pick ui: mode off (no trigger): nothing is made, nothing called") {
    FakeGame g;
    ru::Dev dev;
    Run(dev, g, 1000, 200, [] { return false; });
    CHECK(g.calls.empty());
    CHECK(dev.ScreenState() == rs::State::none);
    CHECK_FALSE(dev.Busy());
    std::int32_t s[4] = {5, 6, 7, 8};
    CHECK(dev.OnPad(pk::kPadA | pk::kPadLeft, s, 2000) == (pk::kPadA | pk::kPadLeft));   // (the pad as it came)
    CHECK(s[0] == 5);
}

TEST_CASE("rogue pick ui: the trigger makes the screen, opens and fills it, A picks, it closes, then unloads") {
    FakeGame g;
    g.fill_after = 3;
    ru::Dev dev;
    dev.Request();
    std::uint64_t t = Run(dev, g, 1000, 10, [&] { return dev.ScreenState() == rs::State::made; });
    REQUIRE(dev.ScreenState() == rs::State::made);
    const auto makes = g.To(At(rs::addr::kMake));
    REQUIRE(makes.size() == 1);
    CHECK(makes[0].x[0] == kManager);
    CHECK(makes[0].x[1] == rs::NameHash("CoopRoguePick_00"));
    auto lines = dev.TakeLines();
    CHECK(Has(lines, "rogue: pick asked: level 2"));
    CHECK(Has(lines, "rogue: screen CoopRoguePick_00 made after"));
    CHECK(dev.TakeHeapAsk());
    t = Run(dev, g, t, 3, [] { return false; });
    CHECK(g.To(kOpenFn).size() == 1);
    CHECK(g.To(kOpenFn)[0].x[0] == kOurs);
    CHECK_FALSE(g.CalledOn(kBanner));   // (never a screen not ours)
    CHECK(g.texts[PaneOf("Pa_RogueLine_0/T_Text_00")] == "Level 2: choose one");
    CHECK(g.texts[PaneOf("Pa_RogueLine_1/T_Text_01")] == "30 s");
    CHECK_FALSE(g.texts[PaneOf("Pa_SlideListB_00/T_Text_00")].empty());
    CHECK(g.visible[PaneOf("Pa_RogueSlot_00")]);
    CHECK_FALSE(g.visible[PaneOf("Pa_RogueSlot_01/N_ReplaceIcon_00")]);
    // Link stands still: the pad is held while it is open
    std::int32_t s[4] = {100, 100, 100, 100};
    CHECK(dev.OnPad(pk::kPadRight, s, t) == 0);
    CHECK(s[0] == 0);
    t = Run(dev, g, t, 1, [] { return false; });
    CHECK(dev.OnPad(0, s, t) == 0);
    CHECK(dev.OnPad(pk::kPadA, s, t + 1) == 0);
    lines = dev.TakeLines();
    CHECK(Has(lines, "rogue: pick 1 ("));
    CHECK(dev.OnPad(pk::kPadA, s, t + 2) == 0);           // (the picking A held until let go)
    CHECK(dev.OnPad(0, s, t + 3) == 0);
    CHECK(dev.OnPad(pk::kPadA, s, t + 4) == pk::kPadA);   // (Link's again)
    t = Run(dev, g, t, 20, [&] { return dev.ScreenState() == rs::State::none; });
    CHECK(dev.ScreenState() == rs::State::none);
    CHECK(g.To(kCloseFn).size() == 1);
    const auto unloads = g.To(At(rs::addr::kUnload));
    REQUIRE(unloads.size() == 1);
    CHECK(unloads[0].x[1] == rs::NameHash("CoopRoguePick_00"));
    CHECK_FALSE(g.made);
    lines = dev.TakeLines();
    CHECK(Has(lines, "rogue: pick screen: closed"));
    CHECK(Has(lines, "unloaded (not needed)"));
    // (unloaded only once closed: the close came first)
    std::size_t close_at = 0, unload_at = 0;
    for (std::size_t i = 0; i < g.calls.size(); ++i) {
        if (g.calls[i].function == kCloseFn) close_at = i;
        if (g.calls[i].function == At(rs::addr::kUnload)) unload_at = i;
    }
    CHECK(close_at < unload_at);
    CHECK_FALSE(dev.Busy());
}

TEST_CASE("rogue pick ui: at timer 0 the auto-pick, and a second pick makes the screen again") {
    FakeGame g;
    ru::Dev dev;
    dev.Request();
    std::uint64_t t = Run(dev, g, 1000, 10, [&] { return dev.ScreenState() == rs::State::made; });
    t = Run(dev, g, t, 3000, [&] { return !dev.Busy(); });
    CHECK(Has(dev.TakeLines(), ", auto)"));
    dev.Request();
    Run(dev, g, t, 10, [&] { return dev.ScreenState() == rs::State::made; });
    CHECK(g.To(At(rs::addr::kMake)).size() == 2);
}

TEST_CASE("rogue pick ui: another build or another word: nothing called, the pick taken by its auto-pick") {
    for (const bool word : {false, true}) {
        FakeGame g;
        if (word) g.Put<std::uint32_t>(At(0x3bc723c), 0xd503201f);
        ru::Dev dev;
        dev.Request();
        for (int i = 0; i < 5; ++i) dev.Step(g, 1000 + i * 16, word ? kBuild : "0123456789abcdef", true);
        CHECK(g.To(At(rs::addr::kMake)).empty());
        CHECK(g.To(At(rs::addr::kUnload)).empty());
        CHECK(Has(dev.TakeLines(), "not made"));
        const auto notices = dev.TakeNotices();
        REQUIRE(notices.size() == 1);
        CHECK(notices[0].find("no pick screen") != std::string::npos);
        CHECK_FALSE(dev.Busy());
    }
}

TEST_CASE("rogue pick ui: a make that never fills: polled up to 3 s, then not made and unloaded") {
    FakeGame g;
    g.fill_after = -1;
    ru::Dev dev;
    dev.Request();
    std::uint64_t t = 1000;
    dev.Step(g, t, kBuild, true);
    CHECK(g.To(At(rs::addr::kMake)).size() == 1);
    dev.Step(g, t + rs::kMakeWaitMs - 1, kBuild, true);
    CHECK(g.To(At(rs::addr::kUnload)).empty());
    dev.Step(g, t + rs::kMakeWaitMs, kBuild, true);
    CHECK(g.To(At(rs::addr::kUnload)).size() == 1);
    const auto lines = dev.TakeLines();
    CHECK(Has(lines, "rogue: screen CoopRoguePick_00 not made"));
    CHECK(Has(lines, ", auto)"));
    CHECK(g.To(kOpenFn).empty());
}
