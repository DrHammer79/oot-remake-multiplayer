// SPDX-License-Identifier: GPL-3.0-or-later
// twinrova-beam-both: a beam a player's Mirror Shield sends back, shown in every game (coop_shield_shots.h).
#include <doctest/doctest.h>

#include <array>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "coop/host/mirror_shield.hpp"
#include "coop_shield_shots.h"
#include "coop_shot_reflect.h"

using namespace CoopShieldShots;
using CoopBossShooter::Kind;
namespace ms = coop::host::mirror_shield;
namespace sa = CoopBossShooter::addr;
namespace ra = CoopShotReflect::addr;

namespace {

constexpr std::uint64_t kMain = 0x8000000;
constexpr std::uint64_t kParams = 0x2000000;  // the shield's own node's params
constexpr std::uint64_t kNameText = 0x2100000;
constexpr std::uint64_t kBlock = 0x3000000;     // the table's
constexpr std::uint64_t kAimBlock = 0x3100000;  // ours
constexpr std::uint64_t kShootClass = 0x4981588;  // main+: OneShotShooterShoot's vtable (class 1)
constexpr std::uint32_t kKey = 0x394d0ee1;      // the reflected beam's key
constexpr std::array<float, 3> kAim{4.0f, 5.0f, 6.0f};

class FakeGuest : public CoopPuppet::Guest {
public:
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
    template <typename T>
    void Put(std::uint64_t address, T value) {
        Write(address, &value, sizeof value);
    }
    template <typename T>
    T Get(std::uint64_t address) {
        T v{};
        Read(address, &v, sizeof v);
        return v;
    }
    std::map<std::uint64_t, std::uint8_t> bytes;
};

// A Link (one per 0x100000) that wears a Mirror Shield whose shooter has one key with two records.
struct Body {
    std::uint64_t link;
    std::uint64_t Shield() const { return link + 0x20000; }
    std::uint64_t Shooter() const { return link + 0x40000; }
    std::uint64_t Record(int i) const { return link + 0x60000 + static_cast<std::uint64_t>(i) * ra::kRecordSize; }
    std::uint64_t Shot(int i) const { return link + 0x70000 + static_cast<std::uint64_t>(i) * 0x1000; }
    std::uint64_t Set(int i) const { return Shot(i) + 0x800; }
    void Make(FakeGuest& g) const {
        const std::uint64_t equipment = link + 0x10000, holder = link + 0x18000, map = link + 0x50000;
        g.Put<std::uint64_t>(link + ms::kActorParts, link + 0x1000);
        g.Put<std::uint64_t>(link + 0x1000 + ms::kPartsEquipmentUser, equipment);
        const std::uint64_t slot = equipment + ms::kEquipSlots + ms::kSlotStride * ms::kShieldSlot;
        g.Put<std::uint64_t>(slot + ms::kLinkHolder, holder);
        g.Put<std::uint32_t>(slot + ms::kLinkId, 77);
        g.Put<std::uint32_t>(holder + ms::kHolderId, 77);
        g.Put<std::uint64_t>(holder + ms::kHolderActor, Shield());
        g.Put<std::uint32_t>(Shield() + ms::kActorState, 4);
        g.Put<std::uint64_t>(Shield() + ms::kActorParts, Shield() + 0x1000);
        g.Put<std::uint64_t>(Shield() + 0x1000 + ms::kPartsShield, Shield() + 0x2000);
        g.Put<std::uint64_t>(Shield() + 0x1000 + sa::kComponentShooter, Shooter());
        g.Put<std::uint64_t>(Shooter() + sa::kShooterOwner, Shield());
        g.Put<std::uint64_t>(Shooter() + ra::kShooterMap, map);
        g.Put<std::uint32_t>(Shooter() + ra::kShooterSlots, 1);
        g.Put<std::uint32_t>(map, kKey);
        g.Put<std::uint32_t>(map + ra::kEntryCount, 2);
        g.Put<std::uint64_t>(map + ra::kEntryRecords, Record(0));
    }
    // A record the game prepared or shot: its shot actor, with a controller set.
    void State(FakeGuest& g, int i, std::uint8_t state, bool body = true) const {
        g.Put<std::uint8_t>(Record(i) + ra::kRecordState, state);
        const std::uint64_t handle = Record(i) + ra::kRecordShot, holder = Shot(i) + 0x400;
        g.Put<std::uint64_t>(handle + ra::kHandleHolder, body ? holder : 0);
        g.Put<std::uint64_t>(holder + ra::kHolderActor, Shot(i));
        g.Put<std::uint64_t>(Shot(i) + sa::kActorComponents, Shot(i) + 0x600);
        g.Put<std::uint64_t>(Shot(i) + 0x600 + addr::kPartsControllerSet, Set(i));
    }
};

constexpr Body kP1{0x10000000};
constexpr Body kP2{0x11000000};
constexpr Body kP3{0x12000000};

void List(FakeGuest& g, std::uint64_t list) {  // the empty overwrite list a node builds
    g.Put<std::uint32_t>(list, 0x20);
    g.Put<std::uint64_t>(list + 8, list + 0x18);
    for (std::uint64_t i = 0; i < 32; ++i) {
        const std::uint64_t entry = list + 0x18 + i * 0xc8;
        g.Put<std::uint64_t>(entry + 8, entry + 0x14);
        g.Put<std::uint32_t>(entry + 0x10, 0x80);
    }
}

void Clear(FakeGuest& g) { g.bytes.erase(g.bytes.lower_bound(kParams), g.bytes.lower_bound(kParams + 0x2000)); }

// Player 1's game: their shield's AI makes `kind`, and the game answers.
void Own(Shields& s, FakeGuest& g, Kind kind, std::uint64_t answer, std::uint64_t now) {
    Clear(g);
    if (kind == Kind::prepare) {
        g.Put<std::uint32_t>(kParams, kKey);
        g.Put<std::uint64_t>(kParams + 8, kNameText);
        g.Put<std::int32_t>(kParams + 0x14, -1);
        List(g, kParams + 0x18);
    } else if (kind == Kind::shoot) {
        g.Put<std::uint64_t>(kParams, kMain + kShootClass);
        List(g, kParams + 8);
        g.Put<std::uint32_t>(kParams + sa::kShootKey, kKey);
        g.Put<std::int32_t>(kParams + sa::kShootIndex, -1);  // "the first prepared one", as the game asks
    }
    CoopBossShooter::Seen seen;
    const auto read = [&g](std::uint64_t a, void* out, std::size_t n) { return g.Read(a, out, n); };
    const auto write = [&g](std::uint64_t a, const void* in, std::size_t n) { return g.Write(a, in, n); };
    const bool sleep = kind == Kind::sleep;
    REQUIRE_FALSE(s.OnCall(read, kind, kP1.Shooter(), sleep ? kKey : kParams, 0, false, &seen, write, kMain).skip);
    s.OnDone(seen, answer, now);
}

struct Made {
    std::uint64_t function = 0;
    std::array<std::uint64_t, 8> x{};
};

// One game frame of another player's game: the calls made there, answered as the game would.
std::vector<Made> Frame(Shields& s, FakeGuest& g, std::uint64_t now, const std::vector<Wearer>& others,
                        std::uint64_t link = 0) {
    std::vector<Made> made;
    auto c = s.Step(g, false, 0, kMain, now, link, others);
    while (c && made.size() < 32) {
        std::uint64_t answer = 1;
        if (c->function == kMain + sa::kMalloc) {
            answer = c->x[0] > 0x100 ? kBlock : kAimBlock;
        } else {
            made.push_back({c->function - kMain, c->x});
            if (c->function == kMain + sa::kPrepare) {
                answer = 1;  // our record 1 for their 0
                kP1.State(g, 1, 1);
            } else if (c->function == kMain + sa::kShoot) {
                kP1.State(g, 1, 2);
            } else if (c->function == kMain + sa::kSleep) {
                kP1.State(g, 1, 0);
            }
        }
        c = s.Step(g, true, answer, kMain, now, link, others);
    }
    REQUIRE_FALSE(c);
    return made;
}

std::size_t CountOf(const std::vector<Made>& made, std::uint64_t function) {
    std::size_t n = 0;
    for (const Made& m : made) n += m.function == function;
    return n;
}

struct Fight {
    Shields p1, p2;
    FakeGuest g1, g2;
    std::vector<Wearer> in1{{2, kP2.link}};
    std::vector<Wearer> in2{{1, kP1.link}, {3, kP3.link}};
    Fight() {
        p1.SetOn(true);
        p2.SetOn(true);
        for (const Body& b : {kP1, kP2, kP3}) {
            b.Make(g1);
            b.Make(g2);
        }
        g1.Write(kNameText, "Skl_Root", 9);
        Frame(p1, g1, 1000, in1, kP1.link);
        Frame(p2, g2, 1000, in2, kP2.link);
        Send(1000);
    }
    void Send(std::uint64_t now) { p2.Receive(1, p1.Ours(now), p1.OurBodies(now)); }
    void Reflect(std::uint64_t now) {
        kP1.State(g1, 0, 1);
        Own(p1, g1, Kind::prepare, 0, now);
        kP1.State(g1, 0, 2);
        Own(p1, g1, Kind::shoot, 1, now + 10);
        g1.Put<std::uint8_t>(kP1.Record(0) + addr::kRecordAimed, addr::kAimedBit);
        g1.Put(kP1.Record(0) + addr::kRecordAim, kAim);
        Frame(p1, g1, now + 20, in1, kP1.link);
    }
    void Show() {  // player 1's beam is out in player 2's game too
        Reflect(2000);
        Send(2020);
        for (const std::uint64_t now : {2030, 2060, 2130}) Frame(p2, g2, now, in2, kP2.link);
        REQUIRE(p2.GetCounts().shown == 1);
    }
    void Wear(bool on) {  // player 1's shield in their own game
        g1.Put<std::uint32_t>(kP1.link + 0x18000 + ms::kHolderId, on ? 77 : 0);
    }
    std::vector<Made> Rest(std::uint64_t from) {  // player 2's next frames
        std::vector<Made> made;
        for (std::uint64_t now = from; now < from + 330; now += 33) {
            for (const Made& m : Frame(p2, g2, now, in2, kP2.link)) made.push_back(m);
        }
        return made;
    }
};

}  // namespace

