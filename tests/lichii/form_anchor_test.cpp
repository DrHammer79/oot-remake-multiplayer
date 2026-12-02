// Row 342 P-ANCHOR: our Link under the player's enemy form (coop_form_anchor.h).
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop_boss_native.h"
#include "coop_form_anchor.h"
#include "coop_puppet.h"

using namespace CoopFormAnchor;

TEST_CASE("form anchor: entity bodies off and back (the layer-mask node's rules)") {
    EntityOff off;
    const std::vector<EntityOff::Body> now{{0xa0, 0x7, true}, {0xb0, 0x3, false}, {0xc0, 0, true}};
    const auto calls = off.Off(now);
    REQUIRE(calls.size() == 1);  // unsettled (a change pending) and no-layer bodies left alone
    CHECK(calls[0] == EntityOff::Set{0xa0, 0});
    CHECK(off.Kept() == 1);
    // The game turned it on again with another mask: that newer mask is the one given back.
    CHECK(off.Off({{0xa0, 0x5, true}}).size() == 1);
    // Leaving: given back only to a body still listed and still at 0.
    const auto back = off.Back({{0xa0, 0, true}});
    REQUIRE(back.size() == 1);
    CHECK(back[0] == EntityOff::Set{0xa0, 0x5});
    CHECK(off.Kept() == 0);
    off.Off({{0xa0, 0x7, true}});
    CHECK(off.Back({{0xa0, 0x9, true}}).empty());  // the game set its own mask in between: kept as the game's
    off.Off({{0xa0, 0x7, true}});
    CHECK(off.Back({}).empty());  // the body went: never a call on it
}

TEST_CASE("form anchor: the controller's Free move state is asked, kept and given back") {
    using Do = MoveState::Do;
    MoveState m;
    CHECK(m.Step(true, std::nullopt) == Do::none);  // unread: nothing done
    CHECK(m.Step(true, addr::kStateGround) == Do::free);
    CHECK(m.Step(true, addr::kStateFree) == Do::none);
    CHECK(m.Step(true, 1) == Do::free);  // the game changed it back: asked again
    CHECK(m.Step(false, addr::kStateFree) == Do::back);
    CHECK(m.Step(false, addr::kStateFree) == Do::none);  // (once)
    // Free before our first ask: the game's own, never given back by us.
    CHECK(m.Step(true, addr::kStateFree) == Do::none);
    CHECK(m.Step(false, addr::kStateFree) == Do::none);
    // Ours but the game changed it itself before we left: left as the game set it.
    CHECK(m.Step(true, addr::kStateGround) == Do::free);
    CHECK(m.Step(false, 1) == Do::none);
}

TEST_CASE("form anchor: the fake node gives the Free node's functions our actor") {
    const std::uint64_t at = 0x9000, actor = 0x1234;
    const auto n = FakeNode::Build(at, actor);
    auto get = [&](std::uint64_t a) {
        std::uint64_t v = 0;
        REQUIRE(a >= at);
        REQUIRE(a - at + 8 <= n.size());
        std::memcpy(&v, n.data() + (a - at), 8);
        return v;
    };
    // [[[node+8]+8]+0x1f0] (main+0x2791100 / main+0x2791210)
    CHECK(get(get(get(at + 8) + 8) + addr::kNodeActor) == actor);
    // node+0x18 (u32) and node+0x1f (byte), written by the function, are inside the block and not on a pointer.
    CHECK(0x1f < 0x40);
}

namespace {
struct Mem final : CoopPuppet::Guest {
    std::map<std::uint64_t, std::uint8_t> bytes;  // unwritten bytes read as 0
    bool Read(std::uint64_t a, void* out, std::size_t n) override {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(a + i);
            o[i] = it == bytes.end() ? 0 : it->second;
        }
        return true;
    }
    bool Write(std::uint64_t a, const void* in, std::size_t n) override {
        const auto* p = static_cast<const std::uint8_t*>(in);
        for (std::size_t i = 0; i < n; ++i) {
            bytes[a + i] = p[i];
        }
        return true;
    }
    template <class T>
    void Put(std::uint64_t a, T v) {
        Write(a, &v, sizeof v);
    }
    template <class T>
    T Get(std::uint64_t a) {
        T v{};
        Read(a, &v, sizeof v);
        return v;
    }
};

