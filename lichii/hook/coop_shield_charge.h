// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// shield-charge-cmd: the play-test bridge's `shieldcharge fire|ice [0|2|3]` (test only, coop_testinput.h). It writes
// the charge and element of our own Link's worn Mirror Shield (coop/host/mirror_shield.hpp: +0x300, +0x304), so a test
// needs one caught ball for a blast, not three. The values are written, the game's charge step main+0x2f49b20 is not
// called: it only moves one step per call and its object is reached through a component check that was not read.
//
// Elements: that step takes 0 and 1 only (read from main). The game sets them from bit 0 and bit 1 of the hit's element
// field; fire = 0 and ice = 1 is INFERRED from that order and not yet seen in a game. The check: a ball caught on an
// empty shield logs "element 9 -> N".

#include <cstdint>
#include <string>
#include <string_view>

#include "coop/host/mirror_shield.hpp"

namespace CoopShieldCharge {

inline constexpr std::uint32_t kElementFire = 0;
inline constexpr std::uint32_t kElementIce = 1;
inline constexpr std::uint32_t kElementNone = 9;  // the game's reset (main+0x2f49b80)

struct Result {
    bool ok = false;
    std::string text;  // ok: "<element> charge a -> b" (b read back); else why not
};

// `link`: our Link's actor (0: none). `step`: 0 (empties), 2 or 3 (the parser's). read/write(address, buf, size) -> bool.
template <typename Read, typename Write>
Result Set(const Read& read, const Write& write, std::uint64_t link, std::string_view element, std::uint32_t step) {
    namespace ms = coop::host::mirror_shield;
    if (link == 0) return {false, "no Link in play"};
    std::uint64_t parts = 0;
    if (!ms::read_u64(read, link + ms::kActorParts, parts)) return {false, "our Link could not be read"};
    const auto shield = ms::object_of_parts(read, parts);
    if (!shield) return {false, "our Link's shield could not be read"};
    if (*shield == 0) return {false, "no Mirror Shield worn"};
    std::uint32_t was = 0;
    if (!read(*shield + ms::kShieldCharge, &was, sizeof was)) return {false, "the shield's charge could not be read"};
    const std::uint32_t id = step == 0 ? kElementNone : element == "ice" ? kElementIce : kElementFire;
    std::uint32_t now = 0;
    if (!write(*shield + ms::kShieldElement, &id, sizeof id) || !write(*shield + ms::kShieldCharge, &step, sizeof step) ||
        !read(*shield + ms::kShieldCharge, &now, sizeof now)) {
        return {false, "the shield's charge could not be written"};
    }
    return {true, std::string(element) + " charge " + std::to_string(was) + " -> " + std::to_string(now)};
}

}  // namespace CoopShieldCharge