TEST_CASE("shield shots: a player's reflect is shot by their copy's shield here, harmless, aimed, and ended with theirs") {
    Fight f;
    f.Reflect(2000);
    const auto ours = f.p1.Ours(2020);
    REQUIRE(ours);
    CHECK(ours->calls.seq == 2);
    CHECK(ours->aim == std::optional(kAim));
    f.Send(2020);
    // Its body is put on NoHit before the shot, and the shot waits until that holds.
    auto made = Frame(f.p2, f.g2, 2030, f.in2, kP2.link);
    REQUIRE(made.size() == 1);
    CHECK(made[0].function == sa::kPrepare);
    CHECK(made[0].x[0] == kP1.Shooter());  // player 1's copy, not player 3's or ours
    made = Frame(f.p2, f.g2, 2060, f.in2, kP2.link);
    REQUIRE(made.size() == 1);
    CHECK(made[0].function == addr::kSetLayer);
    CHECK(made[0].x[0] == kP1.Set(1));
    CHECK(made[0].x[1] == kBodyBullet);
    CHECK(made[0].x[2] == kLayerNoHit);
    CHECK(CountOf(Frame(f.p2, f.g2, 2090, f.in2, kP2.link), sa::kShoot) == 0);
    made = Frame(f.p2, f.g2, 2130, f.in2, kP2.link);
    REQUIRE(CountOf(made, sa::kShoot) == 1);
    CHECK(made.back().x[0] == kP1.Shooter());
    CHECK(f.p2.GetCounts().shown == 1);
    // Out: kept on NoHit and aimed where theirs is, each frame.
    made = Frame(f.p2, f.g2, 2160, f.in2, kP2.link);
    REQUIRE(made.size() == 2);
    CHECK(made[0].function == addr::kSetLayer);
    CHECK(made[1].function == addr::kSetTarget);
    CHECK(made[1].x[0] == kP1.Shooter());
    CHECK(f.g2.Get<std::uint32_t>(made[1].x[1]) == kKey);
    CHECK(made[1].x[2] == 1);
    CHECK(f.g2.Get<std::array<float, 3>>(made[1].x[3]) == kAim);
    // Theirs ends.
    Own(f.p1, f.g1, Kind::sleep, 1, 2300);
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 2310, f.in1, kP1.link);
    CHECK_FALSE(f.p1.Ours(2310)->aim);
    f.Send(2310);
    CHECK(CountOf(Frame(f.p2, f.g2, 2320, f.in2, kP2.link), sa::kSleep) == 1);
    CHECK(Frame(f.p2, f.g2, 2350, f.in2, kP2.link).empty());
    // The shown shot is not ours: it is not sent on.
    CHECK(f.p2.Ours(2350)->calls.seq == 0);
}

