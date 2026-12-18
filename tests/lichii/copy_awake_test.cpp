// SPDX-License-Identifier: GPL-3.0-or-later
// design-enemy-copy-awake-0145 phase 1: the hold rule (lichii/hook/coop_copy_awake.h), tests (a)-(k) of the design.
#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop_copy_awake.h"

using namespace CoopCopyAwake;

namespace {

constexpr std::uint8_t kSelf = 1;
constexpr std::uint64_t kWalkUs = 100'000;
constexpr std::string_view kScene = "Field";

// A copy of player 2's Tektite, 35 m away, asleep by the range reason only, in view.
Copy Tektite(std::uint64_t address = 0x1000, float metres = 35.0f) {
    Copy c;
    c.address = address;
    c.name = "Enemy_Tektite_Blue";
    c.owner = 2;
    c.plain = true;
    c.life = 10;
    c.move = "Wait";
    c.owner_place = Vec3{0.0f, 0.0f, metres};
    c.place = Vec3{0.0f, 0.0f, metres};
    c.state = kStateAsleep;
    c.mask = 1u << kRangeReason;
    c.in_view = true;
    c.metres = metres;
    return c;
}

bool Has(const std::vector<Line>& lines, Line::Kind kind, Why why = Why::none) {
    return std::any_of(lines.begin(), lines.end(), [&](const Line& l) {
        return l.kind == kind && (kind != Line::Kind::let_go || l.why == why);
    });
}

// Walks every kWalkUs from `t` up to (not past) `until`, each with `make(t)`'s copies; every line seen.
template <typename Make>
std::vector<Line> Walks(Rule& r, std::uint64_t& t, std::uint64_t until, Make make) {
    std::vector<Line> all;
    for (; t <= until; t += kWalkUs) {
        auto lines = r.Step(make(t), kSelf, kScene, t);
        all.insert(all.end(), lines.begin(), lines.end());
    }
    return all;
}

// A copy that is hit on every walk (fresh life evidence).
Copy Fought(std::uint64_t t, std::uint64_t address = 0x1000, float metres = 35.0f) {
    Copy c = Tektite(address, metres);
    c.life = 100 - static_cast<std::int32_t>(t / kWalkUs);
    return c;
}

// Held at the end of it: fought from t = 1 s for 0.5 s.
std::uint64_t HoldOne(Rule& r, std::uint64_t address = 0x1000) {
    std::uint64_t t = 1'000'000;
    Walks(r, t, 1'500'000, [&](std::uint64_t at) { return std::vector<Copy>{Fought(at, address)}; });
    REQUIRE(r.Held(address));
    return t;
}

}  // namespace

TEST_CASE("copy awake (a): a life drop 1 s ago, in view, 35 m: held after 0.3 s, said once") {
    Rule r;
    std::uint64_t t = 1'000'000;
    CHECK(r.Step({Tektite()}, kSelf, kScene, t).empty());  // first sighting: no evidence yet
    Copy hit = Tektite();
    hit.life = 9;
    t += kWalkUs;
    const std::uint64_t evidence = t;
    CHECK(r.Step({hit}, kSelf, kScene, t).empty());
    t += 2 * kWalkUs;  // 0.2 s: not yet
    CHECK(r.Step({hit}, kSelf, kScene, t).empty());
    CHECK_FALSE(r.Held(0x1000));
    t = evidence + kHoldInUs;
    const auto lines = r.Step({hit}, kSelf, kScene, t);
    REQUIRE(lines.size() == 1);
    CHECK(r.Held(0x1000));
    CHECK(Text(lines[0]) == "coop: awake: would hold 'Enemy_Tektite_Blue' of player 2 (life 0.3 s ago, 35 m, in view)");
    t += kWalkUs;
    CHECK(r.Step({hit}, kSelf, kScene, t).empty());  // (said once)
}

TEST_CASE("copy awake (b): evidence 4 s old: let go 2 s later, fight over") {
    Rule r;
    std::uint64_t t = HoldOne(r);
    const std::uint64_t last = t - kWalkUs;  // the last hit
    auto lines = Walks(r, t, last + kFightKeepUs, [](std::uint64_t) {
        Copy c = Tektite();
        c.life = 100 - static_cast<std::int32_t>(1'500'000 / kWalkUs);  // no more changes
        return std::vector<Copy>{c};
    });
    CHECK(lines.empty());
    CHECK(r.Held(0x1000));
    lines = Walks(r, t, last + kFightKeepUs + kHoldOutUs + 2 * kWalkUs, [](std::uint64_t) {
        Copy c = Tektite();
        c.life = 100 - static_cast<std::int32_t>(1'500'000 / kWalkUs);
        return std::vector<Copy>{c};
    });
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].why == Why::fight_over);
    CHECK_FALSE(r.Held(0x1000));
    CHECK(Text(lines[0]).starts_with("coop: awake: would let go 'Enemy_Tektite_Blue' of player 2 (fight over) after "));
}

