// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-trial-weapon-looks-0144 phases Q + 2 in the game (coop_weapon_look.h): our own Link's Deku Stick and sword, their
// users and states read here, the calls run by the Link-side rows' caller (coop_rogue_effects_link_game.cpp) in its block.
// Phase 2: the drawn sword (any of the five sword actors) plays one key a lane (element, Edge, Powder) on its own user.
// Phase 4: every held piece of design 4.5 (hammer, shield, boomerang, hookshot, slingshot, the stick's pack keys).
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

// The looks, one a (piece, lane); their handles sit in this order in the block (two a look).
struct Slot {
    wl::Item item;
    wl::Lane lane;
};
constexpr std::array<Slot, kLooks> kSlots{{
    {wl::Item::stick, wl::Lane::element},  // (Q's flame or P4's frost)
    {wl::Item::sword, wl::Lane::element},
    {wl::Item::sword, wl::Lane::edge},
    {wl::Item::sword, wl::Lane::powder},
    {wl::Item::stick, wl::Lane::edge},
    {wl::Item::stick, wl::Lane::powder},
    {wl::Item::hammer, wl::Lane::element},
    {wl::Item::hammer, wl::Lane::edge},
    {wl::Item::hammer, wl::Lane::powder},
    {wl::Item::shield, wl::Lane::element},
    {wl::Item::boomerang, wl::Lane::element},
    {wl::Item::boomerang, wl::Lane::edge},
    {wl::Item::hookshot, wl::Lane::element},
    {wl::Item::hookshot, wl::Lane::powder},
    {wl::Item::slingshot, wl::Lane::element},
    {wl::Item::slingshot, wl::Lane::edge},
    {wl::Item::slingshot, wl::Lane::powder},
}};
// Every (piece, lane) a pack key can fill has its look (weapon_look_test checks PackKeys the same way).
constexpr bool SlotsCover() {
    for (const wl::Item family : {wl::Item::stick, wl::Item::sword, wl::Item::hammer, wl::Item::shield,
                                  wl::Item::boomerang, wl::Item::hookshot, wl::Item::slingshot}) {
        const std::uint8_t keys = wl::PackKeys(family);
        for (const wl::Lane lane : {wl::Lane::element, wl::Lane::edge, wl::Lane::powder}) {
            const std::uint8_t lane_keys = lane == wl::Lane::element ? (wl::kKeyFrost | wl::kKeyFlame | wl::kKeyStorm)
                                           : lane == wl::Lane::edge  ? wl::kKeyEdge
                                                                     : wl::kKeyPowder;
            const bool needed = (keys & lane_keys) != 0 || (family == wl::Item::stick && lane == wl::Lane::element);
            bool found = false;
            for (const Slot& s : kSlots) found = found || (s.item == family && s.lane == lane);
            if (needed != found) return false;
        }
    }
    return true;
}
static_assert(SlotsCover(), "kSlots: one look for each (piece, lane) a key can fill, and no other");

// The held pieces, in kPieces order.
constexpr std::array<wl::Item, 7> kPieces{wl::Item::stick,     wl::Item::sword,    wl::Item::hammer,   wl::Item::shield,
                                          wl::Item::boomerang, wl::Item::hookshot, wl::Item::slingshot};
constexpr std::size_t PieceIndex(wl::Item family) {
    for (std::size_t i = 0; i < kPieces.size(); ++i) {
        if (kPieces[i] == family) return i;
    }
    return kPieces.size();
}

// A piece read this frame with its effect user.
struct Held {
    wl::Piece piece;
    std::uint32_t weapon = CoopPvpNative::kWeaponNone;
    std::uint64_t user = 0;
    std::uint64_t accessor = 0;
};

