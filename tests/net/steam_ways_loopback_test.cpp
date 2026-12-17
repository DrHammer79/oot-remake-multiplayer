// Steam ways end to end (design-direct-connection-0144 phase 1): the real client and the real server on 127.0.0.1;
// the guest joins through a tap (its first way, as the relay or the join helper carry it) and gets a second tap as its
// Steam way (as the guest and host helpers carry it). Way probes cross both, ENet's intercept takes them on both ends.
#include <doctest/doctest.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <enet/enet.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <thread>
#include <vector>

#include "coop/net/client.hpp"
#include "coop/protocol/messages/session.hpp"
#include "coop/protocol/path_probe.hpp"
#include "enet_server.hpp"

namespace proto = coop::protocol;
using coop::net::Client;
using coop::net::ClientConfig;
using coop::net::EventKind;
using coop::net::State;

namespace {

struct EnetLife {
  EnetLife() { REQUIRE(enet_initialize() == 0); }
  ~EnetLife() { enet_deinitialize(); }
};

// Client <-> tap <-> server; keeps a copy of every datagram, both ways.
class Tap {
 public:
  explicit Tap(std::uint16_t server_port) {
    outer_ = open();
    inner_ = open();
    ENetAddress got{};
    REQUIRE(enet_socket_get_address(outer_, &got) == 0);
    port_ = got.port;
    REQUIRE(enet_address_set_host_ip(&server_, "127.0.0.1") == 0);
    server_.port = server_port;
  }
  ~Tap() {
    enet_socket_destroy(outer_);
    enet_socket_destroy(inner_);
  }
  Tap(const Tap&) = delete;
  Tap& operator=(const Tap&) = delete;

  std::uint16_t port() const { return port_; }

  void service() {
    std::uint8_t data[65536];
    ENetBuffer buffer{};
    for (;;) {  // client to server
      ENetAddress from{};
      buffer.data = data;
      buffer.dataLength = sizeof data;
      const int n = enet_socket_receive(outer_, &from, &buffer, 1);
      if (n <= 0) break;
      client_ = from;
      have_client_ = true;
      pass(inner_, server_, data, static_cast<std::size_t>(n));
    }
    for (;;) {  // server to client
      ENetAddress from{};
      buffer.data = data;
      buffer.dataLength = sizeof data;
      const int n = enet_socket_receive(inner_, &from, &buffer, 1);
      if (n <= 0) break;
      if (have_client_) pass(outer_, client_, data, static_cast<std::size_t>(n));
    }
  }

  // Some datagram that went through holds these bytes.
  bool saw(const std::string& text) const {
    for (const auto& d : seen_) {
      if (std::search(d.begin(), d.end(), text.begin(), text.end()) != d.end()) return true;
    }
    return false;
  }

 private:
  static ENetSocket open() {
    const ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    REQUIRE(s != ENET_SOCKET_NULL);
    ENetAddress any{};
    REQUIRE(enet_address_set_host_ip(&any, "127.0.0.1") == 0);
    any.port = 0;
    REQUIRE(enet_socket_bind(s, &any) == 0);
    REQUIRE(enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1) == 0);
    return s;
  }
  void pass(ENetSocket out, const ENetAddress& to, std::uint8_t* data, std::size_t n) {
    seen_.emplace_back(data, data + n);
    ENetBuffer b{};
    b.data = data;
    b.dataLength = n;
    enet_socket_send(out, &to, &b, 1);
  }

  ENetSocket outer_ = ENET_SOCKET_NULL;
  ENetSocket inner_ = ENET_SOCKET_NULL;
  ENetAddress server_{};
  ENetAddress client_{};
  bool have_client_ = false;
  std::uint16_t port_ = 0;
  std::vector<std::vector<std::uint8_t>> seen_;
};
  ClientConfig config_to(std::uint16_t port, const std::string& name, std::vector<std::string>* log) {
  ClientConfig c;
  c.host = "127.0.0.1";
  c.port = port;
  c.hello.build_id = "steam ways test";
  c.hello.game_build_id = "e0f3ccfaf50065ae";
  c.hello.game_version = "1.1.1";
  c.hello.nickname = name;
  c.join_password = "deku-sprout-31";
  c.retry_first_ms = 50;
  c.retry_max_ms = 400;
  c.first_way = "room";
  if (log != nullptr) c.log = [log](const std::string& line) { log->push_back(line); };
  return c;
}

