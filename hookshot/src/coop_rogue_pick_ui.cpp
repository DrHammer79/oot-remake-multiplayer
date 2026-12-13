// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage: the pick-of-3 screen and its dev trigger (coop_rogue_pick_ui.h; design-rogue-levelup P0).
#include "coop_rogue_pick_ui.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "coop_form_swap_screen.h"   // (the game's pane calls, as the form swap screen makes them)

namespace CoopRoguePickUi {

namespace nui = CoopNativeUi;
namespace fsa = CoopFormSwapScreen::addr;
namespace lv = CoopRogueLevel;
namespace pk = CoopRoguePick;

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

// The dev table (P0 only: 6 rows and the 3 fillers; the real one is coop_rogue_arsenal.h + phase 3's grant rows).
constexpr std::array<lv::Row, 9> kDevTable{{
    {1, lv::Kind::weapon, 5, lv::kAgesBoth, 0, 0, 0, false, "Bomb Bloom"},
    {2, lv::Kind::weapon, 5, lv::kAgesBoth, 0, 0, 0, false, "Din's Ember"},
    {3, lv::Kind::weapon, 5, lv::kAgesBoth, 0, 0, 0, false, "Nut Burst"},
    {4, lv::Kind::ability, 3, lv::kAgesBoth, 0, 0, 0, false, "Chu Pack"},
    {5, lv::Kind::grant, 1, lv::kAgesBoth, 4, 0, 0, false, "Heart Container"},
    {6, lv::Kind::grant, 1, lv::kAgesBoth, 2, 0, 0, false, "Magic Jar"},
    {7, lv::Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Heart Refill"},
    {8, lv::Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Magic Refill"},
    {9, lv::Kind::grant, 1, lv::kAgesBoth, 0, 0, 0, true, "Ammo Refill"},
}};

std::string NameOf(std::uint8_t id) {
    for (const lv::Row& r : kDevTable) {
        if (r.id == id) return std::string(r.name);
    }
    return "?";
}

}  // namespace

std::string SlotPath(int slot) {
    char b[32];
    std::snprintf(b, sizeof b, "Pa_RogueSlot_%02d", slot);
    return b;
}

std::string LineText(int line, int box) {
    char b[48];
    std::snprintf(b, sizeof b, "Pa_RogueLine_%d/T_Text_%02d", line, box);
    return b;
}

Shown ShownFor(const pk::View& v) {
    Shown s;
    for (int k = 0; k < pk::kSlots; ++k) s.slots[static_cast<std::size_t>(k)] = v.slots[static_cast<std::size_t>(k)] != pk::kNone;
    s.arrows = v.arrows;
    s.name = v.caption;
    s.lines[0] = "Level " + std::to_string(v.level) + ": choose one";
    s.lines[1] = std::to_string(v.seconds_left) + " s";
    return s;
}

// ---- Screen ----

void Screen::Say(const std::string& line) {
    if (std::find(said_.begin(), said_.end(), line) != said_.end()) return;
    if (said_.size() < 64) said_.push_back(line);
    if (lines_.size() < 64) lines_.push_back("rogue: pick screen: " + line);
}

std::uint64_t Screen::Path(nui::Game& game, std::uint64_t layout, const std::string& path) {
    const std::uint64_t none = 0, out = block_ + kOutAt;
    if (path.size() + 1 > kPathBytes || !game.Write(block_, path.c_str(), path.size() + 1) ||
        !game.Write(out, &none, sizeof none)) {
        return 0;
    }
    const auto name = game.Call(game.At(fsa::kPathFind), {block_, layout, out, 0, 0});
    std::uint64_t part = 0;
    if (!name || *name == 0 || !ReadValue(game, out, part) || part == 0) return 0;
    const auto table = game.Call(game.At(fsa::kPaneTable), {part + 0x40, 0, 0, 0, 0});
    if (!table || *table == 0) return 0;
    const auto pane = game.Call(game.At(fsa::kTablePane), {*table, *name, 0, 0, 0});
    return pane ? *pane : 0;
}

bool Screen::SetText(nui::Game& game, std::uint64_t pane, const std::string& text) {
    std::uint32_t flags = 0;
    if (pane == 0 || !ReadValue(game, pane + fsa::kPaneFlags, flags) ||
        ((flags >> 22) & 0xfu) != fsa::kTextPaneKind) {
        return false;
    }
    const std::string clean = nui::Clean(text, kTextBytes - 1);
    const std::uint64_t ref = block_ + kTextsAt + next_text_ * (sizeof(nui::Ref) + kTextBytes);
    next_text_ = (next_text_ + 1) % kTexts;
    nui::Ref r;
    r.text = ref + sizeof r;
    r.bytes = static_cast<std::uint32_t>(clean.size());
    std::uint64_t attrs = 0;
    ReadValue(game, pane + fsa::kPaneMsgAttrs, attrs);
    r.end = static_cast<std::int64_t>(attrs);
    return game.Write(r.text, clean.c_str(), clean.size() + 1) && game.Write(ref, &r, sizeof r) &&
           game.Call(game.At(fsa::kPaneSetMsg), {pane, ref, 0, 0, 0}).has_value();
}

bool Screen::Fill(nui::Game& game, std::uint64_t screen, const Shown& s, bool all) {
    const std::uint64_t layout = nui::ScreenLayout(game, screen);
    if (layout == 0) return false;
    if (layout != layout_) {   // (the panes of this layout, found once)
        layout_ = layout;
        for (int i = 0; i < pk::kSlots; ++i) {
            const std::string p = SlotPath(i);
            const auto k = static_cast<std::size_t>(i);
            if (!game.Write(block_, p.c_str(), p.size() + 1)) return false;
            const auto slot = game.Call(game.At(fsa::kFindPane), {layout, block_, 0, 0, 0});
            slot_[k] = slot ? *slot : 0;
            picture_[k] = Path(game, layout, p + "/" + kSlotPicture);
            count_[k] = Path(game, layout, p + "/" + kSlotCount);
            if (slot_[k] == 0) Say("no " + p);
        }
        for (int l = 0; l < kLines; ++l) {
            for (int b = 0; b < 2; ++b) {
                line_[static_cast<std::size_t>(l)][static_cast<std::size_t>(b)] = Path(game, layout, LineText(l, b));
            }
            if (line_[static_cast<std::size_t>(l)][0] == 0) Say("no " + LineText(l, 0));
        }
        name_ = Path(game, layout, kNamePath);
        left_ = Path(game, layout, kArrowLeftPath);
        right_ = Path(game, layout, kArrowRightPath);
        all = true;
    }
    const auto show = [&](std::uint64_t pane, bool on) {
        if (pane != 0) game.Call(game.At(fsa::kSetVisible), {pane, on ? 1ull : 0ull, 0, 0, 0});
    };
    for (std::size_t i = 0; i < slot_.size(); ++i) {
        if (all || shown_->slots[i] != s.slots[i]) show(slot_[i], s.slots[i]);
        if (all) {
            show(picture_[i], false);   // (phase 4 shows the offer's picture here)
            show(count_[i], false);
        }
    }
    if (all || shown_->arrows != s.arrows) {
        show(left_, s.arrows);
        show(right_, s.arrows);
    }
    if ((all || shown_->name != s.name) && !SetText(game, name_, s.name)) Say("name not set");
    for (std::size_t l = 0; l < line_.size(); ++l) {
        if (!all && shown_->lines[l] == s.lines[l]) continue;
        for (const std::uint64_t box : line_[l]) {   // (both text panes of the game's line, as the party HUD sets them)
            if (box != 0 && !SetText(game, box, s.lines[l])) Say("line " + std::to_string(l) + " not set");
        }
    }
    shown_ = s;
    return true;
}

void Screen::Step(nui::Game& game, std::uint64_t screen, const std::optional<Shown>& shown) {
    if (!shown) {
        if (open_) {
            open_ = false;
            shown_.reset();
            if (nui::ScreenLive(open_screen_) && UpOrAsked(game, open_screen_)) {
                CallSlot(game, open_screen_, nui::addr::kSlotClose, ~0ull);
            }
            open_screen_ = 0;
            lines_.push_back("rogue: pick screen: closed");
        }
        return;
    }
    if (screen == 0) return;   // (not made yet, or a load: shown when it is there)
    if (block_ == 0) {
        const auto block = game.Call(game.At(nui::addr::kMalloc), {kBlockBytes, 0, 0, 0, 0});
        if (!block || *block == 0) {
            Say("the game gave no memory");
            return;
        }
        block_ = *block;
    }
    const bool opening = !open_ || screen != open_screen_;
    if (screen != open_screen_) layout_ = 0;
    if (opening || !shown_ || *shown_ != *shown) {
        if (!Fill(game, screen, *shown, opening || !shown_)) {
            Say("its layout is not readable");
            return;
        }
    }
    if (opening) {
        if (!UpOrAsked(game, screen) && !CallSlot(game, screen, nui::addr::kSlotOpen, nui::addr::kInfoOpenMode)) {
            Say("open failed");
            return;
        }
        open_ = true;
        open_screen_ = screen;
        lines_.push_back("rogue: pick screen: opened");
    }
}

// ---- Dev ----

void Dev::Request() {
    std::lock_guard lock(mutex_);
    ++requests_;
    ++level_;
    seed_ = seed_ * 6364136223846793005ull + 1442695040888963407ull;
    lv::Me me;
    const auto offers = lv::Roll(seed_, 1, level_, 0, me, kDevTable);
    pk::Pick p{level_, offers, {}};
    std::string ids;
    for (const auto& o : offers) {
        p.names.push_back(NameOf(o.id));
        ids += " " + std::to_string(o.id);
    }
    picker_.Queue(std::move(p));
    lines_.push_back("rogue: pick asked: level " + std::to_string(level_) + ", offers" + ids);
}

void Dev::Chosen(const pk::Chosen& c) {
    lines_.push_back("rogue: pick " + std::to_string(c.index) + " (" + std::to_string(c.id) + " " + NameOf(c.id) +
                     ", level " + std::to_string(c.level) + (c.automatic ? ", auto" : "") + ")");
}

std::uint64_t Dev::OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms) {
    bool fire = false;
    {
        std::lock_guard lock(mutex_);
        constexpr std::uint64_t chord = kPadL | kPadR | kPadUp;
        if ((buttons & chord) == chord && !picker_.Open()) {
            if (chord_since_ == 0) chord_since_ = now_ms;
            if (!chord_fired_ && now_ms - chord_since_ >= kChordMs) fire = chord_fired_ = true;
        } else if ((buttons & chord) != chord) {
            chord_since_ = 0;
            chord_fired_ = false;
        }
    }
    if (fire) Request();
    std::lock_guard lock(mutex_);
    std::optional<pk::Chosen> chosen;
    const std::uint64_t out = picker_.OnPad(buttons, stick, now_ms, chosen);
    if (chosen) Chosen(*chosen);
    return out;
}

void Dev::Step(nui::Game& game, std::uint64_t now_ms, std::string_view build, bool solo) {
    std::lock_guard lock(mutex_);
    const bool made = life_.Now() == CoopRogueScreens::State::made;
    if (made) {
        if (const auto c = picker_.Step(now_ms, solo)) Chosen(*c);
    }
    const auto view = made ? picker_.ViewNow(now_ms) : std::nullopt;
    screen_.Step(game, life_.Screen(), view ? std::optional<Shown>(ShownFor(*view)) : std::nullopt);
    for (auto& l : screen_.TakeLines()) lines_.push_back(std::move(l));
    const bool want = picker_.Open() || picker_.Waiting() > 0;
    const auto state = life_.Step(game, want, build, now_ms);
    for (auto& l : life_.TakeLines()) lines_.push_back(std::move(l));
    if (state == CoopRogueScreens::State::failed && want) {   // (design s2: no screen = the auto-pick, a banner line)
        while (const auto c = picker_.AutoNow(now_ms)) {
            Chosen(*c);
            notices_.push_back("Trial of Courage: no pick screen in this game: took " + NameOf(c->id));
        }
    }
}

std::vector<std::string> Dev::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

void Dev::Notice(std::string line) {
    std::lock_guard lock(mutex_);
    notices_.push_back(std::move(line));
}

std::vector<std::string> Dev::TakeNotices() {
    std::lock_guard lock(mutex_);
    return std::exchange(notices_, {});
}

bool Dev::TakeHeapAsk() {
    std::lock_guard lock(mutex_);
    return life_.TakeHeapAsk();
}

CoopRogueScreens::State Dev::ScreenState() {
    std::lock_guard lock(mutex_);
    return life_.Now();
}

bool Dev::Busy() {
    std::lock_guard lock(mutex_);
    return picker_.Open() || picker_.Waiting() > 0 || life_.Now() != CoopRogueScreens::State::none;
}

// ---- the module's entry points ----

bool DevOn() {
    static const bool on = [] {
        const char* v = std::getenv("LICHII_COOP_ROGUE_DEV");
        return v != nullptr && std::string_view(v) == "1";
    }();
    return on;
}

Dev& TheDev() {
    static Dev dev;
    return dev;
}

bool OnChat(const std::string& text) {
    if (!DevOn()) return false;
    std::string_view line = text;
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
    if (!line.starts_with("/rogue") || (line.size() > 6 && line[6] != ' ' && line[6] != '\t')) return false;
    line.remove_prefix(6);
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    if (line == "pick") {
        TheDev().Request();
    } else {
        TheDev().Notice("Trial of Courage (dev): /rogue pick, or hold L + R + D-pad Up");
    }
    return true;
}

std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4], std::uint64_t now_ms) noexcept {
    if (!DevOn() || stick == nullptr) return buttons;
    try {
        return TheDev().OnPad(buttons, stick, now_ms);
    } catch (...) {
        return buttons;
    }
}

bool Step(nui::Game& game, std::uint64_t now_ms, std::string_view build, bool solo) {
    if (!DevOn()) return false;
    Dev& dev = TheDev();
    dev.Step(game, now_ms, build, solo);
    return dev.TakeHeapAsk();
}

}  // namespace CoopRoguePickUi