TEST_CASE("twinrova-blast-twice: the shown beam's shot itself is on NoHit, so its hits take no life a second time") {
    Fight f;
    f.Reflect(2000);
    f.Send(2020);
    std::vector<Made> shots;
    for (const std::uint64_t now : {2030, 2060, 2130}) {
        for (const Made& m : Frame(f.p2, f.g2, now, f.in2, kP2.link)) {
            if (m.function == sa::kShoot) shots.push_back(m);
        }
    }
    REQUIRE(shots.size() == 1);
    const std::uint64_t block = shots[0].x[1];
    CHECK(f.g2.Get<std::uint32_t>(block + sa::kShootLayer) == kLayerNoHit);
    CHECK((f.g2.Get<std::uint8_t>(block + sa::kShootLayerSet) & sa::kLayerSetBit) != 0);
    // The reflecting player's own shot keeps its layer: it is the one that hits.
    CHECK(f.g1.Get<std::uint32_t>(kParams + sa::kShootLayer) == 0);
    CHECK((f.g1.Get<std::uint8_t>(kParams + sa::kShootLayerSet) & sa::kLayerSetBit) == 0);
}

TEST_CASE("shield shots: a beam that ends with no sleep call ends in the other game too, once") {
    Fight f;
    f.Show();
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 2300, f.in1, kP1.link);
    Frame(f.p1, f.g1, 2330, f.in1, kP1.link);
    f.Send(2340);
    const auto made = f.Rest(2350);
    CHECK(CountOf(made, sa::kSleep) == 1);
    CHECK(CountOf(made, sa::kShoot) == 0);
}

