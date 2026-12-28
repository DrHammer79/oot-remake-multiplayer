// SPDX-FileCopyrightText: Copyright 2026 OoT Remake Multiplayer contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains: an ice arrow's freeze of a Villain's enemy form (coop_form_freeze.h).
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <optional>

#include "coop_form_freeze.h"

namespace {

using CoopFormFreeze::FormFreeze;
using CoopFormFreeze::HitResult;
using CoopFormFreeze::kFreezeMs;
using CoopFormFreeze::kNoFreezeMs;

class Memory : public CoopPuppet::Guest {
public:
    bool Read(std::uint64_t address, void* out, std::size_t size) override {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < size; ++i) {
            const auto it = bytes_.find(address + i);
            if (it == bytes_.end()) return false;
            o[i] = it->second;
        }
        return true;
    }
    bool Write(std::uint64_t address, const void* in, std::size_t size) override {
        const auto* p = static_cast<const std::uint8_t*>(in);
        for (std::size_t i = 0; i < size; ++i) bytes_[address + i] = p[i];
        return true;
    }
    template <typename T>
    void Put(std::uint64_t address, const T& value) {
        Write(address, &value, sizeof value);
    }
    template <typename T>
    T Get(std::uint64_t address) {
        T v{};
        REQUIRE(Read(address, &v, sizeof v));
        return v;
    }
    bool Fetch32(std::uint64_t address, std::uint32_t set, std::uint32_t clear, std::uint32_t* before) override {
        std::uint32_t v = 0;
        if (!Read(address, &v, sizeof v)) return false;
        if (before != nullptr) *before = v;
        Put<std::uint32_t>(address, (v & ~clear) | set);
        return true;
    }

private:
    std::map<std::uint64_t, std::uint8_t> bytes_;
};

constexpr std::uint64_t kForm = 0x80001000;
constexpr std::uint64_t kTable = 0x80010000;
constexpr std::uint64_t kCond = 0x80020000;
constexpr std::uint64_t kOwner = 0x80030000;
constexpr std::uint64_t kParam = 0x80040000;
constexpr std::uint32_t kFrozenBit = 1u << 1;
constexpr std::uint32_t kStunBit = 1u << 6;

// A form's actor whose own settings take (or not) Frozen and the stun.
void Body(Memory& m, bool frozen, bool stun) {
    m.Put<std::uint64_t>(kForm + CoopStatus::kActorComponents, kTable);
    m.Put<std::uint64_t>(kTable + CoopStatus::kConditionEntry, kCond);
    m.Put<std::uint32_t>(kCond + CoopStatus::kActive, 0);
    m.Put<std::uint32_t>(kCond + CoopStatus::kStartRequest, 0);
    m.Put<std::uint32_t>(kCond + CoopStatus::kHealRequest, 0);
    for (int t = 0; t < CoopStatus::kTypes; ++t) {
        m.Put<CoopStatus::Timer>(kCond + CoopStatus::kTimers + 8 * static_cast<std::uint64_t>(t), {65.0f, 0.0f});
    }
    m.Put<std::uint64_t>(kCond + CoopStatus::kParamOwner, kOwner);
    m.Put<std::uint64_t>(kOwner + CoopStatus::kParamOfOwner, kParam);
    for (const auto& b : CoopStatus::kTakeBytes) {
        m.Put<std::uint8_t>(kParam + b.flag, 1);
        m.Put<std::uint8_t>(kParam + b.value, (b.type == 1 && frozen) || (b.type == 6 && stun) ? 1 : 0);
    }
}
// The game's own update: takes the requests.
void Game(Memory& m) {
    auto active = m.Get<std::uint32_t>(kCond + CoopStatus::kActive);
    active |= m.Get<std::uint32_t>(kCond + CoopStatus::kStartRequest);
    active &= ~m.Get<std::uint32_t>(kCond + CoopStatus::kHealRequest);
    m.Put(kCond + CoopStatus::kActive, active);
    m.Put<std::uint32_t>(kCond + CoopStatus::kStartRequest, 0);
    m.Put<std::uint32_t>(kCond + CoopStatus::kHealRequest, 0);
}
std::uint32_t Active(Memory& m) { return m.Get<std::uint32_t>(kCond + CoopStatus::kActive); }

FormFreeze::Body Formed(std::int32_t life = 40, std::uint64_t actor = kForm, bool allowed = true) {
    return {allowed, actor, life, "Enemy_Test"};
}
const auto kAlive = [](std::uint64_t) { return true; };

// Frames of our step and the game's, one each 16 ms, up to `to`.
void Frames(FormFreeze& f, Memory& m, const FormFreeze::Body& b, std::uint64_t from, std::uint64_t to) {
    for (std::uint64_t t = from; t <= to; t += 16) {
        f.Run(m, b, kAlive, t);
        Game(m);
    }
}

}  // namespace

