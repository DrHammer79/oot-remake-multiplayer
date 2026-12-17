#pragma once
// Steam ways (design-direct-connection-0144 phase 1): a joined game's two ways to its server, measured. The first way
// is the one it joined by (straight, the join helper, the relay room, the LAN); the Steam way is the guest helper's
// 127.0.0.1 port once it dialled the host over Steam (STEAM_PATH, "OPEN"). Signed probes ("OCM",
// coop/protocol/path_probe.hpp) go on both, 5 a second for the first 5 s of a way, then 1 a second: under 1 KB/s.
// Each way keeps the round trips of its last 10 answers; the game's log gets one "ways" line every 30 s. Phase 1
// moves nothing: ENet stays on the first way. Pure: no socket, no clock of its own.
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "coop/protocol/path_probe.hpp"

namespace coop::net {

class PathPair {
 public:
  enum class Way : std::uint8_t { first = 0, steam = 1 };
  static constexpr std::uint64_t kFastUs = 200'000;      // 5 a second ...
  static constexpr std::uint64_t kFastForUs = 5'000'000;  // ... for the first 5 s of a way
  static constexpr std::uint64_t kSlowUs = 1'000'000;     // then 1 a second
  static constexpr std::uint64_t kLostUs = 2'000'000;     // no answer in 2 s: lost
  static constexpr std::uint64_t kLineUs = 30'000'000;    // the "ways" line
  static constexpr std::size_t kKept = 10;                // round trips kept a way (the median's)

  struct Probe {
    Way way = Way::first;
    std::array<std::uint8_t, protocol::kPathProbeBytes> bytes{};
  };
  struct WayStats {
    bool open = false;
    std::optional<std::uint32_t> median_ms;   // none: no answer yet
    std::uint64_t sent = 0, answered = 0, lost = 0;
  };

  // first_name: how the first way is called in the line ("straight", "room", "LAN", ...).
  PathPair(std::uint32_t path, const protocol::PathKey& key, std::string first_name, std::uint64_t now_us);

  std::uint32_t path() const { return path_; }
  // The Steam way has a port now (its helper said OPEN), or not any more.
  void set_steam(bool open, std::uint64_t now_us);
  // The probes due now.
  std::vector<Probe> tick(std::uint64_t now_us);
  // A datagram that came on a way: true when it was an answer of this path that was taken.
  bool receive(Way way, std::span<const std::uint8_t> datagram, std::uint64_t now_us);
  WayStats stats(Way way) const;
  // The "ways" line when one is due (every 30 s): "coop: net: ways: straight 104 ms, Steam 61 ms: using straight".
  // No address, no Steam id.
  std::optional<std::string> line(std::uint64_t now_us);
  std::string text() const;

 private:
  struct WayState {
    bool open = false;
    std::uint64_t opened_us = 0, next_us = 0;
    std::deque<std::uint32_t> rtt_ms;
    std::uint64_t sent = 0, answered = 0, lost = 0;
  };
  struct Out {
    Way way;
    std::uint64_t sent_us;
  };
  WayState& state(Way way) { return ways_[static_cast<std::size_t>(way)]; }
  const WayState& state(Way way) const { return ways_[static_cast<std::size_t>(way)]; }

  std::uint32_t path_;
  protocol::PathKey key_;
  std::string first_name_;
  std::array<WayState, 2> ways_{};
  std::map<std::uint32_t, Out> out_;   // serial -> its way and when it went
  std::uint32_t serial_ = 0;
  std::uint64_t line_at_us_ = 0;
};

}  // namespace coop::net
