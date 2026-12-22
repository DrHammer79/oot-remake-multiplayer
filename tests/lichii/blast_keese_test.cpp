// The exploding Keese's fuse and its one bomb (lichii/hook/coop_blast_keese.h).
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <vector>

#include "coop_blast_keese.h"

namespace bk = CoopBlastKeese;

namespace {
constexpr std::uint64_t kBit = 1ull << 56;
constexpr std::uint64_t kActor = 0x9000;
const std::map<std::uint64_t, std::uint64_t> kNoneLive;
std::vector<bk::Keese> One(float nearest, bool on = true, bool ours = true) {
    return {{7, kActor, {1.0f, 2.0f, 3.0f}, nearest, on, ours}};
}
}  // namespace

TEST_CASE("blast keese: only the placed ones, by the game's own actor name") {
    CHECK(bk::Takes("Enemy_Keese", bk::kPlaced[0]));
    CHECK_FALSE(bk::Takes("Enemy_Keese", 1));
    CHECK_FALSE(bk::Takes("Enemy_Keese_Fire", bk::kPlaced[0]));
    CHECK_FALSE(bk::Takes("Enemy_C_KamikazeKeese", bk::kPlaced[0]));  // a seed's own
}

TEST_CASE("blast keese: lit near a player, flashes, then one bomb and never a second") {
    bk::Table t;
    CHECK(t.Walk(One(3.1f), kNoneLive, kBit, 1000).empty());
    CHECK_FALSE(t.Red(kActor));
    CHECK(t.Walk(One(3.0f), kNoneLive, kBit, 2000).empty());
    CHECK(t.Red(kActor));
    CHECK(t.Walk(One(9.0f), kNoneLive, kBit, 2100).empty());  // running does not put it out
    CHECK_FALSE(t.Red(kActor));
    t.Walk(One(9.0f), kNoneLive, kBit, 2200);
    CHECK(t.Red(kActor));
    CHECK(t.Walk(One(9.0f), kNoneLive, kBit, 2000 + bk::kFuseMs - 1).empty());
    auto out = t.Walk(One(9.0f), kNoneLive, kBit, 2000 + bk::kFuseMs);
    REQUIRE(out.size() == 1);
    CHECK((out[0].key >> 56) == 1);
    CHECK(out[0].at == bk::Vec3{1.0f, 2.0f, 3.0f});
    CHECK_FALSE(out[0].explode);
    const std::map<std::uint64_t, std::uint64_t> live{{out[0].key, 0xb000}};
    out = t.Walk(One(1.0f), live, kBit, 2900);
    REQUIRE(out.size() == 1);
    CHECK(out[0].explode);
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 3000).empty());  // it went off
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 9000).empty());  // the same Keese, still alive: no second one
}

TEST_CASE("blast keese: the option off, a kill or a hand-over during the fuse make no bomb") {
    bk::Table t;
    t.Walk(One(1.0f, false), kNoneLive, kBit, 1000);
    CHECK(t.Walk(One(1.0f, false), kNoneLive, kBit, 5000).empty());
    t.Walk(One(1.0f), kNoneLive, kBit, 6000);
    t.Walk({}, kNoneLive, kBit, 6100);  // dead, or another player's now
    CHECK_FALSE(t.Red(kActor));
    CHECK(t.Walk({}, kNoneLive, kBit, 8000).empty());
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 8100).empty());  // handed over: a whole fuse, with its warning
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 8200).empty());
    // A bomb asked for goes off though the Keese is gone, and one never made is let go.
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 8100 + bk::kFuseMs).size() == 1);
    CHECK(t.Walk({}, kNoneLive, kBit, 9000).size() == 1);
    CHECK(t.Walk({}, kNoneLive, kBit, 8100 + bk::kFuseMs + bk::kBlastWaitMs).empty());
}

TEST_CASE("blast keese: a copy flashes but makes no bomb, and ours after that it has a whole fuse again") {
    bk::Table t;
    t.Walk(One(1.0f, true, false), kNoneLive, kBit, 1000);
    CHECK(t.Red(kActor));
    CHECK(t.Walk(One(1.0f, true, false), kNoneLive, kBit, 1000 + bk::kFuseMs).empty());
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 3000).empty());
    CHECK(t.Red(kActor));
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 3000 + bk::kFuseMs - 1).empty());
    CHECK(t.Walk(One(1.0f), kNoneLive, kBit, 3000 + bk::kFuseMs).size() == 1);
}

TEST_CASE("blast keese: its fight starts before it can light and ends well away") {
    CHECK_FALSE(bk::InFight(false, 12.1f));
    CHECK(bk::InFight(false, 12.0f));
    CHECK(bk::InFight(true, 19.0f));
    CHECK_FALSE(bk::InFight(true, 20.1f));
}
