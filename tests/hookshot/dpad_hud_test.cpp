// SPDX-License-Identifier: GPL-3.0-or-later
// The HUD's D-pad with the player's own choices (hookshot/src/coop_dpad_hud.h), on a small stand-in of the game's icons.
#include "coop_dpad_hud.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string_view>

#include "coop_form_swap_screen.h"
#include "coop_native_icon.h"
#include "coop_rogue_pick_ui.h"
#include "doctest/doctest.h"

namespace {

namespace ds = CoopDpadSlots;
namespace dh = CoopDpadHud;
namespace fsa = CoopFormSwapScreen::addr;
namespace part = CoopRoguePickUi::addr;

constexpr std::uint64_t kLayout = 0x1000, kScreen = 0x2000, kLists = 0x3000, kIcons = 0x5000, kNames = 0x7000;

struct FakeGame final : CoopNativeUi::Game {
    std::map<std::uint64_t, std::uint8_t> mem;
    std::map<std::string, std::uint64_t> panes;   // by path
    std::map<std::uint64_t, bool> visible;
    std::string found;
    int calls = 0, sets = 0;

    FakeGame() {
        for (const auto& [off, word] : part::kIconWords) Put(At(off), word);
        Put(kLayout + dh::addr::kLayoutScreen, kScreen);
        Put(kScreen + dh::addr::kIconLists, kLists);
        const std::string cross = "Pa_GuideCross_00/";
        std::uint64_t at = 0;
        std::uint64_t last = kLists + 8;
        for (const char* p : {"Pa_Up_00/Pa_ReplaceIcon_00/", "Pa_Down_00/Pa_ReplaceIcon_00/", "Pa_ReplaceIcon_00/"}) {
            for (const char* n : {"P_ReplaceIcon_00", "P_ReplaceIconSh_00"}) {
                const std::uint64_t icon = kIcons + at * 0x100, pane = Pane(cross + p + n);
                Put(icon, At(CoopNativeIcon::addr::kVtable));
                Put(icon + CoopNativeIcon::addr::kPane, pane);
                Put(icon + dh::addr::kNameAt, kNames + at * 0x100);
                Put(last + 8, icon + dh::addr::kNode);
                last = icon + dh::addr::kNode;
                ++at;
            }
            Pane(cross + p + "N_ReplaceIcon_00");
        }
        Put(last + 8, kLists + 8);        // (round to the end node)
        Put(kLists + 0x28, kLists + 0x20);   // (nothing loading)
        Pane(cross + "N_Navi_00");
        for (const char* p : {"N_Up_00", "Pa_Up_00", "Pa_Up_00/N_Item_00", "Pa_Up_00/Pa_ReplaceIcon_00", "N_Down_00",
                              "Pa_Down_00", "Pa_Down_00/N_Item_00", "Pa_Down_00/Pa_ReplaceIcon_00", "N_Ocarina_00",
                              "Pa_ReplaceIcon_00"}) {
            Pane(cross + p);
        }
        GameSets(ds::kUp, "Armor_Child_Mask_Keaton");
        GameSets(ds::kDown, "Armor_Adult_HoverBoot");
        GameSets(ds::kLeft, "Item_Ocarina_Time");
    }
    std::uint64_t Pane(const std::string& path) {
        const std::uint64_t p = 0x9000 + panes.size() * 0x100;
        panes[path] = p;
        SetVisible(p, true);
        return p;
    }
    void SetVisible(std::uint64_t pane, bool on) {
        visible[pane] = on;
        Put(pane + fsa::kPaneFlags, static_cast<std::uint32_t>(on));
    }
    template <typename T>
    void Put(std::uint64_t at, T v) { Write(at, &v, sizeof v); }
    void GameSets(std::size_t dir, const std::string& name) { Write(kNames + dir * 0x200, name.c_str(), name.size() + 1); }
    std::string Name(std::size_t dir) { return Text(kNames + dir * 0x200); }
    std::string Text(std::uint64_t at) {
        std::string s;
        while (mem[at] != 0) s += static_cast<char>(mem[at++]);
        return s;
    }
    template <typename T>
    T Get(std::uint64_t at) {
        T v{};
        Read(at, &v, sizeof v);
        return v;
    }
    // As the game does with nothing for the direction: no name, and the direction's parts hidden.
    void GameHides(std::size_t dir, std::initializer_list<const char*> paths) {
        GameSets(dir, "");
        for (const char* p : paths) SetVisible(panes.at(std::string("Pa_GuideCross_00/") + p), false);
    }
    bool Shown(const char* path) { return visible.at(panes.at(std::string("Pa_GuideCross_00/") + path)); }