TEST_CASE("copy awake (c): out of view 2 s: let go, back in view: held again") {
    Rule r;
    std::uint64_t t = HoldOne(r);
    const std::uint64_t away = t;
    auto lines = Walks(r, t, away + kHoldOutUs - kWalkUs, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.in_view = false;
        return std::vector<Copy>{c};
    });
    CHECK(lines.empty());
    lines = Walks(r, t, away + kHoldOutUs, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.in_view = false;
        return std::vector<Copy>{c};
    });
    REQUIRE(lines.size() == 1);
    CHECK(Has(lines, Line::Kind::let_go, Why::out_of_view));
    const std::uint64_t back = t;
    lines = Walks(r, t, back + kHoldInUs, [](std::uint64_t at) { return std::vector<Copy>{Fought(at)}; });
    CHECK(Has(lines, Line::Kind::hold));
    CHECK(r.Held(0x1000));
}

TEST_CASE("copy awake (d): 9 candidates: 6 held, form first, life next, nearest next, seats stay") {
    Rule r;
    std::uint64_t t = 1'000'000;
    // 1 form body (50 m, moves), 2 hit (45, 48 m), 6 moving only (10..15 m).
    const auto make = [](std::uint64_t at) {
        std::vector<Copy> v;
        const auto moving = [at](Copy c) {
            c.move = (at / kWalkUs) % 2 ? "Jump" : "Land";
            return c;
        };
        Copy form = moving(Tektite(0x100, 50.0f));
        form.plain = false;
        form.form = true;
        form.name = "CoopFormFoe_Tektite";
        v.push_back(form);
        v.push_back(Fought(at, 0x200, 45.0f));
        v.push_back(Fought(at, 0x201, 48.0f));
        for (std::uint64_t i = 0; i < 6; ++i) {
            v.push_back(moving(Tektite(0x300 + i, 10.0f + static_cast<float>(i))));
        }
        return v;
    };
    Walks(r, t, 1'000'000 + kWalkUs + kHoldInUs, make);
    CHECK(r.HeldCount() == kHoldCap);
    CHECK(r.Held(0x100));
    CHECK(r.Held(0x200));
    CHECK(r.Held(0x201));
    CHECK(r.Held(0x300));
    CHECK(r.Held(0x301));
    CHECK(r.Held(0x302));
    CHECK_FALSE(r.Held(0x303));
    CHECK_FALSE(r.Held(0x305));
    // A nearer, hit one comes: no swap, the seats stay.
    const auto more = [&make](std::uint64_t at) {
        auto v = make(at);
        v.push_back(Fought(at, 0x400, 5.0f));
        return v;
    };
    const std::uint64_t until = t + 2'000'000;
    const auto lines = Walks(r, t, until, more);
    CHECK_FALSE(Has(lines, Line::Kind::let_go, Why::cap));
    CHECK(std::none_of(lines.begin(), lines.end(), [](const Line& l) { return l.kind == Line::Kind::let_go; }));
    CHECK_FALSE(r.Held(0x400));
    CHECK(r.HeldCount() == kHoldCap);
    // The count after 60 s: held 6, the holds and the cap skips of the minute.
    const auto count = Walks(r, t, 1'000'000 + kCountUs, more);
    const auto c = std::find_if(count.begin(), count.end(), [](const Line& l) { return l.kind == Line::Kind::count; });
    REQUIRE(c != count.end());
    CHECK(Text(*c) == "coop: awake: held now 6 (cap 6), holds 6, cap skips 4");
}

TEST_CASE("copy awake (e): no copies, an empty list, our own enemies: nothing, no allocation") {
    Rule r;
    const auto none = r.Step({}, kSelf, "", 1'000'000);
    CHECK(none.empty());
    CHECK(none.capacity() == 0);
    CHECK(r.Tracked() == 0);
    std::uint64_t t = 1'000'000;
    const auto lines = Walks(r, t, 3'000'000, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.owner = kSelf;  // role owner
        return std::vector<Copy>{c};
    });
    CHECK(lines.empty());
    CHECK(r.Tracked() == 0);
    CHECK(r.HeldCount() == 0);
}

TEST_CASE("copy awake (f): a boss or a boss part is never held") {
    Rule r;
    std::uint64_t t = 1'000'000;
    const auto lines = Walks(r, t, 3'000'000, [](std::uint64_t at) {
        Copy boss = Fought(at, 0x1);
        boss.name = "Enemy_Boss_Goma";
        boss.plain = false;
        boss.boss = true;
        Copy part = Fought(at, 0x2);
        part.boss = true;  // (IsBossOrPart)
        return std::vector<Copy>{boss, part};
    });
    CHECK(lines.empty());
    CHECK(r.HeldCount() == 0);
    CHECK(r.Tracked() == 0);
}