struct State {
    std::array<wl::Look, kLooks> looks;
    std::size_t at = 0;          // the look of the pending call
    std::uint64_t base = 0;
    std::uint64_t main = 0;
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

bool IsSword(std::uint32_t weapon) {
    return weapon >= CoopPvpNative::kWeaponKokiri && weapon <= CoopPvpNative::kWeaponBroken;
}

// The item family of a hand-slot piece by its actor name (the game's names, docs/puppet.md "The other hand slots";
// their ELink users from ActorInfo: Weapon_Hammer -> Item_Hammer, Weapon_Boomerang -> Item_Boomerang,
// Weapon_Range_Longshot -> Weapon_Range_Hookshot). Our own copies keep the name in front (_Look, _Skin_, _Blade).
wl::Item FamilyOfPiece(std::string_view name, std::uint32_t weapon) {
    if (weapon == CoopPvpNative::kWeaponStick) return wl::Item::stick;
    if (IsSword(weapon)) return wl::Item::sword;
    if (weapon == CoopPvpNative::kWeaponHammer) return wl::Item::hammer;
    if (name.starts_with("Weapon_Shield_")) return wl::Item::shield;
    if (name.starts_with("Weapon_Boomerang")) return wl::Item::boomerang;
    if (name.starts_with("Weapon_Range_Hookshot") || name.starts_with("Weapon_Range_Longshot")) return wl::Item::hookshot;
    if (name.starts_with("Weapon_Range_SlingShot")) return wl::Item::slingshot;
    return wl::Item::none;
}

// Our Link's piece 'actor': drawn, its effect user, a real fire on it (the stick's chemistry only).
void ReadPiece(CoopPuppet::Guest& guest, std::uint64_t main, Held& r, bool stick) {
    wl::Piece& p = r.piece;
    std::uint32_t state = 0;
    p.drawn = Read(guest, p.actor + CoopPuppet::addr::kActorState, state) && state == kActorStatePresent;
    std::uint64_t parts = 0, xlink = 0, resource = 0;
    if (Read(guest, p.actor + sa::kActorParts, parts) && parts != 0 && Read(guest, parts + sa::kPartsXLink, xlink) &&
        xlink != 0 && Read(guest, xlink + sa::kXLinkEffectUser, r.user) && r.user != 0 &&
        Read(guest, r.user + sa::kUserResource, resource) && resource != 0 &&
        Read(guest, resource + sa::kResourceAccessor, r.accessor) && r.accessor != 0) {
        p.user = true;
    }
    p.real_fire = stick && CoopBurnLook::RealFire(guest, p.actor, main);
}

// Our Link's held pieces (by name, as the item rows' read: CoopPvpNative::WeaponOf), in whichever hand slot; only
// the pieces 'wanted' (bit per kPieces index) are read further.
using Pieces = std::array<Held, kPieces.size()>;
void ReadPieces(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, unsigned wanted, Pieces& out) {
    out = Pieces{};
    for (std::uint32_t slot = 0; slot < kHandSlots; ++slot) {
        const std::uint64_t piece = CoopObjects::HeldPiece(guest, link, slot);
        if (piece == 0) continue;
        const std::string name = NameOf(guest, piece);
        const std::uint32_t weapon = CoopPvpNative::WeaponOf(name);
        const std::size_t i = PieceIndex(FamilyOfPiece(name, weapon));
        if (i >= out.size() || out[i].piece.actor != 0) continue;
        out[i].piece.actor = piece;
        out[i].weapon = weapon;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i].piece.actor == 0) continue;
        if ((wanted >> i & 1u) == 0) {
            out[i] = Held{};  // (nothing wanted or playing on it: not read; a look left on it sees the piece gone)
            continue;
        }
        ReadPiece(guest, main, out[i], kPieces[i] == wl::Item::stick);
    }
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

bool Wanted(const wl::Wants& w) {
    for (const Slot& slot : kSlots) {
        if (!wl::KeysFor(slot.item, slot.lane, wl::PieceBits(w, slot.item, 0)).loop.empty()) return true;
    }
    return Busy();
}

namespace {
bool AnyBusy(const State& s) {
    return std::any_of(s.looks.begin(), s.looks.end(), [](const wl::Look& l) { return l.Busy(); });
}
}  // namespace

std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t base,
                                     const wl::Wants& wants, std::uint64_t now_ms) {
    State& s = g_state;
    if (main == 0 || link == 0 || base == 0 || s.pending) return std::nullopt;
    s.main = main;
    s.base = base;
    unsigned wanted = 0;  // the pieces a look may want or still plays on (the others are not read)
    for (std::size_t i = 0; i < kLooks; ++i) {
        const Slot& slot = kSlots[i];
        if (s.looks[i].Busy() || !wl::KeysFor(slot.item, slot.lane, wl::PieceBits(wants, slot.item, 0)).loop.empty()) {
            wanted |= 1u << PieceIndex(slot.item);
        }
    }
    Pieces pieces;
    ReadPieces(guest, main, link, wanted, pieces);
    std::optional<wl::Ask> ask;
    const Held* r = nullptr;
    for (std::size_t i = 0; i < kLooks && !ask; ++i) {
        const Slot& slot = kSlots[i];
        r = &pieces[PieceIndex(slot.item)];
        const std::uint8_t bits = wl::PieceBits(wants, slot.item, r->weapon);
        ask = s.looks[i].Next(slot.item, slot.lane, bits, r->piece, now_ms, Say);
        if (ask) s.at = i;
    }
    g_busy.store(AnyBusy(s), std::memory_order_release);
    if (!ask) return std::nullopt;
    const std::uint64_t user = r->user, accessor = r->accessor;
    const std::uint64_t handle =
        base + kHandles + kHandleSize * (2 * static_cast<std::uint64_t>(s.at) + static_cast<std::uint64_t>(ask->handle));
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
        c.function = main + wl::addr::kKill;  // (our own emit's handle: never the game's own event)
        c.x[0] = handle;
        break;
    case wl::Op::none: break;
    }
    if (c.function == 0 || (ask->op != wl::Op::kill && user == 0)) {
        s.looks[s.at].Dropped();  // (a write failed or no user now: asked again next frame)
        return std::nullopt;
    }
    s.pending = true;
    return c;
}

void Finish(std::uint64_t result) {
    State& s = g_state;
    if (!s.pending) return;
    s.pending = false;
    s.looks[s.at].Finish((result & 1) != 0, kSlots[s.at].item, Say);
    g_busy.store(AnyBusy(s), std::memory_order_release);
}

void Dropped() {
    State& s = g_state;
    if (!s.pending) return;
    s.pending = false;
    s.looks[s.at].Dropped();
}

}  // namespace CoopWeaponLookGame
