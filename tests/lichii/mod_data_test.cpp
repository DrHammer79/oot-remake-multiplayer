// SPDX-License-Identifier: GPL-3.0-or-later
// The mods' data channel (lichii/hook/coop_mod_data.*, issue 250): this game's values and the others', what is sent
// when, and the changes the mods hear.
#include <doctest/doctest.h>

#include <chrono>
#include <functional>
#include <string>
#include <variant>
#include <vector>

#include <enet/enet.h>

#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop_mod_data.h"
#include "enet_server.hpp"

using namespace CoopModData;
namespace proto = coop::protocol;

namespace {
Bytes B(const std::string& s) { return Bytes(s.begin(), s.end()); }

struct EnetLife {
    EnetLife() { REQUIRE(enet_initialize() == 0); }
    ~EnetLife() { enet_deinitialize(); }
};

coop::net::ClientConfig ConfigFor(std::uint16_t port, const std::string& name) {
    coop::net::ClientConfig c;
    c.host = "127.0.0.1";
    c.port = port;
    c.hello.build_id = "coop-tests 0";
    c.hello.game_build_id = "e0f3ccfaf50065ae";
    c.hello.game_version = "1.1.1";
    c.hello.nickname = name;
    c.join_password = "test-pass";
    return c;
}
}  // namespace

TEST_CASE("mod data store: own values within the limits, alone too") {
    Store s;
    CHECK(s.Set("my-mod", "score", B("12")) == SetResult::done);
    CHECK(s.Get(0, "my-mod", "score") == B("12"));
    CHECK(s.Set("My Mod", "score", B("1")) == SetResult::bad_id);
    CHECK(s.Set("my-mod", "Score", B("1")) == SetResult::bad_key);
    CHECK(s.Set("my-mod", "k", Bytes(proto::kMaxModDataBytes + 1, 1)) == SetResult::too_long);
    CHECK(s.Set("my-mod", "k", Bytes(proto::kMaxModDataBytes, 1)) == SetResult::done);
    for (std::size_t k = 2; k < proto::kMaxModDataKeysPerMod; ++k) {
        CHECK(s.Set("my-mod", "k" + std::to_string(k), B("x")) == SetResult::done);
    }
    CHECK(s.Set("my-mod", "one_more", B("x")) == SetResult::too_many_keys);
    CHECK(s.Set("my-mod", "score", B("13")) == SetResult::done);  // a kept key still changes
    CHECK(s.Set("my-mod", "score", {}) == SetResult::done);       // a clear makes room
    CHECK_FALSE(s.Get(0, "my-mod", "score"));
    CHECK(s.Set("my-mod", "one_more", B("x")) == SetResult::done);
    for (std::size_t m = 1; m < proto::kMaxModDataMods; ++m) {
        CHECK(s.Set("mod" + std::to_string(m), "k", B("x")) == SetResult::done);
    }
    CHECK(s.Set("mod99", "k", B("x")) == SetResult::too_many_mods);
    CHECK(s.Set("mod99", "k", {}) == SetResult::done);  // clearing what is not there is fine
    // Alone nothing is sent.
    CHECK_FALSE(s.Next(0));
}

TEST_CASE("mod data store: sends each change once, a clear first, one each quarter second, all again on a new connection") {
    Store s;
    CHECK(s.Set("a", "x", B("1")) == SetResult::done);
    s.Welcomed(2);
    std::uint64_t now = 10'000;
    auto next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "x", B("1")});
    s.MarkSent(*next, now, s.connection());
    CHECK_FALSE(s.Next(now + 100));  // nothing due
    s.Set("a", "x", B("2"));
    s.Set("a", "y", B("3"));
    CHECK_FALSE(s.Next(now + proto::kModDataSendGapMs - 1));  // the gap
    now += proto::kModDataSendGapMs;
    next = s.Next(now);
    REQUIRE(next);
    // The turn goes on after the last key sent (x): y first, then x again.
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "y", B("3")});
    // Not sent (the client refused it): still due.
    CHECK(s.Next(now) == next);
    s.MarkSent(*next, now, s.connection());
    now += proto::kModDataSendGapMs;
    next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "x", B("2")});
    s.MarkSent(*next, now, s.connection());
    // A clear goes before a key the server has not got yet.
    s.Set("a", "x", {});
    s.Set("a", "y", B("3"));  // the same value: the server has it, not sent again
    s.Set("a", "z", B("4"));
    now += proto::kModDataSendGapMs;
    next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "x", {}});
    s.MarkSent(*next, now, s.connection());
    now += proto::kModDataSendGapMs;
    next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "z", B("4")});
    s.MarkSent(*next, now, s.connection());
    now += proto::kModDataSendGapMs;
    CHECK_FALSE(s.Next(now));
    // A new connection: the server knows none of ours.
    s.Left();
    CHECK_FALSE(s.Next(now));
    CHECK(s.Get(0, "a", "y") == B("3"));  // kept for the next session
    s.Welcomed(1);
    next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "y", B("3")});
    s.MarkSent(*next, now, s.connection());
    now += proto::kModDataSendGapMs;
    next = s.Next(now);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "a", "z", B("4")});
    s.MarkSent(*next, now, s.connection());
    now += proto::kModDataSendGapMs;
    CHECK_FALSE(s.Next(now));
}

