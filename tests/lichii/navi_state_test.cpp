// Tests for design-navi-target phase 1 (lichii/hook/coop_navi_state.h): our Navi's look state read and sent, the
// others' kept and gone stale, the fairy calls planned, and the glow rule.
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "coop/protocol/codec.hpp"
#include "coop_fairy.h"
#include "coop_navi_state.h"

namespace {

namespace proto = coop::protocol;
using namespace CoopNaviState;

static_assert(States::kStaleMs == CoopFairy::NaviSamples::kStaleMs, "her state goes stale with her place");

// A flat fake of guest memory, byte by byte.
struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    template <typename T>
    void Put(std::uint64_t at, T v) {
        std::uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof(T));
        for (std::size_t i = 0; i < sizeof(T); ++i) bytes[at + i] = b[i];
    }
    void Text(std::uint64_t at, std::string_view s) {
        for (std::size_t i = 0; i < s.size(); ++i) bytes[at + i] = static_cast<std::uint8_t>(s[i]);
        bytes[at + s.size()] = 0;
    }
    bool Read(std::uint64_t at, void* out, std::size_t n) const {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(at + i);
            if (it == bytes.end()) return false;
            o[i] = it->second;
        }
        return true;
    }
    // A name entry at `entry` naming `name` (chars at `chars`).
    void Entry(std::uint64_t entry, std::uint64_t chars, std::string_view name) {
        Put<std::uint64_t>(entry + addr::kEntryName, chars);
        Put<std::int32_t>(entry + addr::kEntrySize, static_cast<std::int32_t>(name.size() + 1));
        Text(chars, name);
    }
};

}  // namespace

TEST_CASE("navi state: her values -> the state sent, a type past the game's enum is None") {
    std::array<std::optional<std::int32_t>, kProps> v{};
    CHECK(FromValues(v) == State{});
    v[kType] = proto::kNaviAttentionEnemy;
    v[kLockingOn] = 1;
    State s = FromValues(v);
    CHECK(s.type == proto::kNaviAttentionEnemy);
    CHECK(s.flags == proto::kNaviLockingOn);
    CHECK(ValueOf(s, kType) == 3);
    CHECK(ValueOf(s, kLockingOn) == 1);
    CHECK(ValueOf(s, kHidden) == 0);
    v[kType] = 5;
    v[kHidden] = 7;
    s = FromValues(v);
    CHECK(s.type == proto::kNaviAttentionNone);
    CHECK(s.flags == (proto::kNaviLockingOn | proto::kNaviHidden));
    v[kType] = -1;
    CHECK(FromValues(v).type == proto::kNaviAttentionNone);
}

TEST_CASE("navi state: FindIndex reads the property names as the game's lookup does (two tables)") {
    Memory m;
    const std::uint64_t xlink = 0x1000, first = 0x2000, second = 0x3000;
    m.Put<std::uint64_t>(xlink + addr::kNames, first);
    m.Put<std::uint64_t>(xlink + addr::kNames2, second);
    // First table: 3 names, the type at index 2 (a longer name sharing its start first).
    m.Put<std::int32_t>(first + addr::kNamesCount, 3);
    m.Put<std::uint64_t>(first + addr::kNamesEntries, 0x2100);
    const std::string longer = std::string(kPropNames[kType]) + "X";
    const std::vector<std::string> names{"Common", longer, std::string(kPropNames[kType])};
    for (std::size_t i = 0; i < names.size(); ++i) {
        m.Put<std::uint64_t>(0x2100 + 8 * i, 0x4000 + 0x100 * i);
        m.Entry(0x4000 + 0x100 * i, 0x4080 + 0x100 * i, names[i]);
    }
    // Second table: 2 names, locking on at its index 1 (= 3 + 1).
    m.Put<std::int32_t>(second + addr::kNames2Count, 2);
    m.Put<std::uint64_t>(second + addr::kNames2Entries, 0x3100);
    m.Put<std::uint64_t>(0x3100, 0x5000);
    m.Entry(0x5000, 0x5080, "Fairy");
    m.Put<std::uint64_t>(0x3108, 0x5100);
    m.Entry(0x5100, 0x5180, kPropNames[kLockingOn]);

    const auto read = [&m](std::uint64_t a, void* out, std::size_t n) { return m.Read(a, out, n); };
    CHECK(FindIndex(read, xlink, kPropNames[kType]) == std::optional<std::int32_t>{2});
    CHECK(FindIndex(read, xlink, kPropNames[kLockingOn]) == std::optional<std::int32_t>{4});
    CHECK_FALSE(FindIndex(read, xlink, kPropNames[kHidden]).has_value());
    CHECK_FALSE(FindIndex(read, 0x9000, kPropNames[kType]).has_value());  // unreadable
    // No first table: the second's indices from 0.
    m.Put<std::uint64_t>(xlink + addr::kNames, 0);
    CHECK(FindIndex(read, xlink, kPropNames[kLockingOn]) == std::optional<std::int32_t>{1});
}

