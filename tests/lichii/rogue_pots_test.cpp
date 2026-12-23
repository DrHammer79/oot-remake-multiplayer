// SPDX-License-Identifier: GPL-3.0-or-later
// The run's pots (lichii/hook/coop_rogue_pots.h; design-trial-pots-and-drops-0153 phase 1): when and where they stand,
// what is in one, the run's "pots" value, and one or two games with the prop helper (coop_rogue_prop_game.h) under them.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "coop_rogue_pots.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_waves.h"

namespace po = CoopRoguePots;
namespace rp = CoopRogueProp;
namespace rg = CoopRoguePropGame;
using po::Content;
using rp::Kind;
using rp::Marker;
using rp::Point;

namespace {

std::vector<Marker> Grid(int side, float step) {
    std::vector<Marker> out;
    for (int x = 0; x < side; ++x) {
        for (int z = 0; z < side; ++z) out.push_back(Marker(static_cast<float>(x) * step, 0, static_cast<float>(z) * step));
    }
    return out;
}

// One game: the prop helper with a director that makes what is asked on the next walk, and the pots over it.
struct Game {
    rg::Props props;
    rg::Walk walk;
    po::Pots pots;
    po::Frame frame;
    std::map<std::uint64_t, std::uint64_t> made;
    std::map<std::uint64_t, std::string> actors;
    std::map<std::uint64_t, Point> places;
    std::vector<std::string> lines;
    std::uint64_t next = 0x1000;

    explicit Game(bool session = false, std::uint8_t self = 0, bool owner = true) {
        walk.scene = "GanondorfStage";
        walk.link = CoopRogueSpawn::Player{};
        walk.link->fz = 1.0f;
        walk.floor = Grid(8, 5.0f);
        walk.session = session;
        walk.self = self;
        walk.run.on = true;
        walk.run.run_id = 7;
        walk.run.owner = owner;
        walk.run.in_arena = true;
        walk.place = [this](std::uint64_t a) -> std::optional<Point> {
            const auto it = places.find(a);
            return it == places.end() ? std::nullopt : std::optional(it->second);
        };
        frame.run.state = CoopRogue::RunState::waves;
        frame.run.run_id = 7;
        frame.run.seed = 99;
        frame.run.wave = 1;
        frame.session = session;
        frame.self = self;
        frame.owner = owner;
        frame.in_arena = true;
        frame.table = walk.floor.size();
        frame.stock = CoopRogueGrants::Stock{};
        frame.stock->life = 4;
        frame.stock->life_most = 12;
        props.SetVersions({2});
    }
    void Step(std::uint64_t ms = 100) {
        walk.now_ms += ms;
        walk.actors.clear();
        for (const auto& [a, name] : actors) walk.actors.insert(a);
        walk.live = made;
        rg::Out out = props.Step(walk);
        walk.gone.clear();
        for (const std::uint64_t a : out.doomed) Remove(a);
        for (const auto& s : out.share) {
            walk.shared.push_back({s.address, s.kind, s.actor, s.address, walk.self, walk.self, places.at(s.address)});
        }
        std::map<std::uint64_t, std::uint64_t> keep;
        for (const auto& ask : out.asks) {
            if (ask.bound) continue;
            const auto it = made.find(ask.key);
            const std::uint64_t a = it != made.end() ? it->second : ++next;
            keep[ask.key] = a;
            actors[a] = ask.actor;
            places[a] = ask.at;
        }
        made = keep;
        frame.now_ms = walk.now_ms;
        for (auto& l : pots.Step(props, frame)) lines.push_back(std::move(l));
    }
    void Run(int steps, std::uint64_t ms = 100) {
        for (int i = 0; i < steps; ++i) Step(ms);
    }
    void Remove(std::uint64_t a) {
        actors.erase(a);
        places.erase(a);
        std::erase_if(walk.shared, [a](const rg::Shared& s) { return s.address == a; });
    }
    // A pot goes; in a session the sync says who broke it.
    void Break(std::uint64_t a, std::uint8_t by) {
        if (walk.session) {
            walk.gone.push_back({Kind::pot, std::string(rp::kPot), a, walk.self, places.at(a), by, by != 0, a});
        }
        Remove(a);
    }
    std::vector<std::uint64_t> Of(std::string_view name) const {
        std::vector<std::uint64_t> out;
        for (const auto& [a, n] : actors) {
            if (n == name) out.push_back(a);
        }
        return out;
    }
    std::vector<std::uint64_t> PotsUp() const { return Of(rp::kPot); }
    std::size_t Said(const std::string& part) const {
        return static_cast<std::size_t>(std::count_if(lines.begin(), lines.end(), [&](const std::string& l) {
            return l.find(part) != std::string::npos;
        }));
    }
    void Settled() { Run(200); }   // the arena probe first, then the pots
};

}  // namespace

