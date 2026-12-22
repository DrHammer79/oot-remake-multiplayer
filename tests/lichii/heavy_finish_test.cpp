// SPDX-License-Identifier: GPL-3.0-or-later
#include <doctest/doctest.h>

#include "coop_boss_native.h"
#include "coop_heavy_finish.h"

using namespace CoopHeavyFinish;

TEST_CASE("heavy finish: the swing follows an attack that ended by itself, then he stands open") {
    Finish f;
    CHECK_FALSE(f.OnAsk(kAttackVerb, true, true, 100));
    CHECK_FALSE(f.OnAsk(kAttackVerb, false, true, 130));
    CHECK(f.OnAsk(40, true, true, 160));  // his AI goes on: held
    CHECK_FALSE(f.Due(165));
    REQUIRE(f.Due(166));
    f.Taken(166);
    CHECK_FALSE(f.Due(167));
    std::uint64_t step = 167;
    for (; step < 240; ++step) {
        f.Watch("WeaponAttack", static_cast<float>(step), step);
        CHECK(f.OnAsk(40, true, true, step));
    }
    const std::uint64_t last = step - 1;
    for (; step < last + kStillSteps + kOpeningSteps; ++step) {
        f.Watch("WeaponAttack", static_cast<float>(last), step);
        CHECK(f.OnAsk(40, true, true, step));
    }
    f.Watch("WeaponAttack", static_cast<float>(last), step);
    CHECK_FALSE(f.OnAsk(40, true, true, step));
}

TEST_CASE("heavy finish: none with the option off, after a hit, or after an attack that never ran") {
    Finish f;
    f.OnAsk(kAttackVerb, true, false, 100);
    CHECK_FALSE(f.OnAsk(40, true, false, 160));
    // A hit's reaction cut the attack.
    f.OnAsk(kAttackVerb, true, true, 200);
    CHECK_FALSE(f.OnAsk(130, true, true, 240));
    CHECK_FALSE(f.OnAsk(40, true, true, 260));
    // Refused: asked and left at once.
    f.OnAsk(kAttackVerb, true, true, 300);
    CHECK_FALSE(f.OnAsk(1, true, true, 305));
    // A hit in the swing itself ends it: nothing is held after.
    f.OnAsk(kAttackVerb, true, true, 400);
    CHECK(f.OnAsk(1, true, true, 440));
    f.Taken(446);
    CHECK_FALSE(f.OnAsk(130, true, true, 460));
    CHECK_FALSE(f.Holding());
    // Never taken, or its end never seen: let go.
    f.OnAsk(kAttackVerb, true, true, 500);
    CHECK(f.OnAsk(1, true, true, 540));
    CHECK_FALSE(f.Due(540 + kGapSteps + kAskSteps));
    CHECK_FALSE(f.Holding());
}

TEST_CASE("heavy finish: whose") {
    CHECK(Takes("Enemy_IronKnuckle_White"));
    CHECK_FALSE(Takes("Enemy_MiddleBoss_IronKnuckle_Nabooru"));
    CHECK_FALSE(Takes("Enemy_C_IronKnuckle_White"));
}

namespace {
namespace bn = CoopBossNative;

struct Memory : CoopPuppet::Guest {
    bool Read(std::uint64_t address, void* out, std::size_t size) override {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < size; ++i) {
            const auto it = bytes.find(address + i);
            o[i] = it == bytes.end() ? 0 : it->second;
        }
        return true;
    }
    bool Write(std::uint64_t address, const void* in, std::size_t size) override {
        const auto* b = static_cast<const std::uint8_t*>(in);
        for (std::size_t i = 0; i < size; ++i) {
            bytes[address + i] = b[i];
        }
        return true;
    }
    std::map<std::uint64_t, std::uint8_t> bytes;
};

constexpr std::uint64_t kMain = 0x80020000, kActor = 0x1000000, kBsa = 0x2000000, kBlock = 0x3000000;

bn::Request Ask(std::int32_t verb, float x) {
    coop::protocol::BossAction a;
    a.verb = verb;
    a.places[0] = coop::protocol::Vec3{x, 0.0f, 0.0f};
    return bn::RequestFromAction(a, std::uint64_t{0x4000000});
}

bn::Boss Knuckle(bn::Role role, float frame) {
    bn::Boss b{kActor, kBsa, role, "Enemy_IronKnuckle_White", 1};
    b.plain = true;
    b.animation = "WeaponAttack";
    b.animation_frame = frame;
    b.fight_changes = true;
    return b;
}
}  // namespace

TEST_CASE("heavy finish: the owner's table asks it once and sends it, a hand-over drops it") {
    bn::Table t;
    Memory g;
    t.SetOn(true, true);
    std::uint64_t answer = 0;
    const auto ask = [&](std::int32_t verb, bool start, float x) {
        return t.OnActionVerb(kBsa, Ask(verb, x), start, false, std::string{}, nullptr, &answer);
    };
    float frame = 0.0f;
    // One frame: the walk, then the caller; the calls it makes, answered. Returns the verb asked, if any.
    const auto step = [&]() -> std::optional<bn::BossAction> {
        t.Publish({Knuckle(bn::Role::owner, frame)});
        frame += 1.0f;
        std::optional<bn::BossAction> put;
        auto call = t.Step(g, false, 0, kMain);
        for (int i = 0; call && i < 8; ++i) {
            std::uint64_t result = 0;
            if (call->function == kMain + bn::addr::kMalloc) {
                result = kBlock;
            } else if (call->function == kMain + bn::addr::kRequestActionVerb) {
                bn::Request r{};
                g.Read(call->x[1], r.data(), r.size());
                put = bn::ActionFromRequest(r);
                CHECK_FALSE(t.OnActionVerb(call->x[0], r, call->x[2] != 0, true, std::string{}, nullptr, &answer));
            }
            call = t.Step(g, true, result, kMain);
        }
        return put;
    };
    step();
    CHECK_FALSE(ask(kAttackVerb, true, 1.0f));
    for (int i = 0; i < 40; ++i) {
        CHECK_FALSE(step());
        CHECK_FALSE(ask(kAttackVerb, false, 2.0f));
    }
    int puts = 0;
    for (int i = 0; i < 30; ++i) {
        CHECK(ask(40, true, 9.0f));
        CHECK(answer == bn::addr::kActionSlotBusy);
        if (const auto put = step()) {
            ++puts;
            CHECK(put->verb == kFinishVerb);
            REQUIRE(put->places[0]);
            CHECK((*put->places[0])[0] == 2.0f);  // where his attack last aimed
        }
    }
    CHECK(puts == 1);
    const auto sent = t.OwnerState(kActor);
    REQUIRE(sent);
    REQUIRE(sent->action);
    CHECK(sent->action->verb == kFinishVerb);
    // Another player's game runs him now, and then ours again: nothing is left of it.
    t.Publish({Knuckle(bn::Role::copy, frame)});
    t.Publish({Knuckle(bn::Role::owner, frame)});
    CHECK_FALSE(ask(40, true, 9.0f));
    CHECK(answer == bn::addr::kActionTaken);
}
