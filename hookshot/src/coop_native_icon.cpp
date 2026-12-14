// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_native_icon.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace CoopNativeIcon {

namespace nui = CoopNativeUi;

std::uint64_t Make(nui::Game& game, std::uint64_t layout, std::uint64_t scratch) {
    if (layout == 0 || scratch == 0) return 0;
    const std::uint64_t name = scratch + kPaneNameAt, slot = scratch + kSlotAt;
    if (!game.Write(name, kPicturePane, std::strlen(kPicturePane) + 1) || !game.Write(slot, &name, sizeof name)) {
        return 0;
    }
    const auto obj = game.Call(game.At(addr::kNew), {8, addr::kObjBytes, 0, 0, 0});
    if (!obj || *obj == 0) return 0;
    // (the game's part make passes the heap it got, 0 when it used kNew, then 0, the name cap and 2)
    if (!game.CallWide(game.At(addr::kCtor), {*obj, layout, slot, 0, 0, addr::kNameCap, 2, 0})) return 0;
    const std::uint64_t vtable = game.At(addr::kVtable);
    std::uint8_t flags = 0;
    const std::uint32_t type = 0;
    if (!game.Write(*obj, &vtable, sizeof vtable) || !game.Read(*obj + addr::kFlags, &flags, sizeof flags)) return 0;
    flags |= 1;
    if (!game.Write(*obj + addr::kFlags, &flags, sizeof flags) || !game.Write(*obj + addr::kType, &type, sizeof type)) {
        return 0;
    }
    std::uint64_t pane = 0, holder = 0;
    if (!game.Read(*obj + addr::kPane, &pane, sizeof pane) || !game.Read(*obj + addr::kHolder, &holder, sizeof holder) ||
        pane == 0 || holder == 0) {
        return 0;
    }
    return *obj;
}

bool Set(nui::Game& game, std::uint64_t obj, std::string_view name, std::uint64_t scratch) {
    if (obj == 0 || scratch == 0) return false;
    const std::string text(name.substr(0, std::min<std::size_t>(name.size(), addr::kNameCap - 1)));
    const std::uint64_t at = scratch + kNameAt, slot = scratch + kSlotAt;
    if (!game.Write(at, text.c_str(), text.size() + 1) || !game.Write(slot, &at, sizeof at)) return false;
    return game.Call(game.At(addr::kSet), {obj, slot, 1, 0, 0}).has_value();
}

std::optional<std::uint32_t> LoadState(nui::Game& game, std::uint64_t obj) {
    std::uint32_t s = 0;
    if (obj == 0 || !game.Read(obj + addr::kLoadState, &s, sizeof s)) return std::nullopt;
    return s;
}

std::uint64_t Pane(nui::Game& game, std::uint64_t obj) {
    std::uint64_t p = 0;
    if (obj == 0 || !game.Read(obj + addr::kPane, &p, sizeof p)) return 0;
    return p;
}

}  // namespace CoopNativeIcon
