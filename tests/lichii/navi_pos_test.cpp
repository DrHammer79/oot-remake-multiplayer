// Tests for design-fix-494 option C (lichii/hook/coop_navi_pos.h): while the game computes Navi's fly-to point for a
// slot that holds another player's body, the slot's affiliation byte reads Enemy (1); Player (3) is put back after.
// Our own Link, other targets, an empty snapshot and unreadable slots are never touched.
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <set>

#include "coop_navi_pos.h"

namespace {

using namespace CoopNaviPos;

// A flat fake of guest memory, byte by byte; `locked` addresses refuse writes.
struct PosMemory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    std::set<std::uint64_t> locked;
    int writes = 0;
    template <typename T>
    void Put(std::uint64_t at, T v) {
        std::uint8_t b[sizeof(T)];
        std::memcpy(b, &v, sizeof(T));
        for (std::size_t i = 0; i < sizeof(T); ++i) bytes[at + i] = b[i];
    }
    std::uint8_t Byte(std::uint64_t at) const { return bytes.at(at); }
    bool Read(std::uint64_t at, void* out, std::size_t n) const {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(at + i);
            if (it == bytes.end()) return false;
            o[i] = it->second;
        }
        return true;
    }
    bool Write(std::uint64_t at, const void* in, std::size_t n) {
        if (locked.count(at) != 0) return false;
        const auto* p = static_cast<const std::uint8_t*>(in);
        for (std::size_t i = 0; i < n; ++i) bytes[at + i] = p[i];
        ++writes;
        return true;
    }
};

constexpr std::uint64_t kSlot = 0x10000;
constexpr std::uint32_t kBody = 1185;  // another player's _Pvp copy (owner log P9)
constexpr std::uint32_t kOwn = 77;     // our own Link

void Slot(PosMemory& m, std::uint64_t slot, std::uint8_t kind, std::uint8_t affiliation, std::uint32_t id) {
    m.Put<std::uint8_t>(slot + addr::kSlotKind, kind);
    m.Put<std::uint8_t>(slot + addr::kSlotAffiliation, affiliation);
    m.Put<std::uint32_t>(slot + addr::kSlotActorId, id);
}

struct Fixture {
    PosMemory m;
    Bodies bodies;
    Held held;
    bool Enter(std::uint64_t slot) {
        return CoopNaviPos::Enter([this](std::uint64_t a, void* o, std::size_t n) { return m.Read(a, o, n); },
                                  [this](std::uint64_t a, const void* i, std::size_t n) { return m.Write(a, i, n); },
                                  slot, bodies, held);
    }
    bool Leave() {
        return CoopNaviPos::Leave([this](std::uint64_t a, void* o, std::size_t n) { return m.Read(a, o, n); },
                                  [this](std::uint64_t a, const void* i, std::size_t n) { return m.Write(a, i, n); },
                                  held);
    }
};

}  // namespace

TEST_CASE("navi pos: another player's body reads Enemy during the call, Player again after") {
    Fixture f;
    f.bodies.Publish({kBody, 1330}, kOwn);
    Slot(f.m, kSlot, kActorSlot, kPlayer, kBody);
    CHECK(f.Enter(kSlot));
    CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == kEnemy);
    CHECK(f.held.slot == kSlot);
    CHECK(f.held.id == kBody);
    CHECK(f.Leave());
    CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == kPlayer);
    CHECK(f.held.slot == 0);
    CHECK_FALSE(f.Leave());  // (nothing held: nothing more)
    CHECK(f.m.writes == 2);
}

TEST_CASE("navi pos: our own Link, other kinds, other affiliations and unknown ids are left alone") {
    SUBCASE("our own Link's id, even if listed") {
        Fixture f;
        f.bodies.Publish({kBody, kOwn}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, kOwn);
        CHECK_FALSE(f.Enter(kSlot));
        CHECK_FALSE(f.bodies.Has(kOwn));
    }
    SUBCASE("not an actor slot") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, 1, kPlayer, kBody);
        CHECK_FALSE(f.Enter(kSlot));
    }
    SUBCASE("affiliation not Player (a Foe body, an enemy)") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kEnemy, kBody);
        CHECK_FALSE(f.Enter(kSlot));
    }
    SUBCASE("an id that is no player's body") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, 999);
        CHECK_FALSE(f.Enter(kSlot));
    }
    SUBCASE("no id (-1)") {
        Fixture f;
        f.bodies.Publish({kBody, kNoId}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, kNoId);
        CHECK_FALSE(f.Enter(kSlot));
    }
}

TEST_CASE("navi pos: an empty snapshot (solo, PvP off), a null or unreadable slot, a refused write: nothing") {
    SUBCASE("empty snapshot") {
        Fixture f;
        Slot(f.m, kSlot, kActorSlot, kPlayer, kBody);
        CHECK(f.bodies.Empty());
        CHECK_FALSE(f.Enter(kSlot));
        f.bodies.Publish({kBody}, kOwn);
        f.bodies.Clear();
        CHECK_FALSE(f.Enter(kSlot));
    }
    SUBCASE("null slot") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        CHECK_FALSE(f.Enter(0));
    }
    SUBCASE("unreadable slot") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        CHECK_FALSE(f.Enter(kSlot));
        f.m.Put<std::uint8_t>(kSlot + addr::kSlotKind, kActorSlot);
        f.m.Put<std::uint8_t>(kSlot + addr::kSlotAffiliation, kPlayer);
        CHECK_FALSE(f.Enter(kSlot));  // (the id is unreadable)
    }
    SUBCASE("refused write") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, kBody);
        f.m.locked.insert(kSlot + addr::kSlotAffiliation);
        CHECK_FALSE(f.Enter(kSlot));
        CHECK(f.held.slot == 0);
        CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == kPlayer);
    }
}

