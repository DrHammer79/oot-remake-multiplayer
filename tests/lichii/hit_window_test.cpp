// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-copies-0152 P7 (lichii/hook/coop_hit_window.h): who plays its own reaction, and where it goes meanwhile.
// The window itself is the boss table's: boss_native_test.cpp.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

#include "../../lichii/hook/coop_boss_bones.h"
#include "../../lichii/hook/coop_copy_gate.h"
#include "../../lichii/hook/coop_hit_window.h"

namespace {

using CoopHitWindow::Playing;
using CoopHitWindow::Recoil;
using CoopHitWindow::Vec3;

constexpr std::uint64_t kCopy = 0x5000;
constexpr Vec3 kPlace{10.0f, 0.0f, 0.0f};

}  // namespace

TEST_CASE("hit window: the list of copies in their own reaction holds each once and lets it go") {
    Playing p;
    CHECK_FALSE(p.Has(kCopy));
    CHECK_FALSE(p.Add(0));
    CHECK(p.Add(kCopy));
    CHECK(p.Add(kCopy));
    CHECK(p.Has(kCopy));
    CHECK_FALSE(p.Has(kCopy + 8));
    p.Remove(kCopy);
    CHECK_FALSE(p.Has(kCopy));
    for (std::uint64_t i = 1; i <= Playing::kMax; ++i) {
        CHECK(p.Add(i));
    }
    CHECK_FALSE(p.Add(kCopy));  // full: that one shows its owner's reaction, as before
    p.Keep({3});
    CHECK(p.Has(3));
    CHECK_FALSE(p.Has(4));
    CHECK(p.Add(kCopy));
}

TEST_CASE("hit window: the play gate lets a copy in its own reaction play, on every slot, and only that one") {
    CoopCopyGate::Table gate;
    const auto none = [](std::string_view, CoopCopyGate::Pass) { return false; };
    gate.Update({{0x9000, kCopy, CoopCopyGate::Pass::none, true}, {0x9100, kCopy + 8, CoopCopyGate::Pass::none, true}});
    CHECK(gate.Refuse(0x9000, 0, false, "SmallHit", none));
    CoopHitWindow::ThePlaying().Add(kCopy);
    CHECK_FALSE(gate.Refuse(0x9000, 0, false, "SmallHit", none));
    CHECK_FALSE(gate.Refuse(0x9000, 2, false, "Eye_Close", none));
    CHECK(gate.Refuse(0x9100, 0, false, "SmallHit", none));
    CoopHitWindow::ThePlaying().Remove(kCopy);
    CHECK(gate.Refuse(0x9000, 0, false, "Walk", none));
}

TEST_CASE("hit window: its own recoil is left alone up to half a metre, then held there") {
    Recoil r;
    // No hit: never touched.
    CHECK_FALSE(r.Step(kCopy, false, kPlace, std::nullopt, kPlace, std::nullopt, 0.0));
    auto p = r.Step(kCopy, true, kPlace, std::nullopt, Vec3{10.3f, 0.0f, 0.0f}, std::nullopt, 16.0);
    REQUIRE(p);
    CHECK(p->leave);
    p = r.Step(kCopy, true, kPlace, std::nullopt, Vec3{12.0f, 0.0f, 0.0f}, std::nullopt, 32.0);
    REQUIRE(p);
    CHECK_FALSE(p->leave);
    CHECK(p->position[0] == doctest::Approx(10.5f));
    // A place that cannot be read: as without a hit.
    CHECK_FALSE(r.Step(kCopy, true, kPlace, std::nullopt, std::nullopt, std::nullopt, 48.0));
}

TEST_CASE("hit window: after it the copy goes back with no jump, in at most 0.8 s, while its owner's walks on") {
    Recoil r;
    CHECK(r.Step(kCopy, true, kPlace, std::nullopt, Vec3{10.5f, 0.0f, 0.0f}, std::nullopt, 0.0));
    r.EndFrame();
    float last = 0.5f;
    float biggest = 0.0f;
    double ms = 16.0;
    for (; ms < 2000.0; ms += 16.0) {
        const Vec3 owner{10.0f + static_cast<float>(ms) / 1000.0f, 0.0f, 0.0f};  // 1 m a second
        const auto p = r.Step(kCopy, false, owner, std::nullopt, std::nullopt, std::nullopt, ms);
        r.EndFrame();
        if (!p) {
            break;
        }
        CHECK_FALSE(p->leave);
        const float off = p->position[0] - owner[0];
        CHECK(off <= last + 1e-4f);
        biggest = std::max(biggest, last - off);
        last = off;
    }
    CHECK(ms <= 16.0 + CoopHitWindow::kBackMs + 16.0);
    CHECK(last < 0.01f);
    CHECK(biggest < 0.02f);  // (0.5 m at once before)
}

TEST_CASE("hit window: a copy still far off when it is hit is not pulled in, and one that is gone is forgotten") {
    Recoil r;
    auto p = r.Step(kCopy, true, kPlace, std::nullopt, Vec3{13.0f, 0.0f, 0.0f}, std::nullopt, 0.0);
    REQUIRE(p);
    CHECK(p->leave);
    r.EndFrame();
    r.EndFrame();  // (a frame it was not asked about)
    CHECK_FALSE(r.Step(kCopy, false, kPlace, std::nullopt, kPlace, std::nullopt, 32.0));
}

TEST_CASE("hit window: the owner's bones come back over 0.2 s, and go in 0.1 s as ever") {
    CoopBossBones::Fade f;
    std::uint64_t t = 1'000'000;
    f.Step(true, t);
    CHECK(f.Step(true, t += 100'000) == doctest::Approx(1.0f));
    CHECK(f.Step(false, t += 50'000, CoopHitWindow::kBonesBackUs) == doctest::Approx(0.5f));
    CHECK(f.Step(false, t += 50'000, CoopHitWindow::kBonesBackUs) == doctest::Approx(0.0f));
    CHECK(f.Step(true, t += 100'000, CoopHitWindow::kBonesBackUs) == doctest::Approx(0.5f));
    CHECK(f.Step(true, t += 100'000, CoopHitWindow::kBonesBackUs) == doctest::Approx(1.0f));
}
