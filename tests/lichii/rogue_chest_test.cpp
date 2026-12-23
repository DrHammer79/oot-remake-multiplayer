// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage, the spoils chests (lichii/hook/coop_rogue_chest.h, coop_rogue_chest_lid.h): which death leaves one
// and where, who opened it, what it gives, when it goes, what every game says, and the lid on the others' copies.
#include <doctest/doctest.h>

#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop_brain_state.h"
#include "coop_objects_sync.h"
#include "coop_rogue_chest.h"
#include "coop_rogue_chest_lid.h"
#include "coop_rogue_wire.h"

namespace {
namespace ch = CoopRogueChest;
namespace lv = CoopRogueLevel;
using ch::Point;
using What = ch::Line::What;

// One game: its rule, and the arena as the prop helper would have it.
struct Game {
    ch::Chests chests{};
    ch::In in{};
    ch::Out out{};
    std::optional<Point> stands{};   // the chest's actor here
    bool makes = true;               // the game makes what is asked
    std::vector<ch::Line> lines{};   // every line so far
    int makes_asked = 0;
    int removes = 0;

    explicit Game(std::uint8_t self = 0, bool owner = true) {
        in.now_ms = 100000;
        in.run_ms = 50000;
        in.waves = in.in_arena = true;
        in.self = self;
        in.owner = owner;
        in.wave = 6;
        in.link = Point{0, 0, 0};
        in.ground.players = {Point{0, 0, 0}};
        in.player_in = [](std::uint8_t) { return true; };
    }
    ch::Out& Step(std::uint32_t ms = 100) {
        in.now_ms += ms;
        in.run_ms += ms;
        const auto where = chests.Where();
        in.here = stands && where && CoopRogueProp::Flat(*stands, *where) <= ch::kSameM;
        out = chests.Step(in);
        in.fell.clear();
        in.refused = false;
        for (const auto& l : out.lines) lines.push_back(l);
        if (out.remove) {
            stands.reset();
            in.lid = ch::Lid::unread;
            ++removes;
        }
        if (out.make) {
            ++makes_asked;
            if (makes) {
                stands = out.make->at;
                in.lid = ch::Lid::closed;
            } else {
                in.refused = true;
            }
        }
        return out;
    }
    void Falls(Point at, bool champion = false) { in.fell.push_back({at, champion}); }
    // An elite falls at 'at' and its chest stands.
    void Chest(Point at = {5, 0, 0}, bool champion = false) {
        Falls(at, champion);
        Step();
        Step();
    }
    // Our Link walks up to it and opens it.
    void Open() {
        in.link = chests.Now().at;
        in.lid = ch::Lid::left;
        in.event = true;
        Step();
    }
    int Count(What w) const {
        int n = 0;
        for (const auto& l : lines) n += l.what == w;
        return n;
    }
    // What the wire carries to another game (this one is player 'self').
    void Tell(Game& to) const {
        if (in.owner) to.chests.Hear(chests.Value());
        to.chests.HearAsk(in.self, chests.AskValue());
    }
};

lv::Picks PicksOf(std::vector<std::pair<std::uint8_t, std::uint8_t>> rows) {
    lv::Picks p;
    p.rows = std::move(rows);
    return p;
}
// Two arsenal rows that hold nothing but their level.
std::vector<std::uint8_t> TwoRows() {
    std::vector<std::uint8_t> out;
    for (const lv::Row& r : lv::Table()) {
        if ((r.kind == lv::Kind::weapon || r.kind == lv::Kind::ability) && r.ages == lv::kAgesBoth && r.max_level >= 4 &&
            out.size() < 2) {
            out.push_back(r.id);
        }
    }
    return out;
}
}  // namespace

TEST_CASE("rogue chest: the values: their sizes, there and back, short, odd and longer ones") {
    ch::Chest c{ch::Size::big, 300, 15, ch::State::opened, 3, 1, {1.5f, -2.0f, 1000.25f}};
    auto b = ch::PackChest(c);
    CHECK(b.size() == ch::kChestBody);
    CHECK(CoopRogueWire::Pack(7, b).size() == 23);
    CHECK(ch::UnpackChest(b) == c);
    b.push_back(9);   // (a newer game's field)
    CHECK(ch::UnpackChest(b) == c);
    b.resize(20);
    CHECK_FALSE(ch::UnpackChest(b).has_value());
    CHECK_FALSE(ch::UnpackChest({}).has_value());
    b = ch::PackChest(c);
    b[0] = 3;
    CHECK_FALSE(ch::UnpackChest(b).has_value());
    b = ch::PackChest(c);
    b[5] = 4;
    CHECK_FALSE(ch::UnpackChest(b).has_value());

    ch::Ask a{300, 2, {{{17, 3}, {4, 5}}}, true};
    auto q = ch::PackAsk(a);
    CHECK(q.size() == ch::kAskBody);
    CHECK(ch::UnpackAsk(q) == a);
    q.resize(ch::kAskLeast);   // (the design's first fields alone)
    const auto least = ch::UnpackAsk(q);
    REQUIRE(least.has_value());
    CHECK(least->number == 300);
    CHECK(least->got[0] == std::pair<std::uint8_t, std::uint8_t>{17, 3});
    CHECK(least->got[1].first == 0);
    CHECK_FALSE(least->opening);
    q.resize(4);
    CHECK_FALSE(ch::UnpackAsk(q).has_value());
}