TEST_CASE("rogue pots: a set is due at wave 1 and each third after, never at a boss wave") {
    CHECK(po::SetOf(0) == 0);
    unsigned last = 0;
    for (unsigned w = 1; w <= 200; ++w) {
        const unsigned set = po::SetOf(w);
        REQUIRE(set >= 1);
        REQUIRE(set <= w);
        CHECK(set >= last);
        CHECK_FALSE(CoopRogueWaves::BossWave(set));
        if (w % po::kRefillEvery == 1) CHECK(set == (CoopRogueWaves::BossWave(w) ? last : w));
        last = set;
    }
    CHECK(po::SetOf(3) == 1);
    CHECK(po::SetOf(4) == 4);
}

TEST_CASE("rogue pots: what is in one goes by the seed, the set and the pot, about 60 in 100 a supply") {
    int supplies = 0;
    for (unsigned set = 1; set <= 100; ++set) {
        for (std::size_t i = 0; i < 8; ++i) {
            const Content c = po::ContentOf(5, set, i);
            CHECK(c == po::ContentOf(5, set, i));
            CHECK((c == Content::supply || c == Content::nothing));
            supplies += c == Content::supply ? 1 : 0;
        }
    }
    CHECK(supplies > 400);
    CHECK(supplies < 560);
}

TEST_CASE("rogue pots: the places keep off the players, the other props and each other, and are the same for the same seed") {
    const auto floor = Grid(10, 3.0f);
    const std::vector<Point> players{{0, 0, 0}, {27, 0, 27}};
    rp::Places taken;
    REQUIRE(taken.Claim({{12, 0, 12}, rp::kApartM, Kind::chest}));
    const po::Ground g{.floor = floor, .table = floor.size(), .players = players};
    const auto places = po::PotPlaces(3, 1, g, taken, 8);
    REQUIRE(places.size() == 8);
    CHECK(places == po::PotPlaces(3, 1, g, taken, 8));
    CHECK(places != po::PotPlaces(3, 4, g, taken, 8));
    for (std::size_t i = 0; i < places.size(); ++i) {
        for (const Point& p : players) CHECK(rp::Flat(p, places[i]) >= po::kOffPlayerM);
        CHECK(rp::Flat({12, 0, 12}, places[i]) >= rp::kApartM);
        for (std::size_t j = 0; j < i; ++j) CHECK(rp::Flat(places[j], places[i]) >= rp::kApartM);
    }
}

TEST_CASE("rogue pots: the markers when there are enough, else the learned points too, and in the field near the middle only") {
    auto floor = Grid(3, 5.0f);   // 9 markers
    for (int i = 0; i < 20; ++i) floor.push_back(Marker(100.0f + 5.0f * static_cast<float>(i), 0, 0));
    po::Ground g{.floor = floor, .table = 9};
    for (const Point& at : po::PotPlaces(1, 1, g, {}, 4)) CHECK(at[0] < 50);
    CHECK(po::PotPlaces(1, 1, g, {}, 8).size() == 8);
    g.table = 3;   // a stage with three markers
    const auto wide = po::PotPlaces(1, 1, g, {}, 20);
    CHECK(std::any_of(wide.begin(), wide.end(), [](const Point& at) { return at[0] >= 100; }));
    g.circle = true;
    for (const Point& at : po::PotPlaces(1, 1, g, {}, 20)) CHECK(rp::Flat(at, {0, 0, 0}) <= po::kFieldInM);
    CHECK(po::PotPlaces(1, 1, {}, {}, 4).empty());
}