TEST_CASE("navi pos: phase 1 restores only a byte that still reads Enemy, one slot held per thread") {
    SUBCASE("the game wrote another value meanwhile: it is theirs") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, kBody);
        REQUIRE(f.Enter(kSlot));
        f.m.Put<std::uint8_t>(kSlot + addr::kSlotAffiliation, 2);
        CHECK_FALSE(f.Leave());
        CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == 2);
        CHECK(f.held.slot == 0);
    }
    SUBCASE("a nested call while one is held changes nothing more") {
        Fixture f;
        f.bodies.Publish({kBody, 1330}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, kBody);
        Slot(f.m, kSlot + 0x130, kActorSlot, kPlayer, 1330);
        REQUIRE(f.Enter(kSlot));
        CHECK_FALSE(f.Enter(kSlot + 0x130));
        CHECK(f.m.Byte(kSlot + 0x130 + addr::kSlotAffiliation) == kPlayer);
        CHECK(f.Leave());
        CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == kPlayer);
    }
    SUBCASE("the same slot again (byte already Enemy) is not taken twice") {
        Fixture f;
        f.bodies.Publish({kBody}, kOwn);
        Slot(f.m, kSlot, kActorSlot, kEnemy, kBody);
        CHECK_FALSE(f.Enter(kSlot));
        CHECK_FALSE(f.Leave());
        CHECK(f.m.Byte(kSlot + addr::kSlotAffiliation) == kEnemy);
    }
}

TEST_CASE("navi pos: the snapshot keeps at most kMax ids and never our own Link") {
    Bodies b;
    std::vector<std::uint32_t> ids;
    for (std::uint32_t i = 1; i <= Bodies::kMax + 5; ++i) ids.push_back(i);
    b.Publish(ids, 3);
    CHECK(b.Has(1));
    CHECK_FALSE(b.Has(3));
    CHECK(b.Has(Bodies::kMax + 1));  // (3 skipped: one more fits)
    CHECK_FALSE(b.Has(Bodies::kMax + 2));
    b.Publish({}, kOwn);
    CHECK(b.Empty());
}

TEST_CASE("navi pos: only the held player's shown bodies are published (fix-owner5c-u4, owner5c symptom 6)") {
    // owner5c P1 log: P2's live body 872, its twin 871 and a parked one 1292 (500 m under the map); P3's 900.
    const std::vector<Candidate> bodies{{2, 872, false}, {2, 871, false}, {2, 1292, true}, {3, 900, false},
                                        {2, 872, false}, {2, kNoId, false}};
    SUBCASE("no held lock (her own pick, no ZL): nothing, the wrap leaves every slot alone") {
        CHECK(HeldBodyIds(0, bodies).empty());
        Fixture f;
        f.bodies.Publish(HeldBodyIds(0, bodies), kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, 872);
        CHECK_FALSE(f.Enter(kSlot));
        CHECK(f.m.writes == 0);
    }
    SUBCASE("ZL holds P2: P2's shown bodies once each, never the parked one, never P3's") {
        const auto ids = HeldBodyIds(2, bodies);
        CHECK(ids == std::vector<std::uint32_t>{872, 871});
        Fixture f;
        f.bodies.Publish(ids, kOwn);
        Slot(f.m, kSlot, kActorSlot, kPlayer, 1292);
        CHECK_FALSE(f.Enter(kSlot));  // the parked body: she is never sent 500 m down
        Slot(f.m, kSlot + 0x130, kActorSlot, kPlayer, 900);
        CHECK_FALSE(f.Enter(kSlot + 0x130));  // another player, not held
        Slot(f.m, kSlot + 0x260, kActorSlot, kPlayer, 872);
        CHECK(f.Enter(kSlot + 0x260));
        CHECK(f.Leave());
    }
    SUBCASE("a held player with only parked bodies: nothing") {
        CHECK(HeldBodyIds(2, {{2, 1292, true}}).empty());
    }
}

TEST_CASE("navi pos: the publish line comes once per change") {
    PublishLog log;
    CHECK_FALSE(log.Line(0, 0));  // solo / PvP off / no lock yet: quiet
    const auto held = log.Line(2, 2);
    REQUIRE(held);
    CHECK(*held == "coop: navi pos: bodies published for P2 (held): 2 body(ies), none parked");
    CHECK_FALSE(log.Line(2, 2));
    const auto none = log.Line(0, 0);
    REQUIRE(none);
    CHECK(*none == "coop: navi pos: bodies published: none (no held lock)");
    CHECK_FALSE(log.Line(0, 0));
    const auto empty = log.Line(3, 0);
    REQUIRE(empty);
    CHECK(empty->find("the held player has no shown body") != std::string::npos);
}