TEST_CASE("shield shots: the player's shield goes away while their beam is out: the shown one ends, once") {
    Fight f;
    SUBCASE("taken off") {
        f.Show();
        f.Wear(false);
        Frame(f.p1, f.g1, 2300, f.in1, kP1.link);
        REQUIRE_FALSE(f.p1.Ours(2300));
        f.Send(2300);
    }
    SUBCASE("on again before a sample said so: the list starts again") {
        f.Show();
        f.Wear(false);
        Frame(f.p1, f.g1, 2300, f.in1, kP1.link);
        f.Wear(true);
        Frame(f.p1, f.g1, 2330, f.in1, kP1.link);
        REQUIRE(f.p1.Ours(2330)->calls.seq == 0);
        f.Send(2330);
    }
    SUBCASE("before it is shot here: put back, never shot") {
        f.Reflect(2000);
        f.Send(2020);
        Frame(f.p2, f.g2, 2030, f.in2, kP2.link);
        Frame(f.p2, f.g2, 2060, f.in2, kP2.link);
        f.Wear(false);
        Frame(f.p1, f.g1, 2070, f.in1, kP1.link);
        f.Send(2070);
    }
    const auto made = f.Rest(2350);
    REQUIRE(CountOf(made, sa::kSleep) == 1);
    CHECK(CountOf(made, sa::kShoot) == 0);
    for (const Made& m : made) {
        if (m.function == sa::kSleep) {
            CHECK(m.x[0] == kP1.Shooter());
            CHECK(m.x[1] == kKey);
            CHECK(m.x[2] == 1);
        }
    }
}