TEST_CASE("rogue chest: the content is one of my rows below its top, the same for the same seed, number and player") {
    const auto rows = TwoRows();
    REQUIRE(rows.size() == 2);
    ch::Mine mine;
    mine.picks = PicksOf({{rows[0], 1}, {rows[1], 2}});
    bool first = false, second = false;
    for (std::uint16_t n = 1; n <= 40; ++n) {
        const auto got = ch::Content(77, n, 1, mine, ch::Size::small, lv::Table());
        REQUIRE(got.size() == 1);
        CHECK(got == ch::Content(77, n, 1, mine, ch::Size::small, lv::Table()));
        first = first || got[0] == rows[0];
        second = second || got[0] == rows[1];
        // A big one: both rows.
        const auto big = ch::Content(77, n, 1, mine, ch::Size::big, lv::Table());
        REQUIRE(big.size() == 2);
        CHECK(big[0] != big[1]);
    }
    CHECK(first);
    CHECK(second);
    // One row: the big one gives it twice, once at its last level.
    const int top = lv::Find(rows[0])->max_level;
    mine.picks = PicksOf({{rows[0], 1}});
    CHECK(ch::Content(1, 1, 0, mine, ch::Size::big, lv::Table()) == std::vector<std::uint8_t>{rows[0], rows[0]});
    mine.picks = PicksOf({{rows[0], static_cast<std::uint8_t>(top - 1)}});
    CHECK(ch::Content(1, 1, 0, mine, ch::Size::big, lv::Table()) == std::vector<std::uint8_t>{rows[0]});
    // Nothing of mine can go up, or no pick at all: the refills.
    const std::vector<std::uint8_t> refill{lv::kFillerHeart, lv::kFillerMagic};
    mine.picks = PicksOf({{rows[0], static_cast<std::uint8_t>(top)}});
    CHECK(ch::Content(1, 1, 0, mine, ch::Size::small, lv::Table()) == refill);
    mine.picks = {};
    mine.held = {{lv::kGrantHeart, 1}};   // (what my inventory holds is no pick of mine)
    CHECK(ch::Content(1, 1, 0, mine, ch::Size::big, lv::Table()) == refill);
}

TEST_CASE("rogue chest: its place: where it fell, else a free floor point within 3 m, never on a player") {
    const std::vector<ch::Marker> floor{ch::Marker(2, 0, 0), ch::Marker(3.5f, 0, 0), ch::Marker(0, 6, 1)};
    ch::Ground g;
    g.floor = floor;
    CHECK(ch::PlaceFor({0, 0, 0}, g) == Point{0, 0, 0});
    g.players = {Point{0.5f, 0, 0}};
    CHECK(ch::PlaceFor({0, 0, 0}, g) == Point{2, 0, 0});   // (1.5 m off him exactly: not nearer than that)
    g.players = {Point{0.6f, 0, 0}};
    CHECK_FALSE(ch::PlaceFor({0, 0, 0}, g).has_value());   // (the next is past 3 m, the last another floor)
    g.players = {Point{0.4f, 0, 0}};
    g.free = [](const Point& p) { return p[0] != 2.0f; };
    CHECK_FALSE(ch::PlaceFor({0, 0, 0}, g).has_value());
    ch::Ground field;
    field.circle = {{Point{100, 0, 100}, 60.0f}};
    CHECK(ch::PlaceFor({100, 0, 156}, field).has_value());
    CHECK_FALSE(ch::PlaceFor({100, 0, 158}, field).has_value());
}

