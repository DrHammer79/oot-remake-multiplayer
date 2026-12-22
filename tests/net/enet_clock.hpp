// ENet's own clock, held by a test: ENet reads the time the test gave, and no time passes inside or between its calls.
//
// enet_time_set only offsets ENet's clock, which runs on in real time: a thread that stands still between setting it
// and ENet's read of it (a PC with 30 compilers running) gave ENet hundreds of ms the test never stepped, and ENet sent
// again what was on its way. coop_protocol_tests links ENet's win32.c / unix.c with its enet_time_get under another name
// (tests/CMakeLists.txt) and enet_clock.cpp's in its place, for ENet and for our code that asks it (LateRound): ENet's
// clock as always, until an EnetClock lives.
#pragma once

#include <enet/enet.h>

#include <cstdint>

namespace coop_test {

struct EnetClock {
  explicit EnetClock(enet_uint32 ms);  // held from here on
  ~EnetClock();                        // ENet's own clock again
  EnetClock(const EnetClock&) = delete;
  EnetClock& operator=(const EnetClock&) = delete;
  void set(enet_uint32 ms);
};

// One clock for a whole loopback test: ENet's (held) and, given to them as now_us, the client's and the server's. Time
// passes only in step(). Before it does, everything sent so far has reached its socket: step() sends a datagram of its
// own after it over the same loopback and waits for that one. So a thread that stands still costs the test real time,
// and none of the time its rules are about.
class SteppedTime {
 public:
  SteppedTime();
  ~SteppedTime();
  SteppedTime(const SteppedTime&) = delete;
  SteppedTime& operator=(const SteppedTime&) = delete;

  std::uint64_t us() const { return us_; }
  std::uint64_t ms() const { return us_ / 1000; }
  void step(std::uint32_t ms = 1);
  void landed();  // everything sent so far is in its socket; no time passes

 private:
  std::uint64_t us_ = 1'000'000'000;
  EnetClock enet_{1'000'000};  // (us_ in ms)
  ENetSocket mark_ = ENET_SOCKET_NULL;
  ENetAddress mark_at_{};
};

}  // namespace coop_test