TEST_CASE("copy awake (g): owner rests or its LOD animation: never held") {
    Rule r;
    std::uint64_t t = 1'000'000;
    const auto lines = Walks(r, t, 3'000'000, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.owner_rests = true;
        return std::vector<Copy>{c};
    });
    CHECK(lines.empty());
    CHECK_FALSE(r.Held(0x1000));
}

TEST_CASE("copy awake (h): another sleep reason in the mask: never held") {
    Rule r;
    std::uint64_t t = 1'000'000;
    const auto lines = Walks(r, t, 3'000'000, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.mask = (1u << kRangeReason) | (1u << 7);
        return std::vector<Copy>{c};
    });
    CHECK(lines.empty());
    CHECK_FALSE(r.Held(0x1000));
    // Awake (mask 0) is a candidate: held.
    Rule awake;
    t = 1'000'000;
    Walks(awake, t, 1'600'000, [](std::uint64_t at) {
        Copy c = Fought(at);
        c.state = kStateAwake;
        c.mask = 0;
        return std::vector<Copy>{c};
    });
    CHECK(awake.Held(0x1000));
}

TEST_CASE("copy awake (i): owner to another remote: stays, to us: let go the same step") {
    Rule r;
    std::uint64_t t = HoldOne(r);
    Copy c = Fought(t);
    c.owner = 3;
    CHECK(r.Step({c}, kSelf, kScene, t).empty());
    CHECK(r.Held(0x1000));
    t += kWalkUs;
    c = Fought(t);
    c.owner = kSelf;
    const auto lines = r.Step({c}, kSelf, kScene, t);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].why == Why::owner_now_us);
    CHECK(lines[0].owner == 3);
    CHECK_FALSE(r.Held(0x1000));
    // Gone from the walk, the owner unknown, a scene change: at once too.
    Rule g;
    t = HoldOne(g);
    CHECK(Has(g.Step({}, kSelf, kScene, t), Line::Kind::let_go, Why::gone));
    Rule u;
    t = HoldOne(u);
    c = Fought(t);
    c.owner = 0;
    CHECK(Has(u.Step({c}, kSelf, kScene, t), Line::Kind::let_go, Why::owner_unknown));
    Rule s;
    t = HoldOne(s);
    CHECK(Has(s.Step({Fought(t)}, kSelf, "Other", t), Line::Kind::let_go, Why::scene));
    CHECK_FALSE(s.Held(0x1000));
    Rule d;
    t = HoldOne(d);
    c = Fought(t);
    c.mask |= kDeleteAsked;
    CHECK(Has(d.Step({c}, kSelf, kScene, t), Line::Kind::let_go, Why::deleted));
}

TEST_CASE("copy awake (j): 3 m below its owner's place on 10 walks: let go, not held again for 30 s") {
    Rule r;
    std::uint64_t t = HoldOne(r);
    const auto low = [](std::uint64_t at) {
        Copy c = Fought(at);
        c.place[1] = (*c.owner_place)[1] - kFallM;
        return std::vector<Copy>{c};
    };
    const std::uint64_t first = t;
    auto lines = Walks(r, t, first + static_cast<std::uint64_t>(kFallWalks - 2) * kWalkUs, low);
    CHECK(lines.empty());
    lines = Walks(r, t, first + static_cast<std::uint64_t>(kFallWalks - 1) * kWalkUs, low);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].why == Why::fell);
    const std::uint64_t fell = t - kWalkUs;
    lines = Walks(r, t, fell + kFallBanUs - kWalkUs, [](std::uint64_t at) { return std::vector<Copy>{Fought(at)}; });
    CHECK_FALSE(Has(lines, Line::Kind::hold));
    lines = Walks(r, t, fell + kFallBanUs + kHoldInUs + kWalkUs,
                  [](std::uint64_t at) { return std::vector<Copy>{Fought(at)}; });
    CHECK(Has(lines, Line::Kind::hold));
}

TEST_CASE("copy awake (k): 61 m from our Link: never held, and the view test") {
    Rule r;
    std::uint64_t t = 1'000'000;
    const auto lines = Walks(r, t, 3'000'000, [](std::uint64_t at) { return std::vector<Copy>{Fought(at, 0x1000, 61.0f)}; });
    CHECK(lines.empty());
    CHECK_FALSE(r.Held(0x1000));
    // InView: identity-like projection looking down +z (w = z): ndc = x / z, y / z, 15 % margin, in front only.
    std::array<float, 16> m{};
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[14] = 1.0f;  // row 3: w = z
    CHECK(InView(m, {0.0f, 0.0f, 10.0f}));
    CHECK(InView(m, {11.4f, 0.0f, 10.0f}));
    CHECK_FALSE(InView(m, {11.6f, 0.0f, 10.0f}));
    CHECK_FALSE(InView(m, {0.0f, 0.0f, -10.0f}));
}