constexpr std::uint64_t kHostMember = 0x0110000100000101ull;
constexpr std::uint64_t kGuestMember = 0x0110000100000a0aull;

struct Ways {
  EnetLife enet;
  coop::server::EnetServer server;
  Tap room;    // the guest's first way
  Tap steam;   // its Steam way
  std::vector<std::string> log;
  Client host;
  Client guest;
  Ways()
      : server(options()), room(start_server()), steam(server.port()),
        host(config_to(server.port(), "Link", nullptr)), guest(config_to(room.port(), "Saria", &log)) {}
  std::uint16_t start_server() {
    REQUIRE(server.start());
    return server.port();
  }
  static coop::server::ServerOptions options() {
    coop::server::ServerOptions o;
    o.port = 0;
    o.bind = 0x7F000001u;
    o.session.join_password = "deku-sprout-31";
    o.session.seed_gate = false;
    return o;
  }
  bool pump(const std::function<bool()>& done, int ms = 5000) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < until) {
      server.service(1);
      host.service(0);
      room.service();
      steam.service();
      guest.service(0);
      room.service();
      steam.service();
      if (done()) return true;
    }
    return false;
  }
};

}  // namespace

TEST_CASE("steam ways: a guest's probes cross its first way and its Steam way, answered by the server, never by ENet") {
  Ways w;
  REQUIRE(w.host.start());
  REQUIRE(w.pump([&] { return w.host.state() == State::connected; }));
  REQUIRE(w.guest.start());
  REQUIRE(w.pump([&] { return w.guest.state() == State::connected; }));
  w.server.session().set_steam_host(kHostMember);
  w.guest.set_steam_here(kGuestMember);
  std::optional<std::uint64_t> host_member;
  REQUIRE(w.pump([&] { return (host_member = w.guest.take_steam_host()).has_value(); }));
  CHECK(*host_member == kHostMember);
  CHECK(w.server.session().take_steam_orders() ==
        std::vector<coop::server::Session::SteamOrder>{{true, kGuestMember}});
  // The guest's helper dialled and said OPEN: its game port is the Steam tap.
  w.guest.set_steam_way(w.steam.port(), 0);
  w.pump([] { return false; }, 1500);
  const auto text = w.guest.ways_text();
  REQUIRE(text.has_value());
  CAPTURE(*text);
  CHECK(text->rfind("coop: net: ways: room ", 0) == 0);
  CHECK(text->find("room no answer") == std::string::npos);
  CHECK(text->find("Steam no answer") == std::string::npos);
  CHECK(text->find("Steam not open") == std::string::npos);
  CHECK(text->find(": using room") != std::string::npos);
  CHECK(w.room.saw("OCM"));    // (the first way carried probes)
  CHECK(w.steam.saw("OCM"));   // (and the Steam way)
  CHECK(w.server.session().stats().path_probes >= 10);
  CHECK(w.server.session().stats().path_probes_refused == 0);
  CHECK(w.guest.state() == State::connected);   // ENet never saw one
  CHECK(w.host.state() == State::connected);
  CHECK_FALSE(w.host.take_steam_host().has_value());   // (a game without Steam gets no new message)
  // The Steam way ends ("NO WAY"): its probes stop, the session goes on.
  w.guest.set_steam_way(0, 0);
  w.pump([] { return false; }, 300);
  CHECK(w.guest.ways_text()->find("Steam not open") != std::string::npos);
  CHECK(w.guest.state() == State::connected);
  for (const std::string& line : w.log) {
    CAPTURE(line);
    CHECK(line.find("127.0.0.1") == std::string::npos);
    CHECK(line.find(std::to_string(kHostMember)) == std::string::npos);
    CHECK(line.find(std::to_string(w.steam.port())) == std::string::npos);
  }
}