TEST_CASE("rogue pots: the supply is what this player needs") {
    CoopRogueGrants::Stock s;
    CHECK(po::SupplyFor(s).empty());   // nothing read, nothing owned
    s.life = 11;
    s.life_most = 12;
    s.magic_most = 40;
    CHECK(po::SupplyFor(s) == "Obj_Heart");
    s.life = 12;
    CHECK(po::SupplyFor(s) == "Obj_MagicJar_Small");
    s.magic = 40;
    CHECK(po::SupplyFor(s).empty());
    s.arrows = {true, 3, 30};
    s.seeds = {true, 1, 30};
    s.bombs = {true, 10, 20};
    CHECK(po::SupplyFor(s) == "Obj_ArrowBundle_Small");   // an adult shoots no seeds
    s.child = true;
    CHECK(po::SupplyFor(s) == "Obj_DekuSeed");
    s.seeds.count = 30;
    CHECK(po::SupplyFor(s) == "Obj_Bomb");
    s.bombs.count = 20;
    CHECK(po::SupplyFor(s).empty());
    s.nuts = {false, 0, 20};
    CHECK(po::SupplyFor(s).empty());
}

TEST_CASE("rogue pots: the value is 20 bytes, reads back, and a longer one from a newer game too") {
    po::Wire w;
    w.set = 0x0104;
    w.made = 8;
    w.broken = 0x81;
    w.powers = 1;
    w.seq = 9;
    w.events[1] = {9, 7, 2, Content::supply};
    auto b = po::PackBody(w);
    REQUIRE(b.size() == po::kBody);
    CHECK(b[0] == 4);
    CHECK(b[1] == 1);
    CHECK(b[6] == 9);
    CHECK(b[11] == 9);
    CHECK(b[13] == 2);
    REQUIRE(po::UnpackBody(b).has_value());
    CHECK(*po::UnpackBody(b) == w);
    b.push_back(77);
    CHECK(*po::UnpackBody(b) == w);
    b.resize(po::kBody - 1);
    CHECK_FALSE(po::UnpackBody(b).has_value());
    CHECK(po::Newer(1, 0));
    CHECK(po::Newer(1, 255));
    CHECK(po::Newer(3, 254));
    CHECK_FALSE(po::Newer(0, 5));
    CHECK_FALSE(po::Newer(5, 5));
    CHECK_FALSE(po::Newer(4, 5));
}

TEST_CASE("rogue pots: solo: they stand from wave 1, a broken one comes back with the next set, a supply lies where it stood") {
    Game g;
    g.Settled();
    REQUIRE(g.PotsUp().size() == po::kPotsRoom);
    CHECK(g.Said("rogue: pots 4 wave 1: 4 to make") == 1);
    for (const auto a : g.PotsUp()) CHECK(rp::Flat(g.places.at(a), {0, 0, 0}) >= po::kOffPlayerM);
    const auto pots = g.PotsUp();
    std::size_t supplies = 0;
    std::set<std::uint64_t> hearts;
    for (const auto a : pots) {
        const Point at = g.places.at(a);
        g.Break(a, 0);
        g.Run(6);
        for (const auto h : g.Of("Obj_Heart")) {
            if (hearts.insert(h).second) CHECK(rp::Flat(g.places.at(h), at) < 0.01f);
        }
    }
    supplies = g.Said(": a supply");
    CHECK(g.Said("broken by our Link") == 4);
    CHECK(hearts.size() == supplies);
    std::size_t due = 0;
    for (std::size_t i = 0; i < 4; ++i) due += po::ContentOf(99, 1, i) == Content::supply ? 1 : 0;
    CHECK(supplies == due);
    CHECK(g.pots.BrokenByMe() == 4);
    g.frame.run.wave = 3;
    g.Run(20);
    CHECK(g.PotsUp().empty());
    g.frame.run.wave = 4;
    g.Run(20);
    CHECK(g.PotsUp().size() == 4);
    // One broken, three left: only that one is made again.
    const auto up = g.PotsUp();
    g.Break(up[0], 0);
    g.Run(3);
    g.frame.run.wave = 7;
    g.Run(20);
    CHECK(g.PotsUp().size() == 4);
    CHECK(g.actors.contains(up[1]));
}