TEST_CASE("mod data store: a key that changes all the time keeps no other back") {
    Store s;
    s.Welcomed(2);
    s.Set("z", "late", B("1"));
    std::uint64_t now = 10'000;
    bool late = false;
    for (int i = 0; i < 4; ++i) {
        s.Set("a", "score", B(std::to_string(i)));
        const auto next = s.Next(now);
        REQUIRE(next);
        late |= next->mod_id == "z";
        s.MarkSent(*next, now, s.connection());
        now += proto::kModDataSendGapMs;
    }
    CHECK(late);
}

TEST_CASE("mod data store: the others' values, their changes, and forgetting them") {
    Store s;
    s.Welcomed(1);
    s.Received(proto::ModData{2, "coop", "skin", B("malon")});
    s.Received(proto::ModData{2, "coop", "skin", B("malon")});  // the same: no change
    s.Received(proto::ModData{3, "hello-mod", "wave", B("1")});
    s.Received(proto::ModData{1, "hello-mod", "wave", B("9")});  // our own number: never ours from the wire
    s.Received(proto::ModData{3, "hello-mod", "gone", {}});      // a clear of nothing
    CHECK(s.Get(2, "coop", "skin") == B("malon"));
    CHECK_FALSE(s.Get(1, "hello-mod", "wave"));
    CHECK(s.TakeChanges() == std::vector<Change>{{2, "coop", "skin", B("malon")}, {3, "hello-mod", "wave", B("1")}});
    CHECK(s.TakeChanges().empty());
    s.Received(proto::ModData{3, "hello-mod", "wave", {}});
    CHECK_FALSE(s.Get(3, "hello-mod", "wave"));
    s.Received(proto::ModData{3, "hello-mod", "wave", B("2")});
    s.PlayerLeft(3);
    CHECK_FALSE(s.Get(3, "hello-mod", "wave"));
    CHECK(s.TakeChanges() == std::vector<Change>{{3, "hello-mod", "wave", {}},
                                                 {3, "hello-mod", "wave", B("2")},
                                                 {3, "hello-mod", "wave", {}}});
    // Leaving the session forgets the others (a clear each), so a mod never keeps a stale value.
    s.Left();
    CHECK_FALSE(s.Get(2, "coop", "skin"));
    CHECK(s.TakeChanges() == std::vector<Change>{{2, "coop", "skin", {}}});
    CHECK(s.number() == 0);
}