TEST_CASE("rogue chest: one a wave, one standing, none on a boss wave, a refused one is no chest") {
    Game g;
    g.Falls({5, 0, 0});
    g.Falls({9, 0, 0});
    g.Step();
    REQUIRE(g.out.make.has_value());
    CHECK_FALSE(g.out.make->big);
    CHECK(g.out.make->at == Point{5, 0, 0});
    CHECK(g.chests.Now().state == ch::State::none);   // (asked, not made yet: nothing said)
    CHECK(g.lines.empty());
    g.Step();
    CHECK(g.chests.Now().state == ch::State::standing);
    CHECK(g.chests.Now().number == 1);
    CHECK(g.Count(What::left) == 1);
    g.Falls({9, 0, 0});
    g.Step();
    g.in.wave = 7;           // the next wave: one still stands
    g.Falls({9, 0, 0});
    g.Step();
    g.Step();
    CHECK(g.makes_asked == 1);
    // Not opened by the end of wave 7: gone, then deleted.
    g.in.wave = 8;
    g.Step();
    CHECK(g.Count(What::gone) == 1);
    CHECK(g.removes == 0);
    g.Step(ch::kGoneMs);
    CHECK(g.removes == 1);
    g.Chest();
    CHECK(g.chests.Now().number == 2);
    CHECK(g.chests.Now().wave == 8);
    // A boss wave: the standing one goes at its start, and it leaves none.
    g.in.wave = 10;
    g.in.boss_wave = true;
    g.Falls({5, 0, 0}, true);
    g.Step();
    CHECK(g.chests.Now().state == ch::State::gone);
    g.Step(ch::kGoneMs);
    g.Falls({5, 0, 0}, true);
    g.Step();
    CHECK(g.makes_asked == 2);
    // The game makes none: this wave has no chest, the next may.
    g.in.wave = 11;
    g.in.boss_wave = false;
    g.makes = false;
    g.Falls({5, 0, 0});
    g.Step();
    g.Step();
    g.Falls({5, 0, 0});
    g.Step();
    CHECK(g.makes_asked == 3);
    CHECK(g.Count(What::left) == 2);
    g.makes = true;
    g.in.wave = 12;
    g.Chest();
    CHECK(g.chests.Now().number == 3);
}

TEST_CASE("rogue chest: a boss wave's start takes the last wave's chest too") {
    Game g;
    g.in.wave = 9;
    g.Chest();
    g.in.wave = 10;
    g.Step();
    CHECK(g.chests.Now().state == ch::State::standing);
    g.in.boss_wave = true;
    g.Step();
    CHECK(g.chests.Now().state == ch::State::gone);
}

TEST_CASE("rogue chest: a player where the elite fell: the chest waits for him to step off, in its wave") {
    Game g;
    g.Falls({0.5f, 0, 0});
    g.Step();
    CHECK(g.makes_asked == 0);
    g.in.ground.players = {Point{4, 0, 0}};
    g.Step();
    CHECK(g.makes_asked == 1);
    Game late;
    late.Falls({0.5f, 0, 0});
    late.Step();
    late.in.wave = 7;
    late.Step();
    late.in.ground.players.clear();
    late.Step();
    CHECK(late.makes_asked == 0);
}

TEST_CASE("rogue chest: a champion leaves the big one, two levels, its wave's elites leave none") {
    Game g;
    g.in.wave = 5;
    g.in.champion_wave = true;
    g.Falls({5, 0, 0});
    g.Step();
    CHECK(g.makes_asked == 0);
    g.Chest({5, 0, 0}, true);
    CHECK(g.chests.Now().size == ch::Size::big);
    REQUIRE(g.lines.size() == 1);
    CHECK(g.lines[0].size == ch::Size::big);
    g.Open();
    const auto grant = g.chests.TakeGrant();
    REQUIRE(grant.has_value());
    CHECK(grant->size == ch::Size::big);
    // The arena cannot make the big actor: the small one, the same content.
    Game small;
    small.in.wave = 5;
    small.in.champion_wave = true;
    small.in.big_works = false;
    small.Falls({5, 0, 0}, true);
    small.Step();
    REQUIRE(small.out.make.has_value());
    CHECK_FALSE(small.out.make->big);
    small.Step();
    CHECK(small.chests.Now().size == ch::Size::big);
    // Neither: none, said in the log once.
    Game none;
    none.in.small_works = none.in.big_works = false;
    none.Falls({5, 0, 0});
    none.Step();
    CHECK(none.makes_asked == 0);
    CHECK(none.out.log.size() == 1);
    // The wave before left one: the champion's comes when that one goes.
    Game busy;
    busy.in.wave = 14;
    busy.Chest({5, 0, 0});
    busy.in.wave = 15;
    busy.in.champion_wave = true;
    busy.Falls({12, 0, 0}, true);
    busy.Step();
    CHECK(busy.makes_asked == 1);
    busy.Open();
    busy.in.event = false;
    busy.Step(ch::kDeleteMs);
    busy.Step();
    busy.Step();
    CHECK(busy.makes_asked == 2);
    CHECK(busy.chests.Now().size == ch::Size::big);
}

