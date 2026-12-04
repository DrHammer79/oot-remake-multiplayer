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
