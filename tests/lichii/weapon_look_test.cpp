// Tests for the weapon look (lichii/hook/coop_weapon_look.h, design-trial-weapon-looks-0144 phase Q): the Ember Stick's
// own flame on our drawn Deku Stick, started with the game's search + emit, killed on our own handle.
#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "coop_weapon_look.h"

namespace {

using namespace CoopWeaponLook;

struct Run {
    Look look;
    std::vector<std::string> lines;
    std::uint64_t now = 1000;
    Say say = [this](const std::string& l) { lines.push_back(l); };
    std::optional<Ask> Next(Element want, const Piece& p) { return look.Next(Item::stick, want, p, now, say); }
    void Finish(bool found) { look.Finish(found, Item::stick, say); }
    bool Said(const std::string& part) const {
        for (const auto& l : lines) {
            if (l.find(part) != std::string::npos) return true;
        }
        return false;
    }
};

Piece Drawn(std::uint64_t actor = 0x100) { return Piece{actor, true, true, false}; }

// Runs the whole start on 'p' (nothing plays yet, both keys in the user).
void Start(Run& r, const Piece& p) {
    auto a = r.Next(Element::flame, p);
    REQUIRE(a);
    CHECK(a->op == Op::find);
    CHECK(a->key == "Chemical_Fire");
    r.Finish(false);
    a = r.Next(Element::flame, p);
    REQUIRE(a);
    CHECK(a->op == Op::search);
    CHECK(a->key == "Chemical_FireStart");
    r.Finish(true);
    a = r.Next(Element::flame, p);
    REQUIRE(a);
    CHECK(a->op == Op::emit);
    CHECK(a->handle == kStartHandle);
    r.Finish(false);
    a = r.Next(Element::flame, p);
    REQUIRE(a);
    CHECK(a->op == Op::search);
    CHECK(a->key == "Chemical_Fire");
    r.Finish(true);
    a = r.Next(Element::flame, p);
    REQUIRE(a);
    CHECK(a->op == Op::emit);
    CHECK(a->handle == kLoopHandle);
    CHECK(a->actor == p.actor);
    r.Finish(false);
}

}  // namespace

TEST_CASE("weapon look: only the stick's flame has keys in phase Q") {
    CHECK(KeysFor(Item::stick, Element::flame).loop == "Chemical_Fire");
    CHECK(KeysFor(Item::stick, Element::flame).start == "Chemical_FireStart");
    CHECK(KeysFor(Item::stick, Element::frost).loop.empty());
    CHECK(KeysFor(Item::sword, Element::flame).loop.empty());
    CHECK(KeysFor(Item::stick, Element::none).loop.empty());
}

TEST_CASE("weapon look: no row, nothing asked (solo and co-op idle)") {
    Run r;
    CHECK_FALSE(r.Next(Element::none, Drawn()));
    CHECK_FALSE(r.Next(Element::frost, Drawn()));
    CHECK_FALSE(r.look.Busy());
    CHECK(r.lines.empty());
}

TEST_CASE("weapon look: Ember Stick owned and the stick drawn: search, emit, put away: kill on our handle") {
    Run r;
    Start(r, Drawn());
    CHECK(r.look.On());
    CHECK(r.Said("weapon-look: stick flame on"));
    CHECK_FALSE(r.Next(Element::flame, Drawn()));  // burning as wanted: no call
    Piece away = Drawn();
    away.drawn = false;
    auto a = r.Next(Element::flame, away);
    REQUIRE(a);
    CHECK(a->op == Op::kill);
    CHECK(a->handle == kLoopHandle);
    r.Finish(false);
    CHECK_FALSE(r.look.On());
    CHECK_FALSE(r.look.Busy());
    CHECK(r.Said("off (put away)"));
    CHECK_FALSE(r.Next(Element::flame, away));
    // Drawn again: started again.
    Start(r, Drawn());
    CHECK(r.look.On());
}

TEST_CASE("weapon look: the row gone puts it out") {
    Run r;
    Start(r, Drawn());
    auto a = r.Next(Element::none, Drawn());
    REQUIRE(a);
    CHECK(a->op == Op::kill);
    r.Finish(false);
    CHECK(r.Said("off (the row is gone)"));
    CHECK_FALSE(r.look.Busy());
}

TEST_CASE("weapon look: a real fire already playing: ours is not started, asked again later") {
    Run r;
    auto a = r.Next(Element::flame, Drawn());
    REQUIRE(a);
    CHECK(a->op == Op::find);
    r.Finish(true);  // the game's own Chemical_Fire plays
    CHECK(r.Said("ours not started"));
    CHECK_FALSE(r.look.On());
    CHECK_FALSE(r.Next(Element::flame, Drawn()));
    r.now += Look::kRealWaitMs;
    a = r.Next(Element::flame, Drawn());
    REQUIRE(a);
    CHECK(a->op == Op::find);
}

TEST_CASE("weapon look: the chemistry's fire seen: never two flames") {
    Run r;
    Piece real = Drawn();
    real.real_fire = true;
    CHECK_FALSE(r.Next(Element::flame, real));  // not started on a burning stick
    Start(r, Drawn());
    auto a = r.Next(Element::flame, real);       // ours plays, then the stick catches at a torch
    REQUIRE(a);
    CHECK(a->op == Op::kill);
    r.Finish(false);
    CHECK(r.Said("off (a real fire caught it)"));
}

TEST_CASE("weapon look: a piece made again took its effect along, the new one starts unlit") {
    Run r;
    Start(r, Drawn(0x100));
    auto a = r.Next(Element::flame, Drawn(0x200));
    REQUIRE(a);
    CHECK(a->op == Op::find);  // no kill of the old one: it went with its actor
    CHECK(a->actor == 0x200);
    CHECK(r.Said("gone or made again"));
    // No stick at all (a load, the stick broke): nothing asked.
    Run q;
    Start(q, Drawn(0x100));
    CHECK_FALSE(q.Next(Element::flame, Piece{}));
    CHECK_FALSE(q.look.Busy());
}

TEST_CASE("weapon look: a user without the key is refused once") {
    Run r;
    r.Next(Element::flame, Drawn());
    r.Finish(false);
    r.Next(Element::flame, Drawn());
    r.Finish(false);  // no flash key: straight to the flame's search
    auto a = r.Next(Element::flame, Drawn());
    REQUIRE(a);
    CHECK(a->op == Op::search);
    CHECK(a->key == "Chemical_Fire");
    r.Finish(false);
    CHECK(r.Said("refused"));
    CHECK_FALSE(r.Next(Element::flame, Drawn()));
    CHECK_FALSE(r.look.Busy());
}

TEST_CASE("weapon look: a call not made is asked again, a start no longer wanted is dropped") {
    Run r;
    auto a = r.Next(Element::flame, Drawn());
    REQUIRE(a);
    CHECK_FALSE(r.Next(Element::flame, Drawn()));  // pending: nothing new
    r.look.Dropped();
    auto b = r.Next(Element::flame, Drawn());
    REQUIRE(b);
    CHECK(b->op == Op::find);
    r.Finish(false);
    Piece away = Drawn();
    away.drawn = false;
    CHECK_FALSE(r.Next(Element::flame, away));
    CHECK_FALSE(r.look.Busy());
}