TEST_CASE("rogue chest: solo: our Link opens it: one gift, invincible while the opening plays, gone 4 s after") {
    Game g;
    g.Chest();
    CHECK_FALSE(g.chests.TakeGrant().has_value());
    g.in.lid = ch::Lid::left;   // (nobody of ours near: not our doing)
    g.Step();
    CHECK(g.chests.Now().state == ch::State::standing);
    g.Open();
    CHECK(g.chests.Now().state == ch::State::opened);
    CHECK(g.chests.Opening());
    const auto grant = g.chests.TakeGrant();
    REQUIRE(grant.has_value());
    CHECK(grant->number == 1);
    CHECK_FALSE(g.chests.TakeGrant().has_value());
    g.chests.Granted(1, {{{17, 3}, {}}});
    CHECK(g.chests.OpenedByMe() == 1);
    g.Step(2000);
    CHECK(g.chests.Opening());
    g.in.event = false;
    g.Step();
    CHECK_FALSE(g.chests.Opening());
    CHECK(g.removes == 0);
    g.Step(ch::kDeleteMs);
    CHECK(g.removes == 1);
    for (int i = 0; i < 5; ++i) g.Step(1000);
    CHECK(g.removes == 1);
    CHECK_FALSE(g.chests.TakeGrant().has_value());
    CHECK(g.lines.size() == 1);   // (the levels say our own line)
}

TEST_CASE("rogue chest: safe while the opening's box waits for A, and its chest stays, not for ever") {
    Game g;
    g.Chest();
    g.Open();
    g.Step(30000);                // (the box is still up, the others' enemies go on)
    CHECK(g.chests.Opening());
    CHECK(g.removes == 0);
    g.Step(ch::kOpeningMs);
    CHECK_FALSE(g.chests.Opening());
    CHECK(g.removes == 1);
    // No event of our Link's at all: off after 1.5 s.
    Game none;
    none.Chest();
    none.Open();
    none.in.event = false;
    Game quiet;
    quiet.Chest();
    quiet.in.link = quiet.chests.Now().at;
    quiet.in.lid = ch::Lid::left;
    quiet.Step();
    CHECK(quiet.chests.Opening());
    quiet.Step(ch::kNoEventMs);
    CHECK_FALSE(quiet.chests.Opening());
    // The run's end takes everything.
    Game over;
    over.Chest();
    over.Open();
    over.in.waves = false;
    over.Step();
    CHECK_FALSE(over.chests.Opening());
    CHECK(over.removes == 1);
    CHECK(over.chests.Value().empty());
}

TEST_CASE("rogue chest: a session: a guest opens it, only he gets the gift, everyone reads who and what") {
    Game host(1, true), guest(2, false), far(3, false);
    host.Chest();
    const auto tell = [&] {
        for (Game* a : {&host, &guest, &far}) {
            for (Game* b : {&host, &guest, &far}) {
                if (a != b) a->Tell(*b);
            }
        }
    };
    tell();
    guest.stands = far.stands = host.stands;
    guest.in.lid = far.in.lid = ch::Lid::closed;
    guest.Step();
    far.Step();
    CHECK(guest.Count(What::left) == 1);
    guest.Open();
    CHECK(guest.chests.Opening());               // (at once, before the host answers)
    CHECK_FALSE(guest.chests.TakeGrant().has_value());
    tell();
    host.Step();
    CHECK(host.chests.Now().opener == 2);
    CHECK(host.out.show_lid);
    tell();
    guest.Step();
    far.Step();
    CHECK(far.out.show_lid);
    CHECK_FALSE(guest.out.show_lid);
    REQUIRE(guest.chests.TakeGrant().has_value());
    CHECK(far.chests.Gave(2, 17, far.in.now_ms));   // (his picks came first: the chest's line is on its way)
    CHECK_FALSE(far.chests.Gave(1, 17, far.in.now_ms));
    guest.chests.Granted(1, {{{17, 3}, {}}});
    tell();
    host.Step();
    far.Step();
    for (const Game* g : {&host, &far}) {
        REQUIRE(g->Count(What::opened) == 1);
        CHECK(g->lines.back().player == 2);
        CHECK(g->lines.back().got[0] == std::pair<std::uint8_t, std::uint8_t>{17, 3});
    }
    CHECK(far.chests.Gave(2, 17, far.in.now_ms));
    CHECK_FALSE(far.chests.Gave(2, 18, far.in.now_ms));
    CHECK_FALSE(host.chests.TakeGrant().has_value());
    // The guest's opening still plays: his chest stays; then it goes.
    host.Step(ch::kDeleteMs);
    CHECK(host.removes == 0);
    guest.in.event = false;
    guest.Step();
    tell();
    host.Step();
    CHECK(host.removes == 1);
    tell();
    guest.Step();
    far.Step();
    CHECK(guest.Count(What::gone) + far.Count(What::gone) + host.Count(What::gone) == 0);
}

