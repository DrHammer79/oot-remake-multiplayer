// SPDX-License-Identifier: GPL-3.0-or-later
// Row 11 G1 (lichii/hook/coop_native_guard.h): the remote native copies' component tables that Hookshot's patch 0053
// guard reads, so the game's contact and step-switch queries never take a copy for the player.
#include <doctest/doctest.h>

#include "coop_native_guard.h"
#include "hos_coop_native_guard.h"

TEST_CASE("native guard: one word per player 1-16, Hookshot's slot count") {
    CHECK(CoopNativeGuard::kSlots == static_cast<std::size_t>(HOS_COOP_NATIVE_GUARD_SLOTS));
    CoopNativeGuard::ClearAll();
    const std::uint64_t* words = CoopNativeGuard::Words();
    REQUIRE(words != nullptr);
    for (std::size_t i = 0; i < CoopNativeGuard::kSlots; ++i) CHECK(words[i] == 0);
}

TEST_CASE("native guard: a listed copy's table is a copy, nothing else is") {
    CoopNativeGuard::ClearAll();
    CHECK(CoopNativeGuard::Set(2, 0x1234560, 0x7777770));
    CHECK(CoopNativeGuard::Words()[1] == 0x1234560);
    CHECK(CoopNativeGuard::IsCopy(0x1234560));
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x7777770));  // our Link
    CHECK_FALSE(CoopNativeGuard::IsCopy(0));           // 0 never is (no table)
    CHECK(CoopNativeGuard::Set(16, 0x2000000, 0));
    CHECK(CoopNativeGuard::Words()[15] == 0x2000000);
    CoopNativeGuard::Clear(2);
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x1234560));
    CHECK(CoopNativeGuard::IsCopy(0x2000000));
    CoopNativeGuard::ClearAll();
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x2000000));
}

TEST_CASE("native guard: never our Link, never a 0 table, never a number outside 1-16") {
    CoopNativeGuard::ClearAll();
    CHECK(CoopNativeGuard::Set(3, 0x1000000, 0));
    // The copy's slot read as our own Link's table (a lookup that found the copy): cleared, not listed.
    CHECK_FALSE(CoopNativeGuard::Set(3, 0x5000000, 0x5000000));
    CHECK(CoopNativeGuard::Words()[2] == 0);
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x5000000));
    // A failed read (0): the old table goes too.
    CHECK(CoopNativeGuard::Set(3, 0x1000000, 0));
    CHECK_FALSE(CoopNativeGuard::Set(3, 0, 0));
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x1000000));
    CHECK_FALSE(CoopNativeGuard::Set(0, 0x3000000, 0));
    CHECK_FALSE(CoopNativeGuard::Set(17, 0x3000000, 0));
    CHECK_FALSE(CoopNativeGuard::IsCopy(0x3000000));
    CoopNativeGuard::Clear(0);   // nothing (no slot 0)
    CoopNativeGuard::Clear(17);  // nothing
    for (std::size_t i = 0; i < CoopNativeGuard::kSlots; ++i) CHECK(CoopNativeGuard::Words()[i] == 0);
}