TEST_CASE("shield shots: a player who comes while a beam is out does not shoot it late, and shows the next") {
    Fight f;
    f.Reflect(2000);
    Shields late;
    late.SetOn(true);
    FakeGuest g;
    kP1.Make(g);
    const std::vector<Wearer> others{{1, kP1.link}};
    Frame(late, g, 6000, others);
    late.Receive(1, f.p1.Ours(6000), f.p1.OurBodies(6000));  // only the count is left
    CHECK(Frame(late, g, 6030, others).empty());
    Own(f.p1, f.g1, Kind::sleep, 1, 6100);
    f.Reflect(6200);
    late.Receive(1, f.p1.Ours(6220), f.p1.OurBodies(6220));
    std::size_t shots = 0;
    for (std::uint64_t now = 6230; now < 6500; now += 33) shots += CountOf(Frame(late, g, now, others), sa::kShoot);
    CHECK(shots == 1);
}

TEST_CASE("shield shots: a beam whose body is not found is never shot (it could hit)") {
    Fight f;
    f.Reflect(2000);
    f.Send(2020);
    Frame(f.p2, f.g2, 2030, f.in2, kP2.link);
    kP1.State(f.g2, 1, 1, false);
    std::size_t shots = 0;
    for (std::uint64_t now = 2060; now < 3200; now += 33) shots += CountOf(Frame(f.p2, f.g2, now, f.in2, kP2.link), sa::kShoot);
    CHECK(shots == 0);
    CHECK(f.p2.GetCounts().hidden == 1);
}

TEST_CASE("twinrova-beam-both: a beam whose record is not read here is given up, and its end still comes") {
    Fight f;
    f.Reflect(2000);
    f.Send(2020);
    Frame(f.p2, f.g2, 2030, f.in2, kP2.link);  // the prepare
    f.g2.Put<std::uint32_t>(kP1.link + 0x50000 + ra::kEntryCount, 1);
    // Theirs ends while the shoot still waits here.
    Own(f.p1, f.g1, Kind::sleep, 1, 2300);
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 2310, f.in1, kP1.link);
    f.Send(2310);
    std::vector<Made> made;
    for (std::uint64_t now = 2060; now < 4000; now += 33) {
        for (const Made& m : Frame(f.p2, f.g2, now, f.in2, kP2.link)) made.push_back(m);
    }
    CHECK(CountOf(made, sa::kShoot) == 0);
    CHECK(CountOf(made, sa::kSleep) == 1);
    CHECK(f.p2.GetCounts().hidden == 1);
}

TEST_CASE("twinrova-beam-both: a beam put back before its shot is prepared again, harmless first, and ended with theirs") {
    Fight f;
    f.Reflect(2000);
    f.Send(2020);
    for (const std::uint64_t now : {2030, 2060}) Frame(f.p2, f.g2, now, f.in2, kP2.link);  // prepared, its layer asked
    kP1.State(f.g2, 1, 0, false);
    std::uint64_t prepared = 0, shot = 0;
    for (std::uint64_t now = 2093; now < 2700; now += 33) {
        const auto made = Frame(f.p2, f.g2, now, f.in2, kP2.link);
        if (CountOf(made, sa::kPrepare) != 0) prepared = now;
        if (CountOf(made, sa::kShoot) != 0) shot = now;
    }
    REQUIRE(prepared == 2093);
    REQUIRE(shot != 0);
    CHECK(shot - prepared > kLayerLandMs);  // the new body's own layer holds: asked a frame after its prepare
    CHECK(f.p2.GetCounts().shown == 1);
    Own(f.p1, f.g1, Kind::sleep, 1, 2710);
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 2720, f.in1, kP1.link);
    f.Send(2720);
    CHECK(CountOf(f.Rest(2730), sa::kSleep) == 1);
}