TEST_CASE("form freeze: an ice arrow holds the form its time with the game's own Frozen, then not again for a while") {
    Memory m;
    Body(m, true, true);
    FormFreeze f;
    CHECK(f.Hit(false, kForm, 1000) == HitResult::none);
    CHECK_FALSE(f.Held(1000));
    CHECK(f.Hit(true, kForm, 1000) == HitResult::started);
    const auto out = f.Run(m, Formed(), kAlive, 1000);
    CHECK_FALSE(out.flinch);
    Game(m);
    CHECK(Active(m) == kFrozenBit);
    Frames(f, m, Formed(), 1016, 1200);
    // The game's timer has our length (60 a second), written once.
    const auto t = m.Get<CoopStatus::Timer>(kCond + CoopStatus::kTimers + 8);
    CHECK(t.second == doctest::Approx((kFreezeMs - 16) * 0.06).epsilon(0.001));
    CHECK(t.total == t.second);
    Frames(f, m, Formed(), 1200, 1000 + kFreezeMs - 1);
    CHECK(f.Held(1000 + kFreezeMs - 1));
    CHECK(Active(m) == kFrozenBit);
    CHECK_FALSE(f.Held(1000 + kFreezeMs));  // by the clock alone, no Run needed
    Frames(f, m, Formed(), 1000 + kFreezeMs, 1000 + kFreezeMs + 100);
    CHECK(Active(m) == 0);
    CHECK(f.Hit(true, kForm, 1000 + kFreezeMs + kNoFreezeMs - 1) == HitResult::refused);
    CHECK_FALSE(f.Held(1000 + kFreezeMs + kNoFreezeMs - 1));
    CHECK(f.Hit(true, kForm, 1000 + kFreezeMs + kNoFreezeMs) == HitResult::started);
}

TEST_CASE("form freeze: a hit ends it, another ice arrow too, and the wait counts from there") {
    for (const bool ice : {false, true}) {
        CAPTURE(ice);
        Memory m;
        Body(m, true, true);
        FormFreeze f;
        REQUIRE(f.Hit(true, kForm, 1000) == HitResult::started);
        Frames(f, m, Formed(), 1000, 1500);
        CHECK(f.Hit(ice, kForm, 1500) == HitResult::ended);
        CHECK_FALSE(f.Held(1500));
        Frames(f, m, Formed(), 1516, 1600);
        CHECK(Active(m) == 0);
        CHECK(f.Hit(true, kForm, 1500 + kNoFreezeMs - 1) == HitResult::refused);
        CHECK(f.Hit(true, kForm, 1500 + kNoFreezeMs) == HitResult::started);
    }
}

TEST_CASE("form freeze: the arrow's own late damage keeps it, a later life drop from anything ends it") {
    Memory m;
    Body(m, true, true);
    FormFreeze f;
    REQUIRE(f.Hit(true, kForm, 1000) == HitResult::started);
    Frames(f, m, Formed(40), 1000, 1050);
    Frames(f, m, Formed(36), 1060, 1500);  // the arrow's heart
    CHECK(f.Held(1500));
    Frames(f, m, Formed(32), 1510, 1600);
    CHECK_FALSE(f.Held(1600));
    CHECK(Active(m) == 0);
}

TEST_CASE("form freeze: the form's end, its death and the mode going off end it") {
    const FormFreeze::Body ends[] = {
        Formed(40, 0), Formed(40, kForm + 0x5000), Formed(0), Formed(40, kForm, false)};
    for (const auto& b : ends) {
        CAPTURE(b.actor);
        Memory m;
        Body(m, true, true);
        FormFreeze f;
        REQUIRE(f.Hit(true, kForm, 1000) == HitResult::started);
        Frames(f, m, Formed(), 1000, 1100);
        REQUIRE(Active(m) == kFrozenBit);
        Frames(f, m, b, 1116, 1200);
        CHECK_FALSE(f.Held(1200));
        CHECK(Active(m) == 0);  // healed on the actor it was put on
    }
    // The actor is gone (a map change): nothing is written to it.
    Memory m;
    Body(m, true, true);
    FormFreeze f;
    REQUIRE(f.Hit(true, kForm, 1000) == HitResult::started);
    Frames(f, m, Formed(), 1000, 1100);
    f.Run(m, Formed(40, 0), [](std::uint64_t) { return false; }, 1116);
    CHECK_FALSE(f.Held(1116));
    CHECK(m.Get<std::uint32_t>(kCond + CoopStatus::kHealRequest) == 0);
}

TEST_CASE("form freeze: ended by a frame whose clock was read just before the hit, the log says 0 ms") {
    Memory m;
    Body(m, true, true);
    FormFreeze f;
    REQUIRE(f.Hit(true, kForm, 1010) == HitResult::started);
    const auto out = f.Run(m, Formed(40, kForm, false), kAlive, 1000);
    CHECK_FALSE(f.Held(1010));
    REQUIRE(out.lines.size() == 1);
    CHECK(out.lines[0] == "form freeze: over after 0 ms (the mode is off)");
}

TEST_CASE("form freeze: an enemy that takes no Frozen gets the game's stun, one that takes neither is held and flinches") {
    Memory m;
    Body(m, false, true);
    FormFreeze f;
    REQUIRE(f.Hit(true, kForm, 1000) == HitResult::started);
    CHECK_FALSE(f.Run(m, Formed(), kAlive, 1000).flinch);
    Game(m);
    CHECK(Active(m) == kStunBit);

    Memory none;
    Body(none, false, false);
    FormFreeze g;
    REQUIRE(g.Hit(true, kForm, 1000) == HitResult::started);
    CHECK(g.Run(none, Formed(), kAlive, 1000).flinch);
    CHECK_FALSE(g.Run(none, Formed(), kAlive, 1016).flinch);  // once
    Game(none);
    CHECK(Active(none) == 0);
    CHECK(g.Held(1000 + kFreezeMs - 1));
    CHECK_FALSE(g.Held(1000 + kFreezeMs));
}
