// SPDX-License-Identifier: GPL-3.0-or-later
// The "Look there" ping's pure part (lichii/hook/coop_ping.h).
#include <doctest/doctest.h>

#include <limits>
#include <string>
#include <vector>

#include "coop_ping.h"

namespace {
constexpr std::uint64_t kZl = 1u << 8, kStick = 1u << 5, kForms = 1u << 4, kA = 1u;

CoopPing::Ping Chest() {
    CoopPing::Ping p;
    p.seq = 7;
    p.on_actor = true;
    p.scene = 0x12345678u;
    p.at = {1.5f, -2.0f, 30.25f};
    p.object = coop::protocol::ObjectId{coop::protocol::ObjectKind::placed, 0, 0x1122334455667788ull};
    return p;
}
}  // namespace

TEST_CASE("ping: the value round trips, with and without a shared object") {
    auto p = Chest();
    auto bytes = CoopPing::Encode(p);
    CHECK(bytes.size() == CoopPing::kBytes);
    CHECK(CoopPing::Decode(bytes) == p);
    p.object.reset();
    p.danger = true;
    CHECK(CoopPing::Decode(CoopPing::Encode(p)) == p);
}

TEST_CASE("ping: a value that is not ours is refused") {
    auto bytes = CoopPing::Encode(Chest());
    CHECK_FALSE(CoopPing::Decode(std::vector<std::uint8_t>{}).has_value());
    auto shorter = bytes;
    shorter.pop_back();
    CHECK_FALSE(CoopPing::Decode(shorter).has_value());
    auto version = bytes;
    version[0] = 99;
    CHECK_FALSE(CoopPing::Decode(version).has_value());
    auto p = Chest();
    p.at[1] = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(CoopPing::Decode(CoopPing::Encode(p)).has_value());
}

TEST_CASE("ping: the text fits a balloon label and keeps whole letters") {
    CHECK(CoopPing::Text("Saria", false) == "Saria: here!");
    CHECK(CoopPing::Text("Saria", true) == "Saria: danger!");
    std::string long_name;
    for (int i = 0; i < 40; ++i) long_name += "\xC3\xA9";
    const std::string t = CoopPing::Text(long_name, true);
    CHECK(t.size() <= CoopPing::kMaxText);
    CHECK(t.ends_with(": danger!"));
    CHECK((t.size() - std::string(": danger!").size()) % 2 == 0);  // no half letter
}

TEST_CASE("ping: ZL and a fresh press of the other stick pings, and the game does not get that press") {
    CoopPing::PadRule r;
    CHECK(r.Step(kZl, kZl, kStick, kForms, true).ping == false);
    auto out = r.Step(kZl | kStick | kA, kZl, kStick, kForms, true);
    CHECK(out.ping);
    CHECK(out.buttons == (kZl | kA));
    out = r.Step(kZl | kStick, kZl, kStick, kForms, true);
    CHECK_FALSE(out.ping);
    CHECK(out.buttons == kZl);
    out = r.Step(kStick, kZl, kStick, kForms, true);  // ZL let go first: still ours until the stick is up
    CHECK(out.buttons == 0);
    CHECK(r.Step(0, kZl, kStick, kForms, true).buttons == 0);
}

TEST_CASE("ping: without ZL, without a session or with the forms button held the press is the game's") {
    CoopPing::PadRule r;
    auto out = r.Step(kStick, kZl, kStick, kForms, true);
    CHECK_FALSE(out.ping);
    CHECK(out.buttons == kStick);
    out = r.Step(kZl | kStick, kZl, kStick, kForms, true);  // held before ZL: not a fresh press
    CHECK_FALSE(out.ping);
    CHECK(out.buttons == (kZl | kStick));
    r.Step(kZl, kZl, kStick, kForms, false);
    out = r.Step(kZl | kStick, kZl, kStick, kForms, false);
    CHECK_FALSE(out.ping);
    CHECK(out.buttons == (kZl | kStick));
    r.Step(kZl, kZl, kStick, kForms, true);
    out = r.Step(kZl | kStick | kForms, kZl, kStick, kForms, true);
    CHECK_FALSE(out.ping);
    CHECK(out.buttons == (kZl | kStick | kForms));
}

TEST_CASE("ping: the forms button joining a taken press gives the press back") {
    CoopPing::PadRule r;
    CHECK(r.Step(kZl | kStick, kZl, kStick, kForms, true).ping);
    CHECK(r.Step(kZl | kStick | kForms, kZl, kStick, kForms, true).buttons == (kZl | kStick | kForms));
}

TEST_CASE("ping: after a load the value still held is not heard again") {
    CoopPing::Board b;
    const std::vector<std::uint8_t> here = {2};
    const auto value = CoopPing::Encode(Chest());
    CHECK(b.Note(2, value, 100));
    b.Clear();
    CHECK(b.Live(200, Chest().scene, here).empty());
    CHECK_FALSE(b.Note(2, value, 300));
}

TEST_CASE("ping: one ping per two seconds") {
    CoopPing::Limiter l;
    CHECK(l.Allow(1000));
    CHECK_FALSE(l.Allow(2999));
    CHECK(l.Allow(3000));
}

TEST_CASE("ping: a ping shows for five seconds, in the same scene, while its player is here") {
    CoopPing::Board b;
    const std::vector<std::uint8_t> here = {1, 2};
    const auto value = CoopPing::Encode(Chest());
    CHECK(b.Note(2, value, 100));
    CHECK_FALSE(b.Note(2, value, 200));  // the same value again is not a new ping
    CHECK(b.Live(200, Chest().scene, here).size() == 1);
    CHECK(b.Live(200, Chest().scene + 1, here).empty());
    CHECK(b.Live(100 + CoopPing::kShowMs, Chest().scene, here).empty());
    CHECK_FALSE(b.Note(2, value, 100 + CoopPing::kShowMs));  // still kept by the channel: not shown again
    CHECK_FALSE(b.Note(2, {}, 9000));                        // the sender cleared it
    CHECK(b.Note(2, value, 9100));
    CHECK(b.Live(9100, Chest().scene, std::vector<std::uint8_t>{1}).empty());  // that player left
}
