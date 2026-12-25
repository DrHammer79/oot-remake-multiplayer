// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game's own ray cast against the scene's ground (walls, floors, ceilings; no actors). The ray's layout, the
// addresses and the guards are from daurosk's commit f976c4397 (branch throw-wall-412), read again in the game's code.
//
// - main+0xe66730: bool (ray*, 0). It prepares the ray (slot 0x68), takes the physics lock, casts (slot 0x70 =
//   main+0x11fd820), fetches the hit's body (slot 0x78), gives the lock back and returns ray+0x20 & 1.
// - The ray as main+0xdf610-0xdf750 builds it on its stack (an actor's ground check, 2.5 m up to 2.5 m down): from +0x08,
//   to +0x14, then the answer: +0x20 hit, +0x24 the place, +0x30 the normal, +0x3c the fraction of the ray.
// - The layer mask 0x1a is 'HitOnlyGround' (main+0x3d3bf0 looks it up), the one that ground check uses.
// - The low six bits of ray+0x130 are the layer the ray itself is in. That ground check leaves the 0xe a new ray has, and
//   with it our cast never hit anything, with any mask (NEXT292, NEXT309). The game's casts that need the ground
//   (main+0x27164b8, +-0.5 m; main+0x2777678) make it 4 before they look the same mask up: with 4 the floor is hit.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace CoopGroundRay {

inline constexpr std::uint64_t kCast = 0xe66730;          // main+: bool (ray*, 0)
inline constexpr std::uint32_t kCastWord0 = 0x39446008;   // its first words: ldrb w8, [x0, #0x118]
inline constexpr std::uint32_t kCastWord1 = 0x37180608;   //                  tbnz w8, #3, (skip)
inline constexpr std::uint64_t kVtable = 0x497fba0;       // main+
inline constexpr std::uint64_t kSlotCast = 0x70;          // its cast slot ...
inline constexpr std::uint64_t kCastMethod = 0x11fd820;   // ... = main+
inline constexpr std::uint64_t kFilterVtable = 0x4c31470; // main+
inline constexpr std::uint64_t kPhysicsGot = 0x4c7df00;   // main+: holds main+kPhysics
inline constexpr std::uint64_t kPhysics = 0x4e87ff0;      // main+: the physics singleton's pointer
inline constexpr std::uint64_t kPhysicsWorld = 0xc0;      // singleton+: 0 before the physics is up
inline constexpr std::uint64_t kPhysicsTables = 0x18;     // singleton+
inline constexpr std::uint64_t kTablesMasks = 0x48;       // tables+: the layer masks, 8 bytes each
inline constexpr std::uint64_t kHitOnlyGround = 0x1a;
inline constexpr std::uint32_t kRayLayer = 4;            // main+0x27164b8 (not 0xe: that hits nothing)
inline constexpr std::uint64_t kMaskClear = 0xc000;       // main+0xdf714
inline constexpr std::size_t kBytes = 0x180;
inline constexpr std::size_t kHit = 0x20, kNormal = 0x30, kFraction = 0x3c;

using Point = std::array<float, 3>;

// The ray's bytes for guest address `at` (one word points into the ray itself).
inline std::array<std::uint8_t, kBytes> Image(std::uint64_t main, std::uint64_t at, const Point& from, const Point& to,
                                              std::uint64_t mask) {
    std::array<std::uint8_t, kBytes> b{};
    const auto put = [&b](std::size_t offset, const auto& v) { std::memcpy(b.data() + offset, &v, sizeof v); };
    put(0x00, main + kVtable);
    put(0x08, from);
    put(0x14, to);
    put(0x3c, std::uint32_t{0xbf800000});  // fraction -1, then ~0
    put(0x40, std::uint32_t{0xffffffff});
    put(0x60, at + 0x128);
    put(0x90, std::uint32_t{1});
    put(0x114, std::uint32_t{1});
    put(0x128, main + kFilterVtable);
    put(0x130, kRayLayer);
    put(0x138, mask & ~kMaskClear);
    put(0x140, std::uint64_t{0x07ffffffeeffffff});
    put(0x148, std::uint64_t{0x3fffff});
    put(0x150, std::uint64_t{0x07ffffffeeffffff});
    put(0x158, std::uint64_t{1});
    return b;
}

// Whether this game's code is the one read: its cast's first words, the ray's cast slot and the singleton's pointer.
template <class Guest>
bool Known(Guest& guest, std::uint64_t main) {
    std::array<std::uint32_t, 2> words{};
    std::uint64_t slot = 0, physics = 0;
    return main != 0 && guest.Read(main + kCast, words.data(), sizeof words) && words[0] == kCastWord0 &&
           words[1] == kCastWord1 && guest.Read(main + kVtable + kSlotCast, &slot, sizeof slot) &&
           slot == main + kCastMethod && guest.Read(main + kPhysicsGot, &physics, sizeof physics) &&
           physics == main + kPhysics;
}

// Writes the ray at guest `at`, ready for the cast; false: the physics is not up or not readable (no cast then).
template <class Guest>
bool Write(Guest& guest, std::uint64_t main, std::uint64_t at, const Point& from, const Point& to) {
    std::uint64_t physics = 0, world = 0, tables = 0, masks = 0, mask = 0;
    if (!guest.Read(main + kPhysics, &physics, sizeof physics) || physics == 0 ||
        !guest.Read(physics + kPhysicsWorld, &world, sizeof world) || world == 0 ||
        !guest.Read(physics + kPhysicsTables, &tables, sizeof tables) || tables == 0 ||
        !guest.Read(tables + kTablesMasks, &masks, sizeof masks) || masks == 0 ||
        !guest.Read(masks + kHitOnlyGround * 8, &mask, sizeof mask) || mask == 0) {
        return false;
    }
    const auto image = Image(main, at, from, to, mask);
    return guest.Write(at, image.data(), image.size());
}

}  // namespace CoopGroundRay