TEST_CASE("navi state: Sender sends a change at once, else every 500 ms (33 ms while on a player)") {
    Sender s;
    State none;
    auto m = s.Tick(none, 1000);
    REQUIRE(m.has_value());
    CHECK(m->player_number == 0);
    CHECK(m->type == 0);
    CHECK_FALSE(s.Tick(none, 1100).has_value());
    CHECK_FALSE(s.Tick(none, 1499).has_value());
    CHECK(s.Tick(none, 1500).has_value());
    State locked{proto::kNaviAttentionEnemy, proto::kNaviLockingOn, 0, {}};
    m = s.Tick(locked, 1501);  // a change: at once
    REQUIRE(m.has_value());
    CHECK(m->type == proto::kNaviAttentionEnemy);
    CHECK(m->flags == proto::kNaviLockingOn);
    CHECK_FALSE(s.Tick(locked, 1600).has_value());
    CHECK(s.Tick(none, 1601).has_value());  // let go: at once
    State on_player{proto::kNaviAttentionEnemy, proto::kNaviLockingOn, 4, {0.0f, 1.5f, 0.0f}};
    REQUIRE(s.Tick(on_player, 1700).has_value());
    CHECK_FALSE(s.Tick(on_player, 1720).has_value());
    m = s.Tick(on_player, 1733);
    REQUIRE(m.has_value());
    CHECK(m->target == 4);
    CHECK(m->rel[1] == 1.5f);
    std::vector<std::uint8_t> bytes;
    CHECK(proto::encode(proto::Message{*m}, bytes) == proto::Error::none);
    s.Reset();
    CHECK(s.Tick(on_player, 1734).has_value());
}

TEST_CASE("navi state: States keeps each player's last, no target once stale, a player never heard not listed") {
    States st;
    proto::NaviState m{2, proto::kNaviAttentionEnemy, proto::kNaviLockingOn, 0, {}};
    CHECK(st.Receive(m, 1000));        // first: changed
    CHECK_FALSE(st.Receive(m, 1100));  // same: not
    auto fresh = st.Fresh(1200);
    REQUIRE(fresh.size() == 1);
    CHECK(fresh[2].type == proto::kNaviAttentionEnemy);
    CHECK(st.TypeOf(2, 1200) == proto::kNaviAttentionEnemy);
    CHECK(st.TypeOf(3, 1200) == 0);
    // Stale: still listed, as no target (her fairy is set back), and TypeOf says None.
    fresh = st.Fresh(1100 + States::kStaleMs);
    REQUIRE(fresh.count(2) == 1);
    CHECK(fresh[2] == State{});
    CHECK(st.TypeOf(2, 1100 + States::kStaleMs) == 0);
    CHECK(st.Receive(m, 1100 + States::kStaleMs + 1));  // back after stale: logged again
    m.player_number = 0;
    CHECK_FALSE(st.Receive(m, 2000));  // not relayed: ignored
    st.Forget(2);
    CHECK(st.Fresh(2000).empty());
}

