// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-trial-weapon-looks-0144 phase Q in the game (coop_weapon_look.h): our own Link's Deku Stick, its user and its
// state read here, the calls run by the Link-side rows' caller (coop_rogue_effects_link_game.cpp) in its block.
#include "coop_weapon_look.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>

#include "common/logging.h"
#include "coop_burn_look.h"
#include "coop_objects.h"
#include "coop_puppet.h"
#include "coop_puppet_sound.h"
#include "coop_pvp_native.h"

namespace CoopWeaponLookGame {
namespace {

namespace wl = CoopWeaponLook;
namespace sa = CoopPuppetSound::addr;

constexpr std::uint32_t kHandSlots = 8;          // the EquipmentUser's hand slots (coop_objects.cpp kHeldSlots)
constexpr std::uint32_t kActorStatePresent = 4;  // shown in the hand (a carried piece put away is 6: docs/puppet.md)
constexpr std::size_t kMaxNameBytes = 48;

struct State {
    wl::Look look;
    std::uint64_t base = 0;
    std::uint64_t main = 0;
    std::uint64_t user = 0;      // the piece's effect user of the pending call
    std::uint64_t accessor = 0;
    bool pending = false;
};
State g_state;  // (the calc thread only, under the Link-side caller's lock)
std::atomic<bool> g_busy{false};

void Say(const std::string& line) { LOG_INFO(Core, "coop: rogue: {}", line); }

template <typename T>
bool Read(CoopPuppet::Guest& guest, std::uint64_t at, T& out) {
    return at != 0 && guest.Read(at, &out, sizeof out);
}

std::string NameOf(CoopPuppet::Guest& guest, std::uint64_t actor) {
    std::uint64_t name_at = 0;
    std::array<char, kMaxNameBytes> text{};
    if (!Read(guest, actor + CoopPuppet::addr::kActorName, name_at) || name_at == 0 ||
        !guest.Read(name_at, text.data(), text.size())) {
        return {};
    }
    const std::size_t length = static_cast<std::size_t>(std::find(text.begin(), text.end(), '\0') - text.begin());
    return length == text.size() ? std::string{} : std::string(text.data(), length);
}

// Our Link's Deku Stick (by name, as the item rows' read: CoopPvpNative::WeaponOf), in whichever hand slot it is.
wl::Piece ReadStick(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t& user,
                    std::uint64_t& accessor) {
    wl::Piece p;
    user = accessor = 0;
    for (std::uint32_t slot = 0; slot < kHandSlots && p.actor == 0; ++slot) {
        const std::uint64_t piece = CoopObjects::HeldPiece(guest, link, slot);
        if (piece != 0 && CoopPvpNative::WeaponOf(NameOf(guest, piece)) == CoopPvpNative::kWeaponStick) p.actor = piece;
    }
    if (p.actor == 0) return p;
    std::uint32_t state = 0;
    p.drawn = Read(guest, p.actor + CoopPuppet::addr::kActorState, state) && state == kActorStatePresent;
    std::uint64_t parts = 0, xlink = 0, resource = 0;
    if (Read(guest, p.actor + sa::kActorParts, parts) && parts != 0 && Read(guest, parts + sa::kPartsXLink, xlink) &&
        xlink != 0 && Read(guest, xlink + sa::kXLinkEffectUser, user) && user != 0 &&
        Read(guest, user + sa::kUserResource, resource) && resource != 0 &&
        Read(guest, resource + sa::kResourceAccessor, accessor) && accessor != 0) {
        p.user = true;
    }
    p.real_fire = CoopBurnLook::RealFire(guest, p.actor, main);
    return p;
}

bool PutKey(CoopPuppet::Guest& guest, std::uint64_t base, std::string_view key) {
    std::array<char, kTextMax> text{};
    std::memcpy(text.data(), key.data(), std::min(key.size(), text.size() - 1));
    return guest.Write(base + kText, text.data(), text.size());
}

bool FreshHandle(CoopPuppet::Guest& guest, std::uint64_t at) {
    // As the AI nodes start theirs (coop_puppet_flame.cpp): u8 0xff, u16 0xffff at +2, the rest 0.
    std::array<std::uint8_t, kHandleSize> h{};
    h[0] = 0xff;
    h[2] = 0xff;
    h[3] = 0xff;
    return guest.Write(at, h.data(), h.size());
}

}  // namespace

bool Busy() { return g_busy.load(std::memory_order_acquire); }

bool Wanted(wl::Element stick) { return !wl::KeysFor(wl::Item::stick, stick).loop.empty() || Busy(); }

std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t base,
                                     wl::Element stick, std::uint64_t now_ms) {
    State& s = g_state;
    if (main == 0 || link == 0 || base == 0 || s.pending) return std::nullopt;
    s.main = main;
    s.base = base;
    std::uint64_t user = 0, accessor = 0;
    const wl::Piece p = ReadStick(guest, main, link, user, accessor);
    const std::optional<wl::Ask> ask = s.look.Next(wl::Item::stick, stick, p, now_ms, Say);
    g_busy.store(s.look.Busy(), std::memory_order_release);
    if (!ask) return std::nullopt;
    const std::uint64_t handle = base + kHandles + kHandleSize * static_cast<std::uint64_t>(ask->handle);
    CoopPuppet::Call c;
    switch (ask->op) {
    case wl::Op::find:
        if (!PutKey(guest, base, ask->key) || !FreshHandle(guest, handle)) break;
        c.function = main + wl::addr::kFindPlaying;
        c.x[0] = user;
        c.x[1] = handle;
        c.x[2] = base + kText;
        break;
    case wl::Op::search: {
        const std::uint64_t zero = 0;
        if (!PutKey(guest, base, ask->key) || !guest.Write(base + kAsset, &zero, sizeof zero)) break;
        c.function = main + wl::addr::kSearchAsset;
        c.x[0] = accessor;
        c.x[1] = base + kAsset;
        c.x[2] = base + kText;
        break;
    }
    case wl::Op::emit:
        if (!FreshHandle(guest, handle)) break;
        c.function = main + wl::addr::kEmit;
        c.x[0] = user;
        c.x[1] = base + kAsset;
        c.x[2] = handle;
        c.x[3] = 0;
        break;
    case wl::Op::kill:
        c.function = main + wl::addr::kKill;  // (our own emit's handle: never the real fire's event)
        c.x[0] = handle;
        break;
    case wl::Op::none: break;
    }
    if (c.function == 0 || (ask->op != wl::Op::kill && user == 0)) {
        s.look.Dropped();  // (a write failed or no user now: asked again next frame)
        return std::nullopt;
    }
    s.pending = true;
    return c;
}

void Finish(std::uint64_t result) {
    State& s = g_state;
    if (!s.pending) return;
    s.pending = false;
    s.look.Finish((result & 1) != 0, wl::Item::stick, Say);
    g_busy.store(s.look.Busy(), std::memory_order_release);
}

void Dropped() {
    State& s = g_state;
    if (!s.pending) return;
    s.pending = false;
    s.look.Dropped();
}

}  // namespace CoopWeaponLookGame