TEST_CASE("twinrova-beam-both: our beam's record is not read any more: its end goes to the others") {
    Fight f;
    f.Show();
    f.g1.Put<std::uint32_t>(kP1.link + 0x50000 + ra::kEntryCount, 0);
    Frame(f.p1, f.g1, 2300, f.in1, kP1.link);
    Frame(f.p1, f.g1, 2330, f.in1, kP1.link);
    f.Send(2340);
    CHECK(CountOf(f.Rest(2350), sa::kSleep) == 1);
}

TEST_CASE("shield shots: alone or switched off nothing is kept, sent or called") {
    Shields s;
    FakeGuest g;
    kP1.Make(g);
    CHECK(Frame(s, g, 1000, {{2, kP2.link}}, kP1.link).empty());
    CHECK_FALSE(s.Ours(1000));
    s.SetOn(true);
    CHECK(Frame(s, g, 1000, {}, kP1.link).empty());
    CHECK_FALSE(s.Ours(1000));
    Own(s, g, Kind::prepare, 0, 1010);
    CHECK_FALSE(s.Ours(1020));
}

TEST_CASE("twinrova-beam-both-5: a copy hidden for a moment keeps its beam, and its end still comes once") {
    Fight f;
    f.Show();
    const std::vector<Wearer> hidden{{3, kP3.link}};
    for (const std::uint64_t now : {2160, 2500, 2900}) {
        f.Send(now);
        CHECK(CountOf(Frame(f.p2, f.g2, now, hidden, kP2.link), sa::kSleep) == 0);
    }
    Frame(f.p2, f.g2, 2930, f.in2, kP2.link);
    Own(f.p1, f.g1, Kind::sleep, 1, 2950);
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 2960, f.in1, kP1.link);
    f.Send(2960);
    CHECK(CountOf(f.Rest(2970), sa::kSleep) == 1);
}

TEST_CASE("twinrova-beam-both-5: a copy that is gone longer has its beam or its prepared record put to sleep") {
    Fight f;
    SUBCASE("shown") { f.Show(); }
    SUBCASE("only prepared") {
        f.Reflect(2000);
        f.Send(2020);
        Frame(f.p2, f.g2, 2130, f.in2, kP2.link);
        kP1.State(f.g2, 1, 1, false);  // no body: not shot in the second its list stays
    }
    std::vector<Made> made;
    for (std::uint64_t now = 2160; now < 3400; now += 33) {
        for (const Made& m : Frame(f.p2, f.g2, now, {{3, kP3.link}}, kP2.link)) made.push_back(m);
    }
    REQUIRE(CountOf(made, sa::kSleep) == 1);
    CHECK(CountOf(made, sa::kShoot) == 0);
    CHECK(f.g2.Get<std::uint8_t>(kP1.Record(1) + ra::kRecordState) == 0);
}

TEST_CASE("twinrova-beam-both-5: a beam not shown leaves no prepared record when its list starts again") {
    Fight f;
    f.Reflect(2000);
    f.Send(2020);
    Frame(f.p2, f.g2, 2030, f.in2, kP2.link);
    kP1.State(f.g2, 1, 1, false);  // no body: never on NoHit
    for (std::uint64_t now = 2060; now < 2800; now += 33) Frame(f.p2, f.g2, now, f.in2, kP2.link);
    REQUIRE(f.p2.GetCounts().hidden == 1);
    REQUIRE(f.g2.Get<std::uint8_t>(kP1.Record(1) + ra::kRecordState) == 1);
    f.p2.Receive(1, std::nullopt, std::nullopt);
    CHECK(CountOf(f.Rest(2850), sa::kSleep) == 1);
    CHECK(f.g2.Get<std::uint8_t>(kP1.Record(1) + ra::kRecordState) == 0);
}

TEST_CASE("twinrova-beam-both-5-2: a long frame of ours (no Link for one frame) does not start our shield's list again") {
    // NEXT302: a 3.2 s frame right after the reflect. The list began again, so the end was seq 1 of a new list.
    Fight f;
    f.Show();
    Frame(f.p1, f.g1, 5300, f.in1, 0);
    f.Send(5300);
    CHECK(CountOf(f.Rest(5310), sa::kSleep) == 0);  // the beam is still out in both games
    Frame(f.p1, f.g1, 5700, f.in1, kP1.link);
    Own(f.p1, f.g1, Kind::sleep, 1, 5750);
    kP1.State(f.g1, 0, 0);
    Frame(f.p1, f.g1, 5760, f.in1, kP1.link);
    REQUIRE(f.p1.Ours(5760));
    CHECK(f.p1.Ours(5760)->calls.seq == 3);
    f.Send(5760);
    CHECK(CountOf(f.Rest(5770), sa::kSleep) == 1);
    CHECK(f.g2.Get<std::uint8_t>(kP1.Record(1) + ra::kRecordState) == 0);
}