TEST_CASE("rogue chest: two asks at once: the nearer, then the lower number, the other reads who was first") {
    Game host(1, true);
    host.Chest();
    host.in.player_at = [](std::uint8_t p) -> std::optional<Point> {
        return p == 2 ? Point{8, 0, 0} : Point{5, 0, 1};
    };
    host.chests.HearAsk(2, ch::PackAsk({1, 0, {}, true}));
    host.chests.HearAsk(3, ch::PackAsk({1, 1, {}, true}));
    host.Step();
    CHECK(host.chests.Now().opener == 3);
    CHECK(host.chests.Now().seat == 1);
    Game even(1, true);
    even.Chest();
    even.chests.HearAsk(3, ch::PackAsk({1, 0, {}, true}));
    even.chests.HearAsk(2, ch::PackAsk({1, 0, {}, true}));
    even.Step();
    CHECK(even.chests.Now().opener == 2);
    // The one who was second: his lid is open, no gift, the line.
    Game second(3, false);
    second.chests.Hear(ch::PackChest({ch::Size::small, 1, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    second.stands = Point{5, 0, 0};
    second.in.lid = ch::Lid::closed;
    second.Step();
    second.Open();
    second.chests.Hear(even.chests.Value());
    second.Step();
    CHECK(second.Count(What::first) == 1);
    CHECK(second.lines.back().player == 2);
    CHECK_FALSE(second.out.show_lid);
    CHECK_FALSE(second.chests.TakeGrant().has_value());
}

TEST_CASE("rogue chest: who is not in the arena, or asks for another chest, is never the opener") {
    Game host(1, true);
    host.Chest();
    host.in.player_in = [](std::uint8_t p) { return p != 2; };
    host.chests.HearAsk(2, ch::PackAsk({1, 0, {}, true}));
    host.chests.HearAsk(3, ch::PackAsk({7, 0, {}, true}));
    host.Step();
    CHECK(host.chests.Now().state == ch::State::standing);
    host.chests.HearAsk(3, ch::PackAsk({1, 0, {}, true}));
    host.chests.HearAsk(3, {});   // (he left)
    host.Step();
    CHECK(host.chests.Now().state == ch::State::standing);
}

TEST_CASE("rogue chest: an ask that comes just after its time still wins") {
    Game host(1, true);
    host.Chest();
    host.in.wave = 8;
    host.Step();
    CHECK(host.chests.Now().state == ch::State::gone);
    host.chests.HearAsk(2, ch::PackAsk({1, 0, {}, false}));
    host.Step();
    CHECK(host.chests.Now().state == ch::State::opened);
    CHECK(host.chests.Now().opener == 2);
    host.Step(ch::kDeleteMs);
    CHECK(host.removes == 1);
    host.chests.HearAsk(3, ch::PackAsk({1, 0, {}, false}));   // (deleted: nothing to win)
    host.Step();
    CHECK(host.chests.Now().opener == 2);
}

TEST_CASE("rogue chest: a joiner finds the one that stands, one opened before him is no news and no gift") {
    Game join(4, false);
    join.chests.Hear(ch::PackChest({ch::Size::small, 3, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    join.Step();
    CHECK(join.Count(What::left) == 1);
    CHECK(join.chests.Where() == Point{5, 0, 0});
    Game late(4, false);
    late.chests.Hear(ch::PackChest({ch::Size::small, 3, 6, ch::State::opened, 4, 0, {5, 0, 0}}));
    late.Step();   // (it was ours before we left the run)
    CHECK(late.lines.empty());
    CHECK(late.out.show_lid);   // (his copy is new, so closed: it opens, or he would open it again)
    late.Step();
    CHECK_FALSE(late.out.show_lid);
    CHECK_FALSE(late.chests.TakeGrant().has_value());
    // An older game in the run: the value is cleared and comes back: nothing is said twice.
    join.chests.Hear({});
    join.Step();
    CHECK_FALSE(join.chests.Where().has_value());
    join.chests.Hear(ch::PackChest({ch::Size::small, 3, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    join.Step();
    CHECK(join.lines.size() == 1);
    CHECK(join.chests.Now().state == ch::State::standing);
}

TEST_CASE("rogue chest: a new owner goes on with it: the same number, made again only when it is not here") {
    Game g(2, false);
    g.chests.Hear(ch::PackChest({ch::Size::small, 3, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    g.stands = Point{5, 0, 0};
    g.Step();
    g.in.owner = true;
    g.chests.TakeOver();
    g.Step(5000);
    CHECK(g.makes_asked == 0);
    CHECK(g.chests.Value() == ch::PackChest({ch::Size::small, 3, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    g.Falls({9, 0, 0});           // (its wave had its chest)
    g.Step();
    g.stands.reset();             // it went with the old owner
    g.Step();
    CHECK(g.makes_asked == 0);
    g.Step(ch::kRemakeMs);
    CHECK(g.makes_asked == 1);
    g.Step();
    CHECK(g.chests.Now().number == 3);
    CHECK(g.Count(What::left) == 1);
    g.Open();
    CHECK(g.chests.TakeGrant().has_value());
    g.in.event = false;
    g.Step();
    g.Step(ch::kDeleteMs);
    CHECK(g.removes == 1);
    g.in.wave = 7;
    g.Chest({9, 0, 0});
    CHECK(g.chests.Now().number == 4);
    // The game makes it no more: given up.
    Game lost(1, true);
    lost.Chest();
    lost.makes = false;
    lost.stands.reset();
    for (int i = 0; i < 20; ++i) lost.Step(ch::kRemakeMs);
    CHECK(lost.makes_asked == 1 + ch::kRemakes);
    CHECK(lost.Count(What::gone) == 1);
}

TEST_CASE("rogue chest: a game that knows no chests comes in: none stands, none is made") {
    Game g(1, true);
    g.Chest();
    g.in.allowed = false;
    g.Step();
    CHECK(g.removes == 1);
    CHECK(g.chests.Value().empty());
    g.in.wave = 7;
    g.Falls({5, 0, 0});
    g.Step();
    CHECK(g.makes_asked == 1);
    g.in.allowed = true;
    g.Chest();
    CHECK(g.chests.Now().number == 2);
}

TEST_CASE("rogue chest: a seat of ours opens it: the ask names the seat, a form or a downed Link opens nothing") {
    Game g(2, false);
    g.chests.Hear(ch::PackChest({ch::Size::small, 1, 6, ch::State::standing, 0, 0, {5, 0, 0}}));
    g.stands = Point{5, 0, 0};
    g.in.lid = ch::Lid::closed;
    g.Step();
    g.in.link.reset();
    g.in.lid = ch::Lid::left;
    g.Step();
    CHECK(g.chests.AskValue().empty());
    g.in.seats = {{2, Point{5, 0, 1}}};
    g.Step();
    const auto ask = ch::UnpackAsk(g.chests.AskValue());
    REQUIRE(ask.has_value());
    CHECK(ask->seat == 2);
    CHECK(ask->opening);
}

TEST_CASE("rogue chest: the host opens it: the guest's copy opens too and pays nothing") {
    Game host(1, true), guest(2, false);
    host.Chest();
    host.Tell(guest);
    guest.stands = host.stands;
    guest.in.lid = ch::Lid::closed;
    guest.Step();
    host.Open();
    CHECK(host.chests.TakeGrant().has_value());
    CHECK_FALSE(host.out.show_lid);
    host.Tell(guest);
    guest.Step();
    CHECK(guest.out.show_lid);
    CHECK_FALSE(guest.chests.TakeGrant().has_value());
    // He presses A all the same: no second gift, and the chest stays the host's.
    guest.Open();
    guest.Tell(host);
    host.Step();
    host.Tell(guest);
    guest.Step();
    CHECK(host.chests.Now().opener == 1);
    CHECK_FALSE(guest.chests.TakeGrant().has_value());
    CHECK_FALSE(host.chests.TakeGrant().has_value());
}

TEST_CASE("rogue chest: host and guest open it in the same moment: one gift between them, whoever is nearer") {
    for (const bool guest_nearer : {false, true}) {
        Game host(1, true), guest(2, false);
        host.Chest();
        host.Tell(guest);
        guest.stands = host.stands;
        guest.in.lid = ch::Lid::closed;
        guest.Step();
        guest.Open();
        guest.Tell(host);   // (his ask and our Link's opening come in one step)
        const Point at = host.chests.Now().at;
        host.in.player_at = [=](std::uint8_t) {
            return std::optional<Point>(Point{at[0] + (guest_nearer ? 0.5f : 2.0f), at[1], at[2]});
        };
        host.in.link = Point{at[0] + 1.0f, at[1], at[2]};
        host.in.lid = ch::Lid::left;
        host.in.event = true;
        host.Step();
        host.Tell(guest);
        guest.Step();
        const int host_got = host.chests.TakeGrant().has_value(), guest_got = guest.chests.TakeGrant().has_value();
        CHECK(host_got + guest_got == 1);
        CHECK((guest_got == 1) == guest_nearer);
        CHECK(host.Count(What::first) + guest.Count(What::first) == 1);
        CHECK_FALSE(host.out.show_lid);    // (both lids opened by themselves)
        CHECK_FALSE(guest.out.show_lid);
    }
}

namespace {
constexpr std::uint64_t kMain = 0x80000000, kActor = 0x5000, kMem = 0x9000;
struct Guest : CoopPuppet::Guest {
    std::map<std::uint64_t, std::uint8_t> bytes{};
    bool Read(std::uint64_t a, void* out, std::size_t n) override {
        for (std::size_t i = 0; i < n; ++i) static_cast<std::uint8_t*>(out)[i] = bytes[a + i];
        return true;
    }
    bool Write(std::uint64_t a, const void* in, std::size_t n) override {
        for (std::size_t i = 0; i < n; ++i) bytes[a + i] = static_cast<const std::uint8_t*>(in)[i];
        return true;
    }
};
struct LidGame {
    ch::LidPlayer lid{};
    Guest guest{};
    std::string pose = "CloseWait";
    std::string name{CoopRogueProp::kChestSmall};
    std::uint64_t now = 1000;
    std::vector<std::string> played{};
    std::vector<std::uint64_t> texts{};   // where each played name stands
    int mallocs = 0;
    int marks = 0;
    bool locked = false;      // the game's setter leaves the key alone
    LidGame() { Board("IsOpened"); }
    template <typename V>
    void Put(std::uint64_t at, V v) { guest.Write(at, &v, sizeof v); }
    // The chest's blackboard: two bools, the second named 'key'.
    void Board(const std::string& key) {
        namespace bb = CoopBrainState::addr;
        Put<std::uint64_t>(kActor + bb::kActorComponents, 0x6000);
        Put<std::uint64_t>(0x6000, 0x6100);
        Put<std::uint64_t>(0x6100 + bb::kHolderBlackboard, 0x7000);
        Put<std::int32_t>(0x7000 + bb::kBoolNameCount, 2);
        Put<std::int32_t>(0x7000 + bb::kBoolValueCount, 2);
        Put<std::uint64_t>(0x7000 + bb::kBoolNames, 0x7400);
        Put<std::uint64_t>(0x7000 + bb::kBoolValues, 0x7500);
        Put<std::uint64_t>(0x7400, 0x7600);
        Put<std::uint64_t>(0x7408, 0x7700);
        guest.Write(0x7600, "IsOpenedOnce", 13);
        guest.Write(0x7700, key.c_str(), key.size() + 1);
    }
    bool Opened() { return guest.bytes[0x7501] != 0; }
    // One frame; the play call's command as the game would read it.
    void Frame(std::uint64_t ms = 16) {
        now += ms;
        const ch::LidPlayer::Facts facts{
            [this](std::uint64_t a, const std::string& n) { return a == kActor && n == name; },
            [this](std::uint64_t) { return std::optional<std::string>(pose); }};
        auto call = lid.Next(guest, false, 0, now, kMain, facts);
        while (call) {
            std::uint64_t result = 0;
            if (call->function == kMain + CoopPuppet::addr::kMalloc) {
                ++mallocs;
                result = kMem;
            } else if (call->function == kMain + CoopBrainState::addr::kSetBool) {
                ++marks;
                CHECK(call->x[0] == 0x7000);
                CHECK(call->x[1] == 0x7408);
                std::uint8_t v = 0;
                guest.Read(call->x[2], &v, 1);
                if (!locked) guest.bytes[0x7501] = v;
            } else {
                REQUIRE(call->function == kMain + CoopPuppet::addr::kPlayAs);
                std::uint64_t actor = 0, text = 0;
                guest.Read(call->x[0], &actor, 8);
                guest.Read(call->x[0] + 8, &text, 8);
                CHECK(actor == kActor);
                std::string s;
                for (char c = 0; guest.Read(text + s.size(), &c, 1) && c != '\0';) s += c;
                played.push_back(s);
                texts.push_back(text);
            }
            call = lid.Next(guest, true, result, now, kMain, facts);
        }
    }
    void Watch(std::uint16_t number = 1) {
        lid.Watch(kActor, number, name, CoopObjects::ChestOpening(name));
    }
};
}  // namespace

TEST_CASE("rogue chest lid: our own opening is seen once it left its closed pose, and nothing is played") {
    LidGame g;
    g.Frame();
    CHECK(g.lid.Now() == ch::Lid::unread);
    g.Watch();
    g.pose = "FrontOpenSmall";   // (never seen closed: not an opening)
    g.Frame();
    CHECK(g.lid.Now() == ch::Lid::unread);
    g.pose = "CloseWait";
    g.Frame();
    CHECK(g.lid.Now() == ch::Lid::closed);
    g.pose = "FrontOpenSmall";
    g.Frame();
    CHECK(g.lid.Now() == ch::Lid::left);
    g.lid.Show();                // (ours is open: another player's changes nothing)
    g.Frame(5000);
    CHECK(g.played.empty());
    CHECK(g.mallocs == 0);
    CHECK(g.marks == 0);
    g.pose = "CloseWait";
    g.Watch(2);                  // the next chest
    g.Frame();
    CHECK(g.lid.Now() == ch::Lid::closed);
}

TEST_CASE("rogue chest lid: another player's opening plays the chest's own, then its open idle, and is not ours") {
    for (const auto& [name, opening] : {std::pair{CoopRogueProp::kChestSmall, "FrontOpenSmall"},
                                        std::pair{CoopRogueProp::kChestBig, "FrontOpen"}}) {
        LidGame g;
        g.name = std::string(name);
        g.Watch();
        g.Frame();
        g.lid.Show();
        g.Frame();
        g.Frame();
        REQUIRE(g.played == std::vector<std::string>{opening});
        g.pose = opening;
        g.Frame(500);
        CHECK(g.played.size() == 1);
        CHECK(g.Opened());         // (its own AI takes it as opened: no "Open" here, no second pay)
        CHECK(g.guest.bytes[0x7500] == 0);
        g.Frame(ch::kLidMs);
        CHECK(g.played == std::vector<std::string>{opening, "OpenWait"});
        CHECK(g.texts[0] != g.texts[1]);   // (the slot may still hold the first name's pointer)
        g.pose = "OpenWait";
        g.Frame(5000);
        CHECK(g.played.size() == 2);
        CHECK(g.marks == 1);
        CHECK(g.lid.Now() == ch::Lid::closed);   // (never "left": nobody here opened it)
    }
}

TEST_CASE("rogue chest lid: an opening that does not take is tried twice, another actor at the address is left alone") {
    LidGame g;
    g.Watch();
    g.Frame();
    g.lid.Show();
    for (int i = 0; i < 10; ++i) g.Frame(ch::kLidTryMs);
    CHECK(g.played.size() == 2);
    LidGame other;
    other.Watch();
    other.Frame();
    other.lid.Show();
    other.name = "Obj_Pot_A_01";
    other.Frame();
    other.Frame();
    CHECK(other.played.empty());
}

TEST_CASE("rogue chest lid: a copy that comes after the opening opens too, and a key the game keeps is given up") {
    LidGame g;
    g.lid.Watch(0, 1, {}, {});   // (another player's chest, our copy not made yet)
    g.lid.Show();
    g.Frame();
    CHECK(g.played.empty());
    g.Watch();
    for (int i = 0; i < 4; ++i) g.Frame();
    CHECK(g.played.size() == 1);
    CHECK(g.Opened());
    // Made again, closed: opened again.
    g.guest.bytes[0x7501] = 0;
    g.lid.Watch(0, 1, {}, {});
    g.Watch();
    for (int i = 0; i < 4; ++i) g.Frame();
    CHECK(g.played.size() == 2);
    CHECK(g.Opened());
    // The game keeps the key, or the chest has none: a few tries, one note.
    LidGame locked;
    locked.locked = true;
    locked.Watch();
    locked.lid.Show();
    for (int i = 0; i < 10; ++i) locked.Frame();
    CHECK(locked.marks == static_cast<int>(ch::kMarkTries));
    CHECK(locked.lid.TakeNotes().size() == 1);
    LidGame none;
    none.Board("IsOpen");
    none.Watch();
    none.lid.Show();
    for (int i = 0; i < 10; ++i) none.Frame();
    CHECK(none.marks == 0);
    CHECK(none.lid.TakeNotes().size() == 1);
}
