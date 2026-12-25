// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_dpad_hud.h"

#include <algorithm>

#include "coop_form_swap_screen.h"   // (the game's pane calls)
#include "coop_native_icon.h"
#include "coop_rogue_pick_ui.h"      // (the icon part's set and its checked words)

namespace CoopDpadHud {

namespace ds = CoopDpadSlots;
namespace nui = CoopNativeUi;
namespace fsa = CoopFormSwapScreen::addr;
namespace part = CoopRoguePickUi::addr;
namespace {

constexpr std::array<const char*, ds::kDirCount> kPart{
    "Pa_GuideCross_00/Pa_Up_00/Pa_ReplaceIcon_00/", "Pa_GuideCross_00/Pa_Down_00/Pa_ReplaceIcon_00/",
    "Pa_GuideCross_00/Pa_ReplaceIcon_00/", ""};
// What the picture sits in, and the game can hide (its layout's IsHeadVisible, IsBootVisible, IsOcarinaVisible: the first
// of each; IsVisible: N_Item_00). Never the whole cross: that one is the game's to hide.
const std::array<std::vector<const char*>, ds::kDirCount> kParts{{
    {"Pa_GuideCross_00/N_Up_00", "Pa_GuideCross_00/Pa_Up_00", "Pa_GuideCross_00/Pa_Up_00/N_Item_00",
     "Pa_GuideCross_00/Pa_Up_00/Pa_ReplaceIcon_00"},
    {"Pa_GuideCross_00/N_Down_00", "Pa_GuideCross_00/Pa_Down_00", "Pa_GuideCross_00/Pa_Down_00/N_Item_00",
     "Pa_GuideCross_00/Pa_Down_00/Pa_ReplaceIcon_00"},
    {"Pa_GuideCross_00/N_Ocarina_00", "Pa_GuideCross_00/Pa_ReplaceIcon_00"},
    {}}};
constexpr int kSayAgainSteps = 60;   // the parts are logged again so long after the first opening
constexpr const char* kPicture = "P_ReplaceIcon_00";
constexpr const char* kShadow = "P_ReplaceIconSh_00";
constexpr const char* kPictureNode = "N_ReplaceIcon_00";
constexpr const char* kNaviPane = "Pa_GuideCross_00/N_Navi_00";

// The block: a part as the game's own part set reads it (0x40 bytes), a pane path, its out word, a name's pointer, a name.
constexpr std::uint64_t kPartAt = 0, kPathAt = 0x40, kPathCap = 0x80, kOutAt = 0xc0, kPtrAt = 0xc8, kTextAt = 0xd0;
constexpr std::uint64_t kNameCap = CoopNativeIcon::addr::kNameCap, kBlock = kTextAt + kNameCap;
constexpr int kMostIcons = 512;   // (a list that does not end is not walked on)

template <typename T>
bool ReadValue(nui::Game& game, std::uint64_t at, T& out) {
    return at != 0 && game.Read(at, &out, sizeof out);
}

}  // namespace

std::string IconOf(const ds::ItemRow& row) {
    constexpr std::string_view kGet = "IsGet.", kArrow = "IsGet.Pouch_Range_BowAndArrow_";
    if (row.flag.starts_with(kArrow)) return "Item_Arrow_" + std::string(row.flag.substr(kArrow.size()));
    return row.flag.starts_with(kGet) ? std::string(row.flag.substr(kGet.size())) : std::string("Item_Bottle");
}

Shows ShowsFor(const ds::Choices& choices, std::size_t age, bool with_l, std::uint64_t owned) {
    Shows out;
    for (std::size_t d = 0; d < ds::kDirCount; ++d) {
        const ds::Slot& s = choices.at[age][with_l ? ds::kWithL : ds::kPlain][d];
        Show& show = out[d];
        if (s.kind == static_cast<ds::Kind>(d)) continue;
        show.kind = Show::Kind::blank;
        if (s.kind == ds::Kind::mask || s.kind == ds::Kind::boots || s.kind == ds::Kind::ocarina) {
            if (d != ds::kRight) show = {Show::Kind::game, static_cast<std::size_t>(s.kind), {}};
        } else if (s.kind == ds::Kind::item) {
            const auto i = ds::ItemIndex(s.item);
            if (d != ds::kRight && i && (owned >> *i & 1) != 0) show = {Show::Kind::icon, 0, IconOf(ds::kItems[*i])};
        }
    }
    return out;
}

std::uint64_t Hud::Path(nui::Game& game, std::uint64_t layout, const std::string& path, std::uint64_t& holder) {
    holder = 0;
    const std::uint64_t none = 0;
    if (path.size() + 1 > kPathCap || !game.Write(block_ + kPathAt, path.c_str(), path.size() + 1) ||
        !game.Write(block_ + kOutAt, &none, sizeof none)) {
        return 0;
    }
    const auto name = game.Call(game.At(fsa::kPathFind), {block_ + kPathAt, layout, block_ + kOutAt, 0, 0});
    if (!name || *name == 0 || !ReadValue(game, block_ + kOutAt, holder) || holder == 0) return 0;
    const auto table = game.Call(game.At(fsa::kPaneTable), {holder + 0x40, 0, 0, 0, 0});
    if (!table || *table == 0) return 0;
    const auto pane = game.Call(game.At(fsa::kTablePane), {*table, *name, 0, 0, 0});
    return pane ? *pane : 0;
}

std::uint64_t Hud::IconOn(nui::Game& game, std::uint64_t holder, std::uint64_t pane) {
    std::uint64_t screen = 0, lists = 0;
    if (pane == 0 || !ReadValue(game, holder + addr::kLayoutScreen, screen) || screen == 0 ||
        !ReadValue(game, screen + addr::kIconLists, lists) || lists == 0) {
        return 0;
    }
    for (const std::uint64_t head : addr::kListHead) {
        std::uint64_t node = 0;
        if (!ReadValue(game, lists + head + 8, node)) continue;
        for (int n = 0; n < kMostIcons && node > addr::kNode && node != lists + head; ++n) {
            const std::uint64_t icon = node - addr::kNode;
            std::uint64_t vtable = 0, on = 0;
            if (!ReadValue(game, icon, vtable) || !ReadValue(game, icon + CoopNativeIcon::addr::kPane, on)) break;
            if (on == pane && vtable == game.At(CoopNativeIcon::addr::kVtable)) return icon;
            if (!ReadValue(game, node + 8, node)) break;
        }
    }
    return 0;
}

std::string Hud::NameOf(nui::Game& game, std::uint64_t icon) {
    std::uint64_t at = 0;
    std::array<char, kNameCap> text{};
    if (!ReadValue(game, icon + addr::kNameAt, at) || at == 0 || !game.Read(at, text.data(), text.size())) return {};
    return std::string(text.begin(), std::find(text.begin(), text.end(), '\0'));
}

// The game's own part set on a part that holds its two objects: the picture and "<name>_Sh", hidden until they are in.
void Hud::SetName(nui::Game& game, Dir& dir, const std::string& name) {
    if (dir.icon == 0 || dir.shadow == 0 || name.empty() || name.size() >= kNameCap) return;
    const std::uint64_t text = block_ + kTextAt;
    if (game.Write(block_ + kPartAt + part::kIconAt, &dir.icon, sizeof dir.icon) &&
        game.Write(block_ + kPartAt + part::kIconShadowAt, &dir.shadow, sizeof dir.shadow) &&
        game.Write(text, name.c_str(), name.size() + 1) && game.Write(block_ + kPtrAt, &text, sizeof text)) {
        game.Call(game.At(part::kIconPartSet), {block_ + kPartAt, block_ + kPtrAt, 1, 0, 0});
    }
}

// The game has no name for the direction: ours is taken off the objects, or it would be read as the game's own later. The
// game's set is not asked for an empty name (it would load a picture without one).
void Hud::ClearName(nui::Game& game, Dir& dir) {
    for (const std::uint64_t icon : {dir.icon, dir.shadow}) {
        std::uint64_t at = 0;
        const char none = '\0';
        if (ReadValue(game, icon != 0 ? icon + addr::kNameAt : 0, at) && at != 0) game.Write(at, &none, sizeof none);
    }
}

// Each frame while our picture is there: the game may hide them again.
void Hud::Open(nui::Game& game, Dir& dir) {
    std::string opened;
    for (Dir::Part& p : dir.parts) {
        std::uint8_t flags = 0;
        if (!ReadValue(game, p.pane != 0 ? p.pane + fsa::kPaneFlags : 0, flags) || (flags & 1) != 0) continue;
        game.Call(game.At(fsa::kSetVisible), {p.pane, 1, 0, 0, 0});
        p.opened = true;
        dir.closed_name = dir.game_name;
        opened += std::string(" ") + p.path;
    }
    if (dir.said == 0 && opened.empty()) return;
    if (dir.said == 0) lines_.push_back("dpad: HUD: the game had these hidden, shown for our picture:" + opened);
    if (dir.said > kSayAgainSteps || ++dir.said <= kSayAgainSteps) return;
    std::string now = "dpad: HUD: a little later (alpha):";
    for (const Dir::Part& p : dir.parts) {
        float alpha = -1.0f;
        ReadValue(game, p.pane != 0 ? p.pane + fsa::kPaneAlphaAll : 0, alpha);
        now += std::string(" ") + p.path + "=" + std::to_string(alpha);
    }
    lines_.push_back(now + (opened.empty() ? "; their own flags still shown" : "; the game hid again:" + opened));
}

void Hud::Close(nui::Game& game, Dir& dir) {
    for (Dir::Part& p : dir.parts) {
        // (another name since: the game has something to show there now)
        if (p.opened && dir.game_name == dir.closed_name) game.Call(game.At(fsa::kSetVisible), {p.pane, 0, 0, 0, 0});
        p.opened = false;
    }
}

void Hud::Hide(nui::Game& game, Dir& dir, bool hide) {
    if (dir.pane == 0 || (!hide && !dir.hidden)) return;
    if (hide) {   // (each frame: the game may show it again)
        std::uint8_t flags = 0;
        if (dir.hidden && ReadValue(game, dir.pane + fsa::kPaneFlags, flags) && (flags & 1) == 0) return;
    }
    game.Call(game.At(fsa::kSetVisible), {dir.pane, hide ? 0ull : 1ull, 0, 0, 0});
    dir.hidden = hide;
}

bool Hud::Find(nui::Game& game, std::uint64_t layout) {
    if (usable_ < 0) {
        usable_ = 1;
        for (const auto& [off, word] : part::kIconWords) {
            std::uint32_t w = 0;
            if (!ReadValue(game, game.At(off), w) || w != word) usable_ = 0;
        }
        if (usable_ == 0) lines_.push_back("dpad: HUD pictures off: the game's icon calls are not the checked words");
    }
    if (usable_ == 0) return false;
    if (block_ == 0) {
        const auto block = game.Call(game.At(nui::addr::kMalloc), {kBlock, 0, 0, 0, 0});
        const std::array<std::uint8_t, kBlock> zero{};
        if (!block || *block == 0 || !game.Write(*block, zero.data(), zero.size())) {
            usable_ = 0;
            lines_.push_back("dpad: HUD pictures off: the game gave no memory");
            return false;
        }
        block_ = *block;
    }
    std::string said = "dpad: HUD icons";
    for (std::size_t d = 0; d < ds::kDirCount; ++d) {
        Dir& dir = dirs_[d];
        std::uint64_t holder = 0;
        if (d == ds::kRight) {
            dir.pane = Path(game, layout, kNaviPane, holder);
            said += dir.pane != 0 ? " Navi" : " (no Navi)";
            continue;
        }
        const std::string at = kPart[d];
        const std::uint64_t picture = Path(game, layout, at + kPicture, holder);
        const Dir before = dir;
        dir.icon = IconOn(game, holder, picture);
        const std::uint64_t shadow = Path(game, layout, at + kShadow, holder);
        dir.shadow = IconOn(game, holder, shadow);
        dir.pane = Path(game, layout, at + kPictureNode, holder);
        dir.parts.clear();
        for (std::size_t i = 0; i < kParts[d].size(); ++i) {
            const std::uint64_t pane = Path(game, layout, kParts[d][i], holder);
            const bool opened = i < before.parts.size() && before.parts[i].pane == pane && before.parts[i].opened;
            dir.parts.push_back({kParts[d][i], pane, opened});
        }
        if (dir.icon != before.icon) dir.game_name.clear(), dir.ours.clear();   // (made again: the game's name is on it)
        said += dir.icon != 0 && dir.shadow != 0 ? " " + NameOf(game, dir.icon) : " (none)";
    }
    lines_.push_back(std::move(said));
    return true;
}

void Hud::Step(nui::Game& game, std::uint64_t layout, const Shows& shows, bool cross) {
    if (layout == 0) {   // (behind a menu, or gone: found again before the next call)
        stale_ = true;
        return;
    }
    if (layout != layout_) {   // (another screen: the old one's objects are never called again)
        dirs_ = {};
        layout_ = layout;
        stale_ = true;
    }
    if (shows == Shows{} &&
        std::none_of(dirs_.begin(), dirs_.end(), [](const Dir& d) {
            return d.hidden || !d.ours.empty() ||
                   std::any_of(d.parts.begin(), d.parts.end(), [](const Dir::Part& p) { return p.opened; });
        })) {
        return;
    }
    if (cross != cross_) {
        cross_ = cross;
        lines_.push_back(cross ? "dpad: HUD: the game shows its D-pad now"
                               : "dpad: HUD: the game shows no D-pad in this save yet (before Navi's guide): no picture is seen");
    }
    if (stale_) {
        if (!Find(game, layout)) return;
        stale_ = false;
    }
    for (Dir& dir : dirs_) {   // (a name that is not ours is the game's own, set since)
        if (dir.icon == 0) continue;
        const std::string now = NameOf(game, dir.icon);
        if (now == dir.ours) continue;
        dir.game_name = now;
        dir.ours.clear();
    }
    for (std::size_t d = 0; d < ds::kDirCount; ++d) {
        Dir& dir = dirs_[d];
        const Show& show = shows[d];
        std::string want;   // (empty: the game's own)
        if (show.kind == Show::Kind::icon) want = show.icon;
        if (show.kind == Show::Kind::game) want = dirs_[show.from].game_name;
        // (no picture to show there: hidden, never one that is not true)
        const bool own = show.kind == Show::Kind::own;
        // (the game's own, and it has none: its last picture was ours, so it stays hidden until the game names one)
        const bool none = own && dir.icon != 0 && dir.game_name.empty() && (dir.hidden || !dir.ours.empty());
        if (none && !dir.ours.empty()) {
            ClearName(game, dir);
            dir.ours.clear();
        }
        const bool blank = none || show.kind == Show::Kind::blank ||
                           (show.kind != Show::Kind::own && (want.empty() || dir.icon == 0 || dir.shadow == 0));
        if (!blank && want != dir.ours) {
            SetName(game, dir, want.empty() ? dir.game_name : want);
            dir.ours = want;
        }
        Hide(game, dir, blank);
        if (own || blank) Close(game, dir);
        else Open(game, dir);
    }
}

}  // namespace CoopDpadHud