constexpr std::uint64_t kMain = 0x7100000000ull;
constexpr std::uint64_t kLink = 0x1000, kForm = 0xf000;
constexpr std::uint64_t kEntity = 0xa000, kEntityPending = 0xb000, kSensor = 0xc000;
constexpr std::uint64_t kMachine = 0x8200, kValue = 0x7200, kBlock = 0x9000;

// Our Link as the game lays him out (coop_form_anchor.h addr): one group of two entity bodies (one with a change
// pending), one sensor body in the no-hit map, his controller on the ground.
void Lay(Mem& g) {
    g.Put<std::uint64_t>(kLink + CoopBossNative::addr::kActorComponents, 0x2000);
    g.Put<std::uint64_t>(0x2000 + addr::kComponentPhysics, 0x3000);
    g.Put<std::uint64_t>(0x3000 + addr::kPhysicsBodies, 0x4000);
    g.Put<std::int32_t>(0x4000 + addr::kEntityCount, 1);
    g.Put<std::uint64_t>(0x4000 + addr::kEntityList, 0x5000);
    g.Put<std::uint64_t>(0x5000, 0x5100);
    g.Put<std::uint64_t>(0x5108, 0x5200);
    g.Put<std::int32_t>(0x5210, 2);
    g.Put<std::uint64_t>(0x5218, 0x5300);
    g.Put<std::uint64_t>(0x5308, kEntity);
    g.Put<std::uint64_t>(0x5320, kEntityPending);
    g.Put<std::uint64_t>(kEntity + addr::kBodyMask, 0x7);
    g.Put<std::uint64_t>(kEntityPending + addr::kBodyMask, 0x3);
    g.Put<std::uint64_t>(kEntityPending + addr::kBodyPendingA, 1);
    g.Put<std::int32_t>(0x4000 + addr::kSensorCount, 1);
    g.Put<std::uint64_t>(0x4000 + addr::kSensorList, 0x6000);
    g.Put<std::uint64_t>(0x6000, 0x6100);
    g.Put<std::uint64_t>(0x6108, 0x6200);
    g.Put<std::int32_t>(0x6210, 1);
    g.Put<std::uint64_t>(0x6218, 0x6300);
    g.Put<std::uint64_t>(0x6308, kSensor);
    g.Put<std::uint64_t>(kSensor + addr::kBodyMask, 0xff);  // (a sensor: never touched)
    g.Put<std::uint64_t>(0x2000 + CoopBossNative::addr::kComponentNoHit, 0x7000);
    g.Put<std::uint64_t>(0x7000 + CoopBossNative::addr::kNoHitKeys, 0x7100);
    g.Put<std::uint64_t>(0x7000 + CoopBossNative::addr::kNoHitValues, kValue);
    g.Put<std::int32_t>(0x7000 + CoopBossNative::addr::kNoHitSlots, 1);
    g.Put<std::uint64_t>(0x7100, kSensor);
    g.Put<std::uint64_t>(0x4000 + addr::kCct, 0x8000);
    g.Put<std::uint64_t>(0x8000 + addr::kCctController, 0x8100);
    g.Put<std::uint64_t>(0x8100 + addr::kControllerStates, kMachine);
    g.Put<std::int32_t>(kMachine + addr::kStateNow, addr::kStateGround);
    g.Put<std::uint32_t>(kLink + 0x4ac, 0x00810001);
}

std::vector<CoopPuppet::Call> Frame(Mem& g, Anchor& a, std::uint64_t form, const std::array<float, 3>& at) {
    a.Begin(g, kMain, kLink, form, at);
    std::vector<CoopPuppet::Call> out;
    for (int i = 0; i < 32; ++i) {
        const auto c = a.Next(g);
        if (!c) {
            break;
        }
        out.push_back(*c);
        a.Answer(c->function == kMain + CoopBossNative::addr::kMalloc ? kBlock : 0);
    }
    return out;
}
}  // namespace