TEST_CASE("navi state: Applier looks up each property once per fairy, then sets what changed, 2 calls a frame") {
    Applier a;
    const std::vector<Applier::Fairy> live{{2, 0xA000}, {3, 0xB000}};
    std::map<std::uint8_t, State> want;
    want[2] = State{proto::kNaviAttentionEnemy, proto::kNaviLockingOn, 0, {}};
    const Handle good0{5, 1}, good1{6, 3}, good2{7, 1};
    const std::array<Handle, kProps> handles{good0, good1, good2};

    // Frame 1: two lookups for P2; P3 has no state: nothing for it.
    a.Frame(live, want);
    for (int i = 0; i < 2; ++i) {
        auto s = a.Next();
        REQUIRE(s.has_value());
        CHECK(s->kind == Applier::Kind::lookup);
        CHECK(s->number == 2);
        CHECK(s->actor == 0xA000);
        CHECK(s->prop == static_cast<Prop>(i));
        a.Looked(*s, handles[i]);
    }
    CHECK_FALSE(a.Next().has_value());
    // Frame 2: the last lookup, then the type set.
    a.Frame(live, want);
    auto s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->kind == Applier::Kind::lookup);
    CHECK(s->prop == kHidden);
    a.Looked(*s, good2);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->kind == Applier::Kind::set);
    CHECK(s->prop == kType);
    CHECK(s->value == 3);
    CHECK(s->handle.index == 5);
    a.Set(*s);
    CHECK_FALSE(a.Next().has_value());
    // Frame 3: locking on 1, hidden 0 (the first set of each: the fairy's own value is not known).
    a.Frame(live, want);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->prop == kLockingOn);
    CHECK(s->value == 1);
    a.Set(*s);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->prop == kHidden);
    CHECK(s->value == 0);
    a.Set(*s);
    CHECK_FALSE(a.Next().has_value());
    // Nothing changed: no calls.
    a.Frame(live, want);
    CHECK_FALSE(a.Next().has_value());
    // She lets go (or the state went stale): type 0 and lock 0 set, nothing looked up again.
    want[2] = State{};
    a.Frame(live, want);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK((s->kind == Applier::Kind::set && s->prop == kType && s->value == 0));
    a.Set(*s);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK((s->kind == Applier::Kind::set && s->prop == kLockingOn && s->value == 0));
    a.Set(*s);
    CHECK_FALSE(a.Next().has_value());
    // A new fairy actor for P2 (a load): looked up and set again.
    a.Frame({{2, 0xC000}}, want);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->kind == Applier::Kind::lookup);
    CHECK(s->actor == 0xC000);
    // A step for the old actor answered late changes nothing.
    Applier::Step old{Applier::Kind::set, 2, 0xA000, kType, 3, good0};
    a.Set(old);
    CHECK(a.Next()->actor == 0xC000);
}

TEST_CASE("navi state: Applier skips a property the fairy's users do not use, and waits after a failed call") {
    Applier a;
    std::map<std::uint8_t, State> want;
    want[4] = State{proto::kNaviAttentionGimmick, 0, 0, {}};
    a.Frame({{4, 0xD000}}, want);
    auto s = a.Next();
    REQUIRE(s.has_value());
    a.Looked(*s, Handle{-1, 0});  // no such property: never set
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->prop == kLockingOn);
    a.Looked(*s, Handle{3, 0});  // found but used by neither user: the game's setter would do nothing
    a.Frame({{4, 0xD000}}, want);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->prop == kHidden);
    a.Failed(*s);
    CHECK_FALSE(a.Next().has_value());  // this frame: no more for her
    a.Frame({{4, 0xD000}}, want);
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->prop == kHidden);
    a.Looked(*s, Handle{9, 1});
    s = a.Next();
    REQUIRE(s.has_value());
    CHECK(s->kind == Applier::Kind::set);
    CHECK(s->prop == kHidden);  // type and lock are not usable: only hidden is set
    a.Set(*s);
    a.Frame({}, want);  // her fairy gone
    CHECK_FALSE(a.Next().has_value());
}

TEST_CASE("navi state: a fairy's glow steps aside while her player's Navi is on a target") {
    CHECK(FairyGlow(0x102030u, proto::kNaviAttentionNone) == std::optional<std::uint32_t>{0x102030u});
    CHECK_FALSE(FairyGlow(0x102030u, proto::kNaviAttentionEnemy).has_value());
    CHECK_FALSE(FairyGlow(0x102030u, proto::kNaviAttentionGimmick).has_value());
    CHECK_FALSE(FairyGlow(std::nullopt, proto::kNaviAttentionNone).has_value());
    // Our own Navi (OWNER 06:59, Q7): the same rule in a session only; solo the glow is kept whatever she shows.
    CHECK(OwnGlow(0x102030u, false, proto::kNaviAttentionEnemy) == std::optional<std::uint32_t>{0x102030u});
    CHECK(OwnGlow(0x102030u, true, proto::kNaviAttentionNone) == std::optional<std::uint32_t>{0x102030u});
    CHECK_FALSE(OwnGlow(0x102030u, true, proto::kNaviAttentionEnemy).has_value());
    CHECK_FALSE(OwnGlow(0x102030u, true, proto::kNaviAttentionAsEnemyGimmick).has_value());
    CHECK_FALSE(OwnGlow(std::nullopt, true, proto::kNaviAttentionNone).has_value());
}
