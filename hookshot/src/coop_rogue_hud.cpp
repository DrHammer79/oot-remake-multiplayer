// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage: the run HUD and the shared text screen (coop_rogue_hud.h; design-rogue-levelup P2).
#include "coop_rogue_hud.h"

#include <algorithm>
#include <cstdio>

#include "coop_form_swap_screen.h"   // (the game's pane calls, as the form swap and pick screens make them)

namespace CoopRogueHud {

namespace nui = CoopNativeUi;
namespace fsa = CoopFormSwapScreen::addr;

namespace {

template <typename T>
bool ReadValue(nui::Game& game, std::uint64_t address, T& out) {
    return game.Read(address, &out, sizeof out);
}

bool CallSlot(nui::Game& game, std::uint64_t screen, int slot, std::uint64_t arg) {
    std::uint64_t vtable = 0, fn = 0;
    if (!ReadValue(game, screen, vtable) || vtable == 0 || !ReadValue(game, vtable + slot * 8ull, fn) || fn == 0) {
        return false;
    }
    return game.Call(fn, {screen, arg, 0, 0, 0}).has_value();
}

// Up (opening or open) or an open asked (coop_native_ui.cpp UpOrAsked's reading).
bool UpOrAsked(nui::Game& game, std::uint64_t screen) {
    std::int8_t request = 0;
    std::uint8_t state = 0;
    if (!ReadValue(game, screen + nui::addr::kScreenRequest, request) ||
        !ReadValue(game, screen + nui::addr::kScreenState, state)) {
        return false;
    }
    return ((state == 1 || state == nui::addr::kStateOpen) && request >= 0) || (state == 0 && request >= 1);
}

}  // namespace

std::string LinePane(int line) {
    char b[32];
    std::snprintf(b, sizeof b, "T_RogueHud_%02d", line);
    return b;
}

std::vector<std::string> Panes() {
    std::vector<std::string> p{kTimePane};
    for (int i = 0; i < kLines; ++i) p.push_back(LinePane(i));
    return p;
}

std::string Clock(std::uint32_t ms) {
    const std::uint32_t s = ms / 1000, h = s / 3600, m = (s / 60) % 60, sec = s % 60;
    char b[32];
    if (h > 0) {
        std::snprintf(b, sizeof b, "%u:%02u:%02u", h, m, sec);
    } else {
        std::snprintf(b, sizeof b, "%u:%02u", m, sec);
    }
    return b;
}

std::string Fit(const std::vector<std::string>& items, std::size_t width) {
    std::string line;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::string next = line.empty() ? items[i] : line + ", " + items[i];
        const std::size_t rest = items.size() - i - 1;
        const std::string more = rest > 0 ? " +" + std::to_string(rest) : std::string();
        if (nui::Width(next + more) > width) {
            return line.empty() ? "+" + std::to_string(items.size()) : line + " +" + std::to_string(items.size() - i);
        }
        line = next;
    }
    return line;
}

std::vector<std::string> TextsFor(const CoopRogue::RunInfo& run, const std::vector<std::string>& picks,
                                  const Words& words) {
    std::vector<std::string> t;
    t.push_back(Clock(run.elapsed_ms));
    t.push_back(run.wave > 0 ? words.wave + " " + std::to_string(run.wave) : words.ready);
    const int level = std::max<int>(run.party_level, 1);
    t.push_back(words.level + " " + std::to_string(level) + "   " + std::to_string(run.xp) + " / " +
                std::to_string(run.xp_need));
    t.push_back(Fit(picks, kLineWidth));
    return t;
}

// ---- TextScreen ----

void TextScreen::Say(const std::string& line) {
    if (std::find(said_.begin(), said_.end(), line) != said_.end()) return;
    if (said_.size() < 64) said_.push_back(line);
    if (lines_.size() < 64) lines_.push_back("rogue: " + tag_ + " screen: " + line);
}

void TextScreen::LeaveAll(std::uint64_t now_ms) {
    for (auto& r : rot_) r.Leave(step_, now_ms);
    std::fill(set_.begin(), set_.end(), std::nullopt);
}