TEST_CASE("rogue pots: an older pot that outlived a refill is not made again before the next one") {
    Game g;
    g.Settled();
    g.frame.run.wave = 4;
    g.Run(5);
    g.Break(g.PotsUp()[0], 0);
    g.Run(30);
    CHECK(g.PotsUp().size() == 3);
}

TEST_CASE("rogue pots: nothing is made at a boss wave, and none in an arena that refuses them") {
    Game g;
    unsigned boss = 1;
    while (!CoopRogueWaves::BossWave(boss)) ++boss;
    g.frame.run.wave = static_cast<std::uint16_t>(boss);
    g.Settled();
    CHECK(g.PotsUp().empty());
    g.frame.run.wave = static_cast<std::uint16_t>(boss + 1);
    g.Run(20);
    CHECK(g.PotsUp().size() == 4);
}

TEST_CASE("rogue pots: a downed or formed player finds nothing, and one who needs nothing neither") {
    for (const bool down : {true, false}) {
        Game g;
        g.Settled();
        if (down) {
            g.frame.can_take = false;
        } else {
            g.frame.stock->life = 12;
        }
        for (const auto a : g.PotsUp()) g.Break(a, 0);
        g.Run(60);
        CHECK(g.Of("Obj_Heart").empty());
    }
}

TEST_CASE("rogue pots: the arena loaded again (Adult Link) brings them back, nobody broke them") {
    Game g;
    g.Settled();
    g.actors.clear();
    g.places.clear();
    g.walk.scene = "GanondorfStage2";
    g.Settled();
    CHECK(g.PotsUp().size() == 4);
    CHECK(g.Said("broken") == 0);
}

TEST_CASE("rogue pots: two games: the guest who broke one gets the supply, once, where its own copy stood") {
    Game host(true, 1, true);
    Game guest(true, 2, false);
    host.Settled();
    guest.Settled();
    REQUIRE(host.PotsUp().size() == 4);
    CHECK(guest.PotsUp().empty());   // only the owner makes them
    guest.pots.OnValue(host.pots.Pack());
    // Each host pot has a copy in the guest's game.
    std::map<std::uint64_t, std::uint64_t> copy;
    for (const auto a : host.PotsUp()) {
        const std::uint64_t c = 0x9000 + a;
        copy[a] = c;
        guest.actors[c] = std::string(rp::kPot);
        guest.places[c] = host.places.at(a);
        guest.walk.shared.push_back({c, Kind::pot, std::string(rp::kPot), a, 1, 1, host.places.at(a)});
    }
    guest.Run(2);
    std::size_t supplies = 0;
    for (const auto a : host.PotsUp()) {
        const Point at = guest.places.at(copy[a]);
        guest.Remove(copy[a]);
        guest.Run(2);
        host.Break(a, 2);
        host.Run(15);
        const auto value = host.pots.Pack();
        guest.pots.OnValue(value);
        guest.pots.OnValue(value);   // (the same news twice)
        const std::size_t before = guest.Of("Obj_Heart").size();
        guest.Run(6);
        const auto hearts = guest.Of("Obj_Heart");
        if (hearts.size() > before) {
            ++supplies;
            CHECK(rp::Flat(guest.places.at(hearts.back()), at) < 0.01f);
        }
    }
    CHECK(host.Said("broken by P2") == 4);
    CHECK(host.Of("Obj_Heart").empty());
    CHECK(supplies == host.Said(": a supply"));
    CHECK(guest.pots.BrokenByMe() == 4);
    CHECK(host.pots.BrokenByMe() == 0);
}

