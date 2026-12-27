// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_dpad_game.h"

#include <mutex>
#include <string>

#include "common/logging.h"
#include "coop/host/game_flags.hpp"

namespace CoopDpad {
namespace {

namespace ds = CoopDpadSlots;

constexpr std::uint64_t kStaleMs = 500;    // no present frame for so long (a load): the pad is the game's
// The guide the game shows for Navi (0x57f52eb8.Navi, a saved Bool). Its player status screen opens Pa_GuideCross_00 each
// frame while this is set and closes it while not (main+0xa780fc: main+0xa76b10(guide 14 = Navi)): before it the HUD has
// no D-pad at all, whatever the save holds.
constexpr std::uint32_t kNaviGuideHash = 0x7be57cb0;
constexpr std::uint64_t kOwnedMs = 1000;   // the owned items are read again after this long

struct Shared {
    std::mutex mu;
    ds::Choices choices;
    ds::Pad pad;
    std::optional<Seen> seen;
    std::uint64_t owned_ms = 0, frame_ms = 0;
    bool play = false;
    std::string on_zr;
    std::string want;    // the pad step asks for this item
    std::string asked;   // and it was queued already (one queue entry per press)
};
Shared& TheShared() {
    static Shared s;
    return s;
}

std::uint32_t ZrFlag(std::size_t age) {
    static const std::uint32_t kFlags[2]{coop::host::flag_hash("PlayerStatus.AssignableItem.Child"),
                                         coop::host::flag_hash("PlayerStatus.AssignableItem.Adult")};
    return kFlags[age];
}
struct ItemHashes {
    std::array<std::uint32_t, ds::kItems.size()> value{}, flag{};
};
const ItemHashes& Hashes() {
    static const ItemHashes kHashes = [] {
        ItemHashes h;
        for (std::size_t i = 0; i < ds::kItems.size(); ++i) {
            h.value[i] = coop::host::flag_hash(std::string(ds::kItems[i].name));
            h.flag[i] = coop::host::flag_hash(std::string(ds::kItems[i].flag));
        }
        return h;
    }();
    return kHashes;
}

}  // namespace

void SetChoices(const ds::Choices& choices) {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    s.choices = choices;
}

bool Changed() {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    return s.choices != ds::Choices{};
}

void Frame(coop::host::WritableGameMemory* memory, bool play, std::optional<bool> adult, std::uint64_t now_ms) {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    s.frame_ms = now_ms;
    s.play = memory != nullptr && play && adult.has_value();
    if (memory == nullptr || !adult) {
        s.seen.reset();
        return;
    }
    const std::size_t age = *adult ? ds::kAdult : ds::kChild;
    const ItemHashes& hashes = Hashes();
    coop::host::GameFlags flags(*memory);
    if (!s.seen || s.seen->age != age || now_ms - s.owned_ms >= kOwnedMs) {
        Seen seen{age, 0};
        for (std::size_t i = 0; i < ds::kItems.size(); ++i) {
            if (flags.get_bool(hashes.flag[i]).value_or(false)) seen.owned |= 1ull << i;
        }
        seen.cross = flags.get_bool(kNaviGuideHash).value_or(true);
        s.seen = seen;
        s.owned_ms = now_ms;
    }
    if (s.choices == ds::Choices{}) return;   // (nothing changed: ZR is not even read)
    s.on_zr.clear();
    if (const auto on = flags.get_enum(ZrFlag(age))) {
        for (std::size_t i = 0; i < ds::kItems.size(); ++i) {
            if (hashes.value[i] == *on) s.on_zr = ds::kItems[i].name;
        }
    }
    if (s.want.empty()) {
        s.asked.clear();
    } else if (s.want != s.asked) {
        s.asked = s.want;
        const bool ok = coop::host::GameFlags::set_enum(*memory, ZrFlag(age), coop::host::flag_hash(s.want));
        LOG_INFO(Core, "coop: dpad: {} for ZR: {}", s.want, ok ? "asked" : "NOT asked");
    }
}

std::uint64_t OnPad(std::uint64_t buttons, std::uint64_t now_ms) {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    ds::In in;
    in.buttons = buttons;
    in.now_ms = now_ms;
    in.play = s.play && now_ms < s.frame_ms + kStaleMs;
    if (s.seen) {
        in.age = s.seen->age;
        in.owned = s.seen->owned;
    }
    in.on_zr = s.on_zr;
    ds::Out out = s.pad.Step(s.choices, in);
    s.want = std::move(out.want);
    return out.buttons;
}

std::optional<Seen> See() {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    return s.seen;
}

std::optional<Now> SeeNow() {
    Shared& s = TheShared();
    std::lock_guard lock(s.mu);
    if (!s.seen) return std::nullopt;
    return Now{s.choices, s.play && s.pad.with_l(), *s.seen};
}

}  // namespace CoopDpad