TEST_CASE("form anchor: a spell in a form, frame by frame") {
    Mem g;
    Lay(g);
    std::vector<std::string> said;
    Anchor a([&](const std::string& s) { said.push_back(s); });
    const std::array<float, 3> at{1.0f, 2.0f, 3.0f};

    // Frame 1: no-hit on the sensor, the settled entity body's layers off (the sensor body never), the node block,
    // Free, then Link on the form's place.
    auto calls = Frame(g, a, kForm, at);
    REQUIRE(calls.size() == 5);
    CHECK(calls[0].function == kMain + addr::kNoHitSetter);
    CHECK(calls[0].x[0] == kSensor);
    CHECK(calls[0].x[1] == 1);
    CHECK(calls[1].function == kMain + addr::kLayerMaskSetter);
    CHECK(calls[1].x[0] == kEntity);
    CHECK(calls[1].x[1] == 0);
    CHECK(calls[2].function == kMain + CoopBossNative::addr::kMalloc);
    CHECK(calls[2].x[0] == FakeNode::kSize);
    CHECK(calls[3].function == kMain + addr::kFreeEnter);
    CHECK(calls[3].x[0] == kBlock);
    CHECK(g.Get<std::uint64_t>(g.Get<std::uint64_t>(g.Get<std::uint64_t>(kBlock + 8) + 8) + addr::kNodeActor) ==
          kLink);
    CHECK(calls[4].function == kMain + CoopPuppet::addr::kSetMatrix);
    CHECK(calls[4].x[0] == kLink);
    CHECK(g.Get<float>(kLink + CoopPuppet::addr::kActorPosition + 4) == 2.0f);  // the form's height, nothing added
    CHECK((g.Get<std::uint32_t>(kLink + 0x4ac) & CoopEnemyForms::BodyHide::kBits) == 0u);
    CHECK(a.Hidden());

    // The game applied it all: frame 2 only puts Link on the form's place again.
    g.Put<std::uint64_t>(kEntity + addr::kBodyMask, 0);
    g.Put<std::int32_t>(kMachine + addr::kStateNow, addr::kStateFree);
    calls = Frame(g, a, kForm, {4.0f, 5.0f, 6.0f});
    REQUIRE(calls.size() == 1);
    CHECK(calls[0].function == kMain + CoopPuppet::addr::kSetMatrix);
    CHECK(g.Get<float>(kLink + CoopPuppet::addr::kActorPosition) == 4.0f);

    // The form went: everything of ours given back, Link not moved.
    calls = Frame(g, a, 0, {});
    REQUIRE(calls.size() == 3);
    CHECK(calls[0].function == kMain + addr::kNoHitSetter);
    CHECK(calls[0].x[1] == 0);
    CHECK(calls[1].function == kMain + addr::kLayerMaskSetter);
    CHECK(calls[1].x[0] == kEntity);
    CHECK(calls[1].x[1] == 0x7);
    CHECK(calls[2].function == kMain + addr::kFreeLeave);
    CHECK(calls[2].x[0] == kBlock);
    CHECK((g.Get<std::uint32_t>(kLink + 0x4ac) & CoopEnemyForms::BodyHide::kBits) == CoopEnemyForms::BodyHide::kBits);
    CHECK_FALSE(a.Hidden());
    CHECK(g.Get<std::uint32_t>(kValue) == 0u);

    // Plain Link afterwards: no call at all.
    g.Put<std::int32_t>(kMachine + addr::kStateNow, addr::kStateGround);
    CHECK(Frame(g, a, 0, {}).empty());
}

TEST_CASE("form anchor: Link gone or no game: never a call on his old bodies") {
    Mem g;
    Lay(g);
    Anchor a([](const std::string&) {});
    REQUIRE_FALSE(Frame(g, a, kForm, {}).empty());
    a.Begin(g, kMain, 0, kForm, {});
    CHECK_FALSE(a.Next(g));
    a.Begin(g, 0, kLink, kForm, {});
    CHECK_FALSE(a.Next(g));
    // Back with a Link (the same address, a new spell): nothing of ours on him, so leaving gives nothing back.
    a.Begin(g, kMain, kLink, 0, {});
    CHECK_FALSE(a.Next(g));
}