TEST_CASE("rogue pots: many broken at once are all told, and one who comes later is told no old news") {
    Game host(true, 1, true);
    host.frame.circle = true;
    host.frame.centre_x = host.frame.centre_z = 17.0f;
    host.Settled();
    REQUIRE(host.PotsUp().size() == po::kPotsField);
    po::Pots guest, late;
    guest.OnValue(host.pots.Pack());
    for (const auto a : host.PotsUp()) host.Break(a, 2);
    Game g(true, 2, false);
    g.pots.OnValue(host.pots.Pack());
    for (int i = 0; i < 60; ++i) {
        host.Step();
        if (i % 10 == 9) g.pots.OnValue(host.pots.Pack());   // a value a second
        g.Step();
    }
    CHECK(g.pots.BrokenByMe() == 8);
    Game l(true, 2, false);
    l.pots.OnValue(host.pots.Pack());
    l.Run(3);
    CHECK(l.pots.BrokenByMe() == 0);
}

TEST_CASE("rogue pots: gone with nobody known: broken for the set, no supply") {
    Game host(true, 1, true);
    host.Settled();
    host.Remove(host.PotsUp()[0]);   // (no word of the sync's)
    host.Run(20);
    CHECK(host.Said("nobody known broke it") == 1);
    CHECK(host.PotsUp().size() == 3);
    CHECK(host.Of("Obj_Heart").empty());
}

TEST_CASE("rogue pots: an older game comes in: they go, and come back when it left") {
    Game host(true, 1, true);
    host.Settled();
    host.props.SetVersions({1});
    host.frame.props = false;
    host.Run(20);
    CHECK(host.PotsUp().empty());
    host.props.SetVersions({2});
    host.frame.props = true;
    host.Run(20);
    CHECK(host.PotsUp().size() == 4);
    CHECK(host.Said("broke") == 0);
}

TEST_CASE("rogue pots: a new owner takes over what stands, and goes on with the set and the news") {
    Game next(true, 2, false);
    next.Settled();
    po::Wire w;
    w.set = 4;
    w.made = 4;
    w.broken = 0b0010;
    w.seq = 5;
    next.pots.OnValue(po::PackBody(w));
    next.frame.run.wave = 5;
    for (std::uint64_t i = 0; i < 2; ++i) {   // three were whole; one is missing here
        const std::uint64_t a = 0x9000 + i;
        const Point at{30, 0, 10.0f * static_cast<float>(i)};
        next.actors[a] = std::string(rp::kPot);
        next.places[a] = at;
        next.walk.shared.push_back({a, Kind::pot, std::string(rp::kPot), i + 1, 1, 2, at});
    }
    next.Step();
    next.walk.run.owner = true;
    next.frame.owner = true;
    next.pots.TakeOver();
    next.Run(20);
    CHECK(next.PotsUp().size() == 3);
    CHECK(next.Said("rogue: pots") == 0);   // no new set
    next.Break(0x9000, 3);
    next.Run(3);
    CHECK(next.Said("broken by P3") == 1);
    const auto told = po::UnpackBody(next.pots.Pack());
    REQUIRE(told.has_value());
    CHECK(told->set == 4);
    CHECK(told->seq == 6);
    CHECK(told->broken == 0b0011);
    next.frame.run.wave = 7;
    next.Run(20);
    CHECK(next.PotsUp().size() == 4);
}

TEST_CASE("rogue pots: the run's end forgets all") {
    Game g;
    g.Settled();
    g.Break(g.PotsUp()[0], 0);
    g.Run(5);
    g.pots.End();
    CHECK(g.pots.Pack().empty());
    CHECK(g.pots.BrokenByMe() == 0);
}