    bool Read(std::uint64_t at, void* out, std::size_t n) override {
        for (std::size_t i = 0; i < n; ++i) static_cast<std::uint8_t*>(out)[i] = mem[at + i];
        return true;
    }
    bool Write(std::uint64_t at, const void* in, std::size_t n) override {
        for (std::size_t i = 0; i < n; ++i) mem[at + i] = static_cast<const std::uint8_t*>(in)[i];
        return true;
    }
    std::optional<std::uint64_t> Call(std::uint64_t f, const std::array<std::uint64_t, 5>& x) override {
        ++calls;
        if (f == At(CoopNativeUi::addr::kMalloc)) return 0x20000;
        if (f == At(fsa::kPathFind)) {
            found = Text(x[0]);
            Put(x[2], kLayout);
            return x[0];
        }
        if (f == At(fsa::kPaneTable)) return 1;
        if (f == At(fsa::kTablePane)) return panes.contains(found) ? panes[found] : 0;
        if (f == At(fsa::kSetVisible)) SetVisible(x[0], x[1] != 0);
        if (f == At(part::kIconPartSet)) {
            ++sets;
            const std::string name = Text(Get<std::uint64_t>(x[1]));
            Write(Get<std::uint64_t>(Get<std::uint64_t>(x[0] + part::kIconAt) + dh::addr::kNameAt), name.c_str(),
                  name.size() + 1);
        }
        return 0;
    }
    std::uint64_t Main() const override { return 0x100000000ull; }
};

ds::Choices Three() {
    ds::Choices c;
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kUp, ds::Item("Bow")));
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kDown, {ds::Kind::navi, {}}));
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kRight, {ds::Kind::boots, {}}));
    return c;
}

}  // namespace

TEST_CASE("dpad HUD: nothing changed: no call to the game") {
    FakeGame g;
    dh::Hud hud;
    hud.Step(g, kLayout, dh::ShowsFor(ds::Choices{}, ds::kAdult, false, ds::kAllItems));
    CHECK(g.calls == 0);
    CHECK(g.Name(ds::kUp) == "Armor_Child_Mask_Keaton");
}

TEST_CASE("dpad HUD: items show their icon, Right and a moved Navi nothing, and all goes back") {
    FakeGame g;
    dh::Hud hud;
    const auto shows = dh::ShowsFor(Three(), ds::kAdult, false, ds::kAllItems);
    hud.Step(g, kLayout, shows);
    CHECK(g.Name(ds::kUp) == "Weapon_Range_Bow");
    CHECK(g.Name(ds::kLeft) == "Item_Ocarina_Time");
    CHECK_FALSE(g.Shown("Pa_Down_00/Pa_ReplaceIcon_00/N_ReplaceIcon_00"));
    CHECK_FALSE(g.Shown("N_Navi_00"));
    const int sets = g.sets;
    hud.Step(g, kLayout, shows);
    CHECK(g.sets == sets);   // (set once)

    g.GameSets(ds::kUp, "Armor_Child_Mask_Goron");   // (the game names its own again)
    hud.Step(g, kLayout, shows);
    CHECK(g.Name(ds::kUp) == "Weapon_Range_Bow");

    hud.Step(g, 0, shows);   // (behind a menu and back: the game's own name is still known)
    hud.Step(g, kLayout, shows);
    hud.Step(g, kLayout, dh::Shows{});
    CHECK(g.Name(ds::kUp) == "Armor_Child_Mask_Goron");
    CHECK(g.Shown("Pa_Down_00/Pa_ReplaceIcon_00/N_ReplaceIcon_00"));
    CHECK(g.Shown("N_Navi_00"));
}

TEST_CASE("dpad HUD: icon names") {
    CHECK(dh::IconOf(ds::kItems[*ds::ItemIndex("FireArrow")]) == "Item_Arrow_Fire");
    CHECK(dh::IconOf(ds::kItems[*ds::ItemIndex("Bomb")]) == "Item_Bomb");
}

TEST_CASE("dpad HUD: the L layer, a moved action, an item not owned, a bottle") {
    ds::Choices c;
    CHECK(c.Set(ds::kChild, ds::kPlain, ds::kLeft, {ds::Kind::mask, {}}));
    CHECK(c.Set(ds::kChild, ds::kWithL, ds::kUp, ds::Item("BottleA")));
    CHECK(c.Set(ds::kChild, ds::kWithL, ds::kDown, ds::Item("Bomb")));
    const std::uint64_t owned = 1ull << *ds::ItemIndex("BottleA");
    FakeGame g;
    dh::Hud hud;
    hud.Step(g, kLayout, dh::ShowsFor(c, ds::kChild, false, owned));
    CHECK(g.Name(ds::kLeft) == "Armor_Child_Mask_Keaton");
    hud.Step(g, kLayout, dh::ShowsFor(c, ds::kChild, true, owned));
    CHECK(g.Name(ds::kUp) == "Item_Bottle");
    CHECK_FALSE(g.Shown("Pa_Down_00/Pa_ReplaceIcon_00/N_ReplaceIcon_00"));   // (no bombs yet)
    hud.Step(g, kLayout, dh::ShowsFor(c, ds::kChild, false, owned));
    CHECK(g.Name(ds::kUp) == "Armor_Child_Mask_Keaton");
    CHECK(g.Name(ds::kLeft) == "Armor_Child_Mask_Keaton");
}