bool TextScreen::Find(nui::Game& game, std::uint64_t screen) {
    const std::uint64_t layout = nui::ScreenLayout(game, screen);
    if (layout == 0) return false;
    if (layout == layout_) return true;
    layout_ = layout;
    for (std::size_t i = 0; i < panes_.size(); ++i) {
        const std::string& n = panes_[i];
        pane_[i] = 0;
        if (n.size() + 1 > kNameBytes || !game.Write(block_, n.c_str(), n.size() + 1)) continue;
        const auto p = game.Call(game.At(fsa::kFindPane), {layout, block_, 0, 0, 0});
        std::uint32_t flags = 0;
        if (p && *p != 0 && ReadValue(game, *p + fsa::kPaneFlags, flags) &&
            ((flags >> 22) & 0xfu) == fsa::kTextPaneKind) {
            pane_[i] = *p;
        } else {
            Say("no text pane " + n);
        }
    }
    return true;
}

bool TextScreen::Set(nui::Game& game, std::size_t i, const std::string& text, std::uint64_t now_ms) {
    const auto free = rot_[i].Free(step_, now_ms);
    if (!free) return false;   // (no slot free yet: the old text stays a step longer)
    const std::string clean = nui::Clean(text, kTextBytes - 1);
    const std::uint64_t ref = block_ + kNameBytes + (i * kSlotsPerPane + *free) * kSlotBytes;
    nui::Ref r;
    r.text = ref + sizeof r;
    r.bytes = static_cast<std::uint32_t>(clean.size());
    std::uint64_t attrs = 0;
    ReadValue(game, pane_[i] + fsa::kPaneMsgAttrs, attrs);
    r.end = static_cast<std::int64_t>(attrs);
    if (!game.Write(r.text, clean.c_str(), clean.size() + 1) || !game.Write(ref, &r, sizeof r) ||
        !game.Call(game.At(fsa::kPaneSetMsg), {pane_[i], ref, 0, 0, 0}).has_value()) {
        Say("text " + panes_[i] + " not set");
        return false;
    }
    rot_[i].Shows(*free, step_, now_ms);
    return true;
}

void TextScreen::Step(nui::Game& game, std::uint64_t screen, const std::optional<std::vector<std::string>>& texts,
                      std::uint64_t now_ms) {
    ++step_;
    if (!texts) {
        if (open_) {
            open_ = false;
            if (nui::ScreenLive(open_screen_) && UpOrAsked(game, open_screen_)) {
                CallSlot(game, open_screen_, nui::addr::kSlotClose, ~0ull);
            }
            open_screen_ = 0;
            LeaveAll(now_ms);
            lines_.push_back("rogue: " + tag_ + " screen: closed");
        }
        return;
    }
    if (screen == 0) return;   // (not made yet, or a load: shown when it is there)
    if (block_ == 0) {
        const auto block = game.Call(game.At(nui::addr::kMalloc), {BlockBytes(), 0, 0, 0, 0});
        if (!block || *block == 0) {
            Say("the game gave no memory");
            return;
        }
        block_ = *block;
    }
    const bool opening = !open_ || screen != open_screen_;
    if (screen != open_screen_) {
        layout_ = 0;
        LeaveAll(now_ms);
    }
    if (!Find(game, screen)) {
        Say("its layout is not readable");
        return;
    }
    for (std::size_t i = 0; i < panes_.size() && i < texts->size(); ++i) {
        if (pane_[i] == 0 || set_[i] == (*texts)[i]) continue;
        if (Set(game, i, (*texts)[i], now_ms)) set_[i] = (*texts)[i];
    }
    if (opening) {
        if (!UpOrAsked(game, screen) && !CallSlot(game, screen, nui::addr::kSlotOpen, mode_)) {
            Say("open failed");
            return;
        }
        open_ = true;
        open_screen_ = screen;
        lines_.push_back("rogue: " + tag_ + " screen: opened");
    }
}

}  // namespace CoopRogueHud
