// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_card_cover.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <utility>

#include "coop_native_tags.h"
#include "coop_screen_watch.h"

namespace CoopCardCover {
namespace {

namespace nui = CoopNativeUi;
namespace tags = CoopNativeTags::addr;

constexpr std::uint64_t kBalloonsVtable = 0x4be42e8;   // main+: UIBalloonMessageScreen (coop_screen_watch.cpp)

std::atomic<bool> g_up{false};

template <typename T>
bool ReadValue(nui::Game& game, std::uint64_t at, T& out) {
    return game.Read(at, &out, sizeof out);
}

std::vector<std::uint64_t> Screens(nui::Game& game) {
    std::vector<std::uint64_t> out;
    std::uint64_t got = 0, manager = 0, screens = 0;
    std::uint32_t count = 0;
    if (nui::PlayUiDown() || !ReadValue(game, game.At(nui::addr::kUiManagerGot), got) || got == 0 ||
        !ReadValue(game, got, manager) || manager == 0 || !ReadValue(game, manager + nui::addr::kUiCount, count) ||
        !ReadValue(game, manager + nui::addr::kUiScreens, screens) || screens == 0 || count > 512) {
        return out;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint64_t screen = 0;
        if (ReadValue(game, screens + i * 8ull, screen) && screen != 0) out.push_back(screen);
    }
    return out;
}

bool Shown(nui::Game& game, std::uint64_t pane) {
    std::uint32_t flags = 0;
    return ReadValue(game, pane + tags::kPaneFlags, flags) && (flags & 1u) != 0;
}

bool Hideable(std::uint64_t vtable_offset) {
    if (vtable_offset == kBalloonsVtable) return false;
    const char* name = CoopScreenWatch::NameOf(vtable_offset);
    return name == nullptr || !CoopScreenWatch::TakesInput(name);
}

}  // namespace

void Cover::Step(nui::Game& game, const std::vector<std::uint64_t>& cards) {
    // (a load: no screen may be called into; what we hid is given back after it, if its layout is still the same)
    if ((cards.empty() && taken_.empty()) || nui::PlayUiDown()) return;
    const std::vector<std::uint64_t> screens = Screens(game);
    if (screens.empty()) return;
    // Gone or made again: a new layout comes shown as the game has it, nothing to give back.
    std::erase_if(taken_, [&](const Taken& t) {
        return std::find(screens.begin(), screens.end(), t.screen) == screens.end() ||
               (nui::ScreenLive(t.screen) && nui::ScreenLayout(game, t.screen) != t.layout);
    });
    if (cards.empty()) {
        std::erase_if(taken_, [&](const Taken& t) {
            return nui::ScreenLive(t.screen) && game.Call(game.At(tags::kPaneShow), {t.root, 1, 0, 0, 0}).has_value();
        });
        if (taken_.empty()) lines_.push_back("card cover: every screen behind the card shown again");
        return;
    }
    std::string said;
    for (const std::uint64_t screen : screens) {
        if (std::find(cards.begin(), cards.end(), screen) != cards.end()) continue;
        std::uint64_t vtable = 0;
        std::uint8_t state = 0;
        if (!ReadValue(game, screen + nui::addr::kScreenState, state) || state == 0 || !ReadValue(game, screen, vtable) ||
            vtable < game.Main() || !Hideable(vtable - game.Main())) {
            continue;
        }
        const std::uint64_t layout = nui::ScreenLayout(game, screen);
        if (layout == 0) continue;
        const auto root = game.Call(game.At(tags::kPartRootPane), {layout + 0x40, 0, 0, 0, 0});
        if (!root || *root == 0 || !Shown(game, *root)) continue;   // (hidden by the game or by us already)
        if (!game.Call(game.At(tags::kPaneShow), {*root, 0, 0, 0, 0})) continue;
        if (std::none_of(taken_.begin(), taken_.end(), [&](const Taken& t) { return t.screen == screen; })) {
            taken_.push_back({screen, layout, *root});
            const char* name = CoopScreenWatch::NameOf(vtable - game.Main());
            char b[32];
            std::snprintf(b, sizeof b, " 0x%llx", static_cast<unsigned long long>(vtable - game.Main()));
            said += name != nullptr ? " " + std::string(name) : std::string(b);
        }
    }
    if (!said.empty()) lines_.push_back("card cover: hidden behind the card:" + said);
}

std::vector<std::string> Cover::TakeLines() {
    return std::exchange(lines_, {});
}

bool Up() noexcept { return g_up.load(std::memory_order_acquire); }
void SetUp(bool up) noexcept { g_up.store(up, std::memory_order_release); }

}  // namespace CoopCardCover
