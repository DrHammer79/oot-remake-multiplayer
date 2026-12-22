#include "enet_clock.hpp"

#include <doctest/doctest.h>

#include <atomic>

namespace {
std::atomic<bool> held{false};
std::atomic<enet_uint32> held_ms{0};
}  // namespace

extern "C" enet_uint32 coop_test_os_enet_time_get(void);  // ENet's own (tests/CMakeLists.txt)
extern "C" enet_uint32 enet_time_get(void) { return held ? held_ms.load() : coop_test_os_enet_time_get(); }

namespace coop_test {

EnetClock::EnetClock(enet_uint32 ms) {
  held_ms = ms;
  held = true;
}
EnetClock::~EnetClock() { held = false; }
void EnetClock::set(enet_uint32 ms) { held_ms = ms; }

SteppedTime::SteppedTime() {
  REQUIRE(enet_initialize() == 0);
  mark_ = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
  REQUIRE(mark_ != ENET_SOCKET_NULL);
  ENetAddress any{};
  REQUIRE(enet_address_set_host_ip(&any, "127.0.0.1") == 0);
  any.port = 0;
  REQUIRE(enet_socket_bind(mark_, &any) == 0);
  REQUIRE(enet_socket_get_address(mark_, &mark_at_) == 0);
  REQUIRE(enet_socket_set_option(mark_, ENET_SOCKOPT_NONBLOCK, 1) == 0);
}
SteppedTime::~SteppedTime() {
  enet_socket_destroy(mark_);
  enet_deinitialize();
}

void SteppedTime::landed() {
  static std::uint32_t last = 0;
  std::uint32_t sent = ++last;
  ENetBuffer out{};
  out.data = &sent;
  out.dataLength = sizeof sent;
  std::uint32_t got = 0;
  for (int tries = 0; got != sent && tries < 100; ++tries) {
    if (enet_socket_send(mark_, &mark_at_, &out, 1) != static_cast<int>(sizeof sent)) continue;
    enet_uint32 condition = ENET_SOCKET_WAIT_RECEIVE;
    while (got != sent && enet_socket_wait(mark_, &condition, 1000) == 0 && (condition & ENET_SOCKET_WAIT_RECEIVE)) {
      ENetAddress from{};
      ENetBuffer in{};
      in.data = &got;
      in.dataLength = sizeof got;
      enet_socket_receive(mark_, &from, &in, 1);
      condition = ENET_SOCKET_WAIT_RECEIVE;
    }
  }
  REQUIRE(got == sent);
}

void SteppedTime::step(std::uint32_t ms) {
  landed();
  us_ += std::uint64_t{ms} * 1000;
  enet_.set(static_cast<enet_uint32>(us_ / 1000));
}

}  // namespace coop_test
