// SPDX-License-Identifier: GPL-3.0-or-later
// Each player's Navi glow colour on her halo (row 316, docs/puppet.md "Fairy"). Patch 0054 wraps xlink2's ELink user
// override (hos_coop_navi_glow.h, main+0x105f60); this is the module's side, header only so a unit test runs it.
//
// The halo is an effect (the vfx3 emitter set Npc_Navi_Wait_*), not a texture: the game tints an effect by the
// xlink2 event's override colour (event + 0xb8, bit 0 of the override bits), multiplied into the asset's Red/Green/
// Blue and the emitter set's colour at the emit and every frame (reports/navi-white-0121-2.md, read from main).
// Every frame the module lists the Navi ELink users it knows with their player's glow (Table::Set): our own Npc_Navi
// (solo too) and each puppet's fairy (Dm_Npc_Navi_Look<k>, CoopFairy::FairyActor). The wrap (Apply, phase 0, any
// game thread) finds the event's owner in that list and writes the glow into the override. Unset glow: no entry, the
// game's colour. A colour the game set itself (bit 0 already set) is kept.
//
// The halo is drawn additive: the tint can make it any hue and dimmer, never darker than what is behind it. A dark
// glow (the Dark preset's 2A1050) shows as a faint dim violet halo, not a black one.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace CoopNaviGlow {

namespace addr {
// The asset executor's event (SystemELink::allocAssetExecutor main+0xb02ca0 stores it at +0x18).
inline constexpr std::uint64_t kExecutorEvent = 0x18;
// The event's owner, the xlink2 user it was emitted on (searchAndEmit main+0x440798).
inline constexpr std::uint64_t kEventUser = 0x28;
// An actor's ELink user: [[[actor + kActorXLink] + kXLinkComponents] + kComponentsELinkUser] (docs/protocol.md
// LINK_EFFECT; the same user searchAndEmit gets as x0).
inline constexpr std::uint64_t kActorXLink = 0x270;
inline constexpr std::uint64_t kXLinkComponents = 0x68;
inline constexpr std::uint64_t kComponentsELinkUser = 0x70;
// The override bits: bit 0 the colour (three floats at x1), bit 1 the alpha (x1 + 0xc, left alone).
inline constexpr std::uint64_t kOverrideColour = 1;
}  // namespace addr

// Our own Navi and up to 16 players' fairies.
inline constexpr std::size_t kEntries = 17;

struct Entry {
    std::uint64_t user = 0;  // the ELink user (0: none)
    std::uint32_t rgb = 0;   // 0xRRGGBB
};

// The glow as the override's three floats (each channel / 255: the game's own colour params are 0..1 multipliers).
inline std::array<float, 3> Floats(std::uint32_t rgb) {
    return {static_cast<float>(rgb >> 16 & 0xFF) / 255.0f, static_cast<float>(rgb >> 8 & 0xFF) / 255.0f,
            static_cast<float>(rgb & 0xFF) / 255.0f};
}

// Set: the frame thread. Find: any thread (the wrap runs on the game's effect threads). A slot is cleared before its
// colour changes, so a reader never pairs a user with another user's colour.
class Table {
public:
    void Set(std::span<const Entry> entries) {
        for (std::size_t i = 0; i < kEntries; ++i) {
            const Entry e = i < entries.size() ? entries[i] : Entry{};
            if (users_[i].load(std::memory_order_relaxed) == e.user &&
                rgb_[i].load(std::memory_order_relaxed) == e.rgb) {
                continue;
            }
            users_[i].store(0, std::memory_order_release);
            rgb_[i].store(e.rgb, std::memory_order_release);
            users_[i].store(e.user, std::memory_order_release);
        }
    }
    std::optional<std::uint32_t> Find(std::uint64_t user) const {
        if (user == 0) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < kEntries; ++i) {
            if (users_[i].load(std::memory_order_acquire) == user) {
                const std::uint32_t rgb = rgb_[i].load(std::memory_order_acquire);
                if (users_[i].load(std::memory_order_acquire) == user) {
                    return rgb;
                }
            }
        }
        return std::nullopt;
    }
    bool Empty() const {
        for (const auto& u : users_) {
            if (u.load(std::memory_order_relaxed) != 0) {
                return false;
            }
        }
        return true;
    }

private:
    std::array<std::atomic<std::uint64_t>, kEntries> users_{};
    std::array<std::atomic<std::uint32_t>, kEntries> rgb_{};
};

// An actor's ELink user (0 when any step reads nothing). read(address, out, size) -> bool.
template <typename Read>
std::uint64_t UserOf(std::uint64_t actor, Read&& read) {
    std::uint64_t a = 0;
    if (actor == 0 || !read(actor + addr::kActorXLink, &a, sizeof a) || a == 0 ||
        !read(a + addr::kXLinkComponents, &a, sizeof a) || a == 0 ||
        !read(a + addr::kComponentsELinkUser, &a, sizeof a)) {
        return 0;
    }
    return a;
}

// The wrap's phase 0 (x: x0 the executor, x1 the event + 0xb8, x2 its override bits). True when it tinted: the glow's
// floats are at x1 and bit 0 of x2 is set. Nothing is touched for any other user, when the game set its own colour,
// or when a read fails. write(address, in, size) -> bool.
template <typename Read, typename Write>
bool Apply(const Table& table, std::uint64_t* x, Read&& read, Write&& write) {
    if (table.Empty() || x[0] == 0 || x[1] == 0 || (x[2] & addr::kOverrideColour) != 0) {
        return false;
    }
    std::uint64_t event = 0;
    std::uint64_t user = 0;
    if (!read(x[0] + addr::kExecutorEvent, &event, sizeof event) || event == 0 ||
        !read(event + addr::kEventUser, &user, sizeof user)) {
        return false;
    }
    const std::optional<std::uint32_t> rgb = table.Find(user);
    if (!rgb) {
        return false;
    }
    const std::array<float, 3> f = Floats(*rgb);
    if (!write(x[1], f.data(), sizeof f)) {
        return false;
    }
    x[2] |= addr::kOverrideColour;
    return true;
}

// The module's one table.
inline Table& TheTable() {
    static Table table;
    return table;
}

}  // namespace CoopNaviGlow