TEST_CASE("twinrova-beam-both-5-2: our Link gone for longer ends our shield's list") {
    Fight f;
    f.Show();
    for (std::uint64_t now = 2200; now < 3400; now += 33) Frame(f.p1, f.g1, now, f.in1, 0);
    CHECK_FALSE(f.p1.Ours(3400));
}

TEST_CASE("twinrova-beam-both-5-2: a long frame while the copy is hidden or nobody is seen keeps both lists") {
    Fight f;
    f.Show();
    Frame(f.p2, f.g2, 5300, {{3, kP3.link}}, kP2.link);
    Frame(f.p1, f.g1, 5300, {}, kP1.link);
    REQUIRE(f.p1.Ours(5300));
    CHECK(f.p1.Ours(5300)->calls.seq == 2);
    f.Send(5310);
    CHECK(CountOf(f.Rest(5320), sa::kSleep) == 0);
}

TEST_CASE("twinrova-beam-both-5-2: the end that is seq 1 of a new list, its beam's sleep lost once: asked until it sleeps") {
    Fight f;
    f.Show();
    f.Wear(false);
    Frame(f.p1, f.g1, 2300, f.in1, kP1.link);
    f.Wear(true);
    Frame(f.p1, f.g1, 2330, f.in1, kP1.link);
    Own(f.p1, f.g1, Kind::sleep, 1, 2340);
    kP1.State(f.g1, 0, 0);
    REQUIRE(f.p1.Ours(2350)->calls.seq == 1);
    f.Send(2350);
    Frame(f.p2, f.g2, 2360, f.in2, kP2.link);
    kP1.State(f.g2, 1, 2);  // the game took the sleep, and the record is shot again the next frame
    CHECK(CountOf(f.Rest(2390), sa::kSleep) >= 1);
    CHECK(f.g2.Get<std::uint8_t>(kP1.Record(1) + ra::kRecordState) == 0);
}

TEST_CASE("twinrova-beam-both-5-2: a beam whose record is not read for a moment is still ended with its list") {
    Fight f;
    f.Show();
    const std::uint64_t count = kP1.link + 0x50000 + ra::kEntryCount;
    f.g2.Put<std::uint32_t>(count, 0);
    Frame(f.p2, f.g2, 2160, f.in2, kP2.link);
    f.g2.Put<std::uint32_t>(count, 2);
    f.p2.Receive(1, std::nullopt, std::nullopt);
    CHECK(CountOf(f.Rest(2190), sa::kSleep) == 1);
}

TEST_CASE("twinrova-everyone: our own shield's shot is counted, and a split-screen seat's") {
    Fight f;
    CHECK(f.p1.ShotCount() == 0);
    f.Reflect(2000);
    CHECK(f.p1.ShotCount() == 1);
    const std::uint64_t seats[] = {kP3.link};
    f.p1.Seats(f.g1, seats);
    CoopBossShooter::Seen seen;
    const auto read = [&f](std::uint64_t a, void* out, std::size_t n) { return f.g1.Read(a, out, n); };
    const auto write = [&f](std::uint64_t a, const void* in, std::size_t n) { return f.g1.Write(a, in, n); };
    f.p1.OnCall(read, Kind::shoot, kP3.Shooter(), kParams, 0, false, &seen, write, kMain);
    CHECK(f.p1.ShotCount() == 2);
    f.p1.OnCall(read, Kind::shoot, kP3.Shooter(), kParams, 0, true, &seen, write, kMain);  // our module's own call
    CHECK(f.p1.ShotCount() == 2);
}