TEST_CASE("mod data store: co-op's double defence key: set, cleared, gone when the player leaves") {
    // Game A says it; game B, on the other side of the server, keeps it per player.
    Store a;
    a.Welcomed(1);
    const Bytes on{1};
    CHECK(a.Set(kCoopModId, kDefenceKey, on) == SetResult::done);
    auto next = a.Next(10'000);
    REQUIRE(next);
    CHECK(*next == proto::ModData{proto::kPlayerSelf, "coop", "defence", on});
    Store b;
    b.Welcomed(2);
    b.Received(proto::ModData{1, next->mod_id, next->key, next->value});  // the server stamps A's number
    CHECK(b.Get(1, kCoopModId, kDefenceKey) == on);
    CHECK_FALSE(b.Get(2, kCoopModId, kDefenceKey));  // B's own: not said
    a.MarkSent(*next, 10'000, a.connection());
    CHECK(a.Set(kCoopModId, kDefenceKey, {}) == SetResult::done);  // another save without it
    next = a.Next(10'000 + proto::kModDataSendGapMs);
    REQUIRE(next);
    CHECK(next->value.empty());
    b.Received(proto::ModData{1, next->mod_id, next->key, next->value});
    CHECK_FALSE(b.Get(1, kCoopModId, kDefenceKey));
    b.Received(proto::ModData{1, "coop", "defence", on});
    b.PlayerLeft(1);
    CHECK_FALSE(b.Get(1, kCoopModId, kDefenceKey));
}

TEST_CASE("mod data store: changes nobody takes are capped, the oldest dropped") {
    Store s;
    s.Welcomed(1);
    for (std::size_t i = 0; i < kMaxChanges + 3; ++i) {
        s.Received(proto::ModData{2, "m", "k", B(std::to_string(i))});
    }
    const auto changes = s.TakeChanges();
    CHECK(changes.size() == kMaxChanges);
    CHECK(changes.back().value == B(std::to_string(kMaxChanges + 2)));
    CHECK(s.dropped() == 3);
}

TEST_CASE("mod data store: a send of a connection replaced before MarkSent is sent again on the new one") {
    Store s;
    s.Set("a", "x", B("1"));
    s.Welcomed(2);
    const auto next = s.Next(10'000);
    REQUIRE(next);
    const std::uint64_t old_connection = s.connection();
    s.Welcomed(2);  // a reconnect between the send and MarkSent
    s.MarkSent(*next, 10'000, old_connection);
    CHECK(s.Next(10'000) == next);  // still due on the new connection
    s.MarkSent(*next, 10'000, s.connection());
    CHECK_FALSE(s.Next(20'000));
}

TEST_CASE("fix-trial-host-cancel-wait-0145: a key its player cleared reads apart from a player gone or a new connection") {
    Store s;
    s.Welcomed(1);
    s.Received(proto::ModData{2, "coop", "trial_run", B("run")});
    CHECK_FALSE(s.Cleared(2, "coop", "trial_run"));                 // a value: not cleared
    s.Received(proto::ModData{2, "coop", "trial_run", {}});
    CHECK_FALSE(s.Get(2, "coop", "trial_run"));
    CHECK(s.Cleared(2, "coop", "trial_run"));                       // its own clear, still here
    CHECK_FALSE(s.Cleared(2, "coop", "trial_me"));
    CHECK_FALSE(s.Cleared(3, "coop", "trial_run"));
    s.Received(proto::ModData{2, "coop", "never", {}});             // a clear of nothing we had: no word
    CHECK_FALSE(s.Cleared(2, "coop", "never"));
    s.Received(proto::ModData{2, "coop", "trial_run", B("next")});  // a value again
    CHECK_FALSE(s.Cleared(2, "coop", "trial_run"));
    s.Received(proto::ModData{2, "coop", "trial_run", {}});
    CHECK(s.Cleared(2, "coop", "trial_run"));
    s.PlayerLeft(2);                                                  // a player gone: no value, not its clear
    CHECK_FALSE(s.Cleared(2, "coop", "trial_run"));
    s.Received(proto::ModData{2, "coop", "trial_run", B("run")});
    s.Received(proto::ModData{2, "coop", "trial_run", {}});
    CHECK(s.Cleared(2, "coop", "trial_run"));
    s.Welcomed(1);                                                    // our reconnect: the server sends its values again
    CHECK_FALSE(s.Cleared(2, "coop", "trial_run"));
    s.Received(proto::ModData{2, "coop", "trial_run", B("run")});
    s.Received(proto::ModData{2, "coop", "trial_run", {}});
    s.Left();                                                         // out of the session
    CHECK_FALSE(s.Cleared(2, "coop", "trial_run"));
}

TEST_CASE("fix-mod-data-stale-frame-left-0152: a not-connected frame clears only when the next one says so too") {
    using NC = Store::NotConnected;
    Store s;
    CHECK(s.FrameNotConnected() == NC::nothing);  // alone
    CHECK(s.FrameNotConnected() == NC::nothing);
    s.Set("coop", "trial_me", B("me"));
    s.Welcomed(2);
    s.Received(proto::ModData{1, "coop", "trial_run", B("run")});
    CHECK(s.FrameNotConnected() == NC::stale);  // its report was read before the welcome
    CHECK(s.number() == 2);
    CHECK(s.Get(1, "coop", "trial_run") == B("run"));
    CHECK(s.Next(1000));
    s.FrameConnected();
    CHECK(s.FrameNotConnected() == NC::stale);  // never two in a row: kept
    s.Welcomed(3);                              // a rejoin between two such frames is a connection of its own
    CHECK(s.FrameNotConnected() == NC::stale);
    CHECK(s.number() == 3);
    s.Received(proto::ModData{1, "coop", "trial_run", B("run")});
    s.TakeChanges();
    CHECK(s.FrameNotConnected() == NC::dropped);  // a real stop without a disconnect event
    CHECK(s.number() == 0);
    CHECK_FALSE(s.Get(1, "coop", "trial_run"));
    CHECK(s.TakeChanges().size() == 1);  // the mods hear it
    CHECK_FALSE(s.Next(5000));
    CHECK(s.Get(0, "coop", "trial_me") == B("me"));  // ours stays for the next session
    CHECK(s.FrameNotConnected() == NC::nothing);
}

// The game's order (coop_hook.cpp): the frame reads its report (Session::frame), the network thread is welcomed, and the
// same frame's end calls Frame with that report's word.
TEST_CASE("fix-mod-data-stale-frame-left-0152: a guest welcomed during a frame keeps its number, names and values, and sends") {
    EnetLife enet;
    coop::server::ServerOptions o;
    o.port = 0;
    o.bind = 0x7F000001u;  // 127.0.0.1 only
    o.session.join_password = "test-pass";
    o.session.seed_gate = false;  // (these games send no MOD_LIST)
    coop::server::EnetServer server(o);
    REQUIRE(server.start());

    std::vector<proto::ModData> host_heard;
    coop::host::SessionSettings host_settings;
    host_settings.on_event = [&](const coop::net::Event& e, coop::net::Client&) {
        if (e.kind != coop::net::EventKind::message) return;
        if (const auto* d = std::get_if<proto::ModData>(&e.message)) host_heard.push_back(*d);
    };
    coop::net::Client host_client(ConfigFor(server.port(), "Link"));
    coop::host::Session host(host_client, std::move(host_settings));
    coop::host::SessionSettings our_settings;
    our_settings.on_event = [](const coop::net::Event& e, coop::net::Client& c) { OnEvent(e, c); };
    coop::net::Client our_client(ConfigFor(server.port(), "Zelda"));
    coop::host::Session us(our_client, std::move(our_settings));

    const auto pump = [&](const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(120);  // (only ends a failed wait)
        while (std::chrono::steady_clock::now() < end) {
            server.service(1);
            host.service();
            us.service();
            if (done()) return true;
        }
        return false;
    };
    REQUIRE(host_client.start());
    REQUIRE(pump([&] { return host_client.state() == coop::net::State::connected; }));
    REQUIRE(host_client.send(proto::Message{proto::ModData{proto::kPlayerSelf, "coop", "trial_run", B("run")}}));
    const std::uint8_t host_number = host_client.player_number();

    TakeChanges();
    REQUIRE(Set("coop", "trial_me", B("me")) == SetResult::done);
    REQUIRE(our_client.start());
    const auto stale = us.frame(std::nullopt, nullptr);
    REQUIRE_FALSE(stale.connected);
    REQUIRE(pump([&] { return Get(host_number, "coop", "trial_run").has_value(); }));
    const std::uint8_t number = our_client.player_number();
    REQUIRE(number != 0);
    REQUIRE(MyNumber() == number);

    Frame(stale.connected ? &us : nullptr, 10'000);
    CHECK(MyNumber() == number);
    CHECK(Get(host_number, "coop", "trial_run") == B("run"));
    CHECK(Players().size() == 2);

    const auto fresh = us.frame(std::nullopt, nullptr);
    REQUIRE(fresh.connected);
    Frame(fresh.connected ? &us : nullptr, 10'016);
    for (int i = 0; i < 200 && host_heard.empty(); ++i) pump([] { return true; });
    REQUIRE(host_heard.size() == 1);
    CHECK(host_heard.front() == proto::ModData{number, "coop", "trial_me", B("me")});

    // Our session ends and no disconnect event comes: gone with the second frame that says so.
    Frame(nullptr, 10'032);
    Frame(nullptr, 10'048);
    CHECK(MyNumber() == 0);
    CHECK(Players().empty());
    CHECK_FALSE(Get(host_number, "coop", "trial_run"));
    Set("coop", "trial_me", {});
    TakeChanges();
}
