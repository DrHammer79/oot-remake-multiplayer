// SPDX-License-Identifier: GPL-3.0-or-later
// Trial of Courage, the features' wire (coop_rogue_wire.h; design-trial-six-merge-0153 section 1).
#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "coop/protocol/codec.hpp"
#include "coop/protocol/messages/session.hpp"
#include "coop_rogue_wire.h"

namespace {
namespace wire = CoopRogueWire;
using wire::Bytes;
Bytes Body(std::size_t n) {
    Bytes b;
    for (std::size_t i = 0; i < n; ++i) b.push_back(static_cast<std::uint8_t>(i + 1));
    return b;
}
}  // namespace

TEST_CASE("rogue wire: the mod id and the keys are ones the channel takes, and the id is co-op's own") {
    CHECK(coop::protocol::is_mod_id(wire::kModId));
    CHECK(wire::kMostValue == coop::protocol::kMaxModDataBytes);
    for (const std::string_view key : {wire::kShrineKey, wire::kChestKey, wire::kPotsKey, wire::kTallyKey, wire::kAskKey}) {
        CHECK(coop::protocol::is_mod_key(key));
    }
    CHECK(wire::OwnId("coop"));
    CHECK(wire::OwnId("coop.trial"));
    CHECK(wire::OwnId("coop.ping"));
    CHECK(wire::OwnId("coop.card"));
    CHECK_FALSE(wire::OwnId("coop.trials"));
    CHECK_FALSE(wire::OwnId("coop-trial"));
    CHECK_FALSE(wire::OwnId(""));
}

TEST_CASE("rogue wire: the run tag is out_run's low byte, never 0") {
    CHECK(wire::RunTag(0) == 1);
    CHECK(wire::RunTag(7) == 8);
    CHECK(wire::RunTag(254) == 255);
    CHECK(wire::RunTag(255) == 1);   // (OutTag 256: its low byte 0)
    CHECK(wire::RunTag(0xffffu) == 1);
}

TEST_CASE("rogue wire: an owner's value: the head, then the body, whole sizes as the contract's table") {
    const Bytes v = wire::Pack(7, Body(3));
    CHECK(v == Bytes{1, 8, 1, 2, 3});
    const auto body = wire::Read(v, 7, 3);
    REQUIRE(body);
    CHECK(Bytes(body->begin(), body->end()) == Body(3));
    CHECK(wire::Pack(7, Body(6)).size() == 8);     // shrine, none standing
    CHECK(wire::Pack(7, Body(36)).size() == 38);   // ... three
    CHECK(wire::Pack(7, Body(21)).size() == 23);   // chest
    CHECK(wire::Pack(7, Body(20)).size() == 22);   // pots
    CHECK(wire::Pack(7, Body(62)).size() == 64);   // tally
    CHECK(wire::PackAsk(Body(5)) == Bytes{1, 1, 2, 3, 4, 5});
    CHECK(wire::Pack(7, {}).empty());              // (the cleared value)
    CHECK(wire::PackAsk({}).empty());
    CHECK(wire::Pack(7, Body(63)).empty());        // (too long: never sent cut)
    CHECK(wire::PackAsk(Body(64)).empty());
}

TEST_CASE("rogue wire: a reader drops another run's value, version 0 and a short one, and takes a longer newer one") {
    const Bytes v = wire::Pack(7, Body(6));
    CHECK_FALSE(wire::Read(v, 8, 6));
    CHECK(wire::Read(v, 7, 6));
    CHECK_FALSE(wire::Read(v, 7, 7));
    CHECK_FALSE(wire::Read(Bytes{}, 7, 0));
    CHECK_FALSE(wire::Read(Bytes{1, 8}, 7, 0));   // (a head alone says nothing)
    Bytes old = v;
    old[0] = 0;
    CHECK_FALSE(wire::Read(old, 7, 6));
    Bytes newer = wire::Pack(7, Body(10));
    newer[0] = 9;
    const auto body = wire::Read(newer, 7, 6);
    REQUIRE(body);
    CHECK(body->size() == 10);
    CHECK((*body)[5] == 6);
    CHECK(wire::ReadAsk(wire::PackAsk(Body(5)), 5));
    CHECK_FALSE(wire::ReadAsk(wire::PackAsk(Body(4)), 5));
    CHECK_FALSE(wire::ReadAsk(Bytes{0, 1, 2, 3, 4, 5}, 5));
    CHECK_FALSE(wire::ReadAsk(Bytes{}, 0));
}