TEST_CASE("dpad HUD: A281: a direction the game shows nothing on is opened for our picture and closed again") {
    ds::Choices c;
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kUp, ds::Item("Bow")));
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kDown, ds::Item("Bomb")));
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kLeft, ds::Item("Hookshot")));
    const auto shows = dh::ShowsFor(c, ds::kAdult, false, ds::kAllItems);
    const std::array<const char*, 5> hidden{"N_Up_00", "Pa_Up_00/N_Item_00", "N_Down_00", "Pa_Down_00/N_Item_00", "N_Ocarina_00"};
    FakeGame g;
    g.GameHides(ds::kUp, {"N_Up_00", "Pa_Up_00/N_Item_00"});
    g.GameHides(ds::kDown, {"N_Down_00", "Pa_Down_00/N_Item_00"});
    g.GameHides(ds::kLeft, {"N_Ocarina_00"});
    dh::Hud hud;
    hud.Step(g, kLayout, shows);
    CHECK(g.Name(ds::kUp) == "Weapon_Range_Bow");
    for (const char* p : hidden) {
        CAPTURE(p);
        CHECK(g.Shown(p));
    }
    g.SetVisible(g.panes.at("Pa_GuideCross_00/N_Up_00"), false);   // (the game hides it again)
    hud.Step(g, kLayout, shows);
    CHECK(g.Shown("N_Up_00"));

    hud.Step(g, kLayout, dh::Shows{});
    for (const char* p : hidden) {
        CAPTURE(p);
        CHECK_FALSE(g.Shown(p));
    }
    CHECK(g.Name(ds::kUp).empty());   // (never our name left as if it were the game's)
    CHECK_FALSE(g.Shown("Pa_Up_00/Pa_ReplaceIcon_00/N_ReplaceIcon_00"));

    // The game gets a mask later: its own picture is shown again.
    g.GameSets(ds::kUp, "Armor_Child_Mask_Goron");
    hud.Step(g, kLayout, dh::Shows{});
    CHECK(g.Name(ds::kUp) == "Armor_Child_Mask_Goron");
    CHECK(g.Shown("Pa_Up_00/Pa_ReplaceIcon_00/N_ReplaceIcon_00"));
}

TEST_CASE("dpad HUD: A281: before Navi's guide the log says that the game shows no D-pad") {
    ds::Choices c;
    CHECK(c.Set(ds::kAdult, ds::kPlain, ds::kUp, ds::Item("Bow")));
    const auto shows = dh::ShowsFor(c, ds::kAdult, false, ds::kAllItems);
    const auto told = [](dh::Hud& hud, std::string_view what) {
        const auto lines = hud.TakeLines();
        return std::count_if(lines.begin(), lines.end(),
                             [&](const std::string& l) { return l.find(what) != std::string::npos; });
    };
    FakeGame g;
    dh::Hud hud;
    hud.Step(g, kLayout, shows, false);
    CHECK(told(hud, "the game shows no D-pad in this save yet") == 1);
    CHECK(g.Name(ds::kUp) == "Weapon_Range_Bow");   // (set already: seen once the game opens its D-pad)
    hud.Step(g, kLayout, shows, false);
    CHECK(told(hud, "D-pad") == 0);   // (once)
    hud.Step(g, kLayout, shows, true);
    CHECK(told(hud, "the game shows its D-pad now") == 1);
}

TEST_CASE("dpad HUD: A281: after a load the HUD's objects are found again, also at the same address") {
    ds::Choices c;
    CHECK(c.Set(ds::kChild, ds::kPlain, ds::kUp, ds::Item("DekuNut")));
    const auto shows = dh::ShowsFor(c, ds::kChild, false, ds::kAllItems);
    FakeGame g;
    dh::Hud hud;
    hud.Step(g, kLayout, shows);
    hud.TakeLines();
    hud.Step(g, kLayout, shows);
    CHECK(hud.TakeLines().empty());
    hud.Step(g, 0, dh::Shows{});   // (the load)
    hud.Step(g, kLayout, shows);
    CHECK_FALSE(hud.TakeLines().empty());   // (the finder's line)
    CHECK(g.Name(ds::kUp) == "Item_DekuNut");
}

TEST_CASE("dpad HUD: A281: a mask got while our picture is up stays shown on the way back") {
    ds::Choices c;
    CHECK(c.Set(ds::kChild, ds::kPlain, ds::kUp, ds::Item("DekuNut")));
    const auto shows = dh::ShowsFor(c, ds::kChild, false, ds::kAllItems);
    FakeGame g;
    g.GameHides(ds::kUp, {"N_Up_00"});
    dh::Hud hud;
    hud.Step(g, kLayout, shows);
    g.GameSets(ds::kUp, "Armor_Child_Mask_Keaton");
    hud.Step(g, kLayout, shows);
    CHECK(g.Name(ds::kUp) == "Item_DekuNut");
    hud.Step(g, kLayout, dh::Shows{});
    CHECK(g.Name(ds::kUp) == "Armor_Child_Mask_Keaton");
    CHECK(g.Shown("N_Up_00"));
}
