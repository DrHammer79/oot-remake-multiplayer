// Steam ways (design-direct-connection-0144 phase 1): the way probe ("OCM") and the two ways measured.
#include <doctest/doctest.h>

#include <string>

#include "coop/net/path_pair.hpp"
#include "coop/protocol/path_probe.hpp"

using namespace coop::protocol;
using coop::net::PathPair;

namespace {
PathKey key_of(std::uint8_t b) {
  PathKey k{};
  k.fill(b);
  return k;
}

// The server's side: an ask answered with the same serial and time.
std::array<std::uint8_t, kPathProbeBytes> answer_of(const PathPair::Probe& p, const PathKey& key) {
  auto read = read_probe(p.bytes, key);
  REQUIRE(read.has_value());
  read->kind = ProbeKind::answer;
  return encode_probe(*read, key);
}
}  // namespace

TEST_CASE("path probe: signed, read back only with its key, never ENet's or a punch's first bytes") {
  const PathKey key = key_of(7);
  const PathProbe p{ProbeKind::ask, 42, 9, 123456789};
  const auto bytes = encode_probe(p, key);
  CHECK(bytes[0] == 'O');
  CHECK(bytes[2] == 'M');
  CHECK(looks_like_probe(bytes));
  CHECK(probe_path(bytes) == 42u);
  CHECK(read_probe(bytes, key) == p);
  CHECK_FALSE(read_probe(bytes, key_of(8)).has_value());
  auto cut = bytes;
  cut[13] ^= 1;   // the time changed: the MAC no longer fits
  CHECK_FALSE(read_probe(cut, key).has_value());
  CHECK_FALSE(looks_like_probe(std::span<const std::uint8_t>(bytes.data(), bytes.size() - 1)));
  const std::array<std::uint8_t, 4> punch{'O', 'C', 'P', 1};
  CHECK_FALSE(probe_path(punch).has_value());
}

TEST_CASE("path probe: the serial window takes each serial once, a little older ones too, never a very old one") {
  ProbeWindow w;
  CHECK_FALSE(w.take(0));
  CHECK(w.take(10));
  CHECK_FALSE(w.take(10));
  CHECK(w.take(8));
  CHECK_FALSE(w.take(8));
  CHECK(w.take(200));
  CHECK_FALSE(w.take(136));   // 64 behind
  CHECK(w.take(137));
}

TEST_CASE("path pair: probes 5 a second for 5 s then 1 a second on each open way, medians and losses per way") {
  const PathKey key = key_of(3);
  std::uint64_t now = 1'000'000;
  PathPair pair(7, key, "room", now);
  // Only the first way until the Steam way opens.
  auto out = pair.tick(now);
  REQUIRE(out.size() == 1);
  CHECK(out[0].way == PathPair::Way::first);
  pair.set_steam(true, now);
  std::size_t first = 0, steam = 0;
  for (int i = 0; i < 100; ++i) {   // 10 s in 100 ms steps
    now += 100'000;
    for (const auto& p : pair.tick(now)) {
      (p.way == PathPair::Way::first ? first : steam) += 1;
      // The room way answers in 104 ms, the Steam way in 61 ms; the room way loses every 10th.
      const auto answer = answer_of(p, key);
      if (p.way == PathPair::Way::first) {
        if (first % 10 != 0) CHECK(pair.receive(PathPair::Way::first, answer, now + 104'000));
      } else {
        CHECK(pair.receive(PathPair::Way::steam, answer, now + 61'000));
        CHECK_FALSE(pair.receive(PathPair::Way::steam, answer, now + 62'000));   // (once only)
      }
    }
  }
  CHECK(steam >= 29);   // 5 s at 5 a second, then 5 s at 1 a second
  CHECK(steam <= 31);
  now += 3'000'000;
  pair.tick(now);   // the unanswered ones count as lost now
  CHECK(pair.stats(PathPair::Way::first).median_ms == 104u);
  CHECK(pair.stats(PathPair::Way::steam).median_ms == 61u);
  CHECK(pair.stats(PathPair::Way::first).lost >= 1);
  CHECK(pair.stats(PathPair::Way::steam).lost == 0);
  // An answer on the wrong way, or with a wrong key, is not taken.
  for (const auto& p : pair.tick(now + 1'000'000)) {
    const auto answer = answer_of(p, key);
    const auto other = p.way == PathPair::Way::first ? PathPair::Way::steam : PathPair::Way::first;
    CHECK_FALSE(pair.receive(other, answer, now + 1'010'000));
    auto bad = answer;
    bad[kPathProbeBytes - 1] ^= 1;
    CHECK_FALSE(pair.receive(p.way, bad, now + 1'010'000));
  }
  // The line every 30 s: both figures, the way in use (phase 1: the first), no address.
  const auto line = pair.line(1'000'000 + 30'000'000);
  REQUIRE(line.has_value());
  CHECK(line->rfind("coop: net: ways: room 104 ms (", 0) == 0);
  CHECK(line->find(", Steam 61 ms: using room") != std::string::npos);
  CHECK_FALSE(pair.line(1'000'000 + 31'000'000).has_value());
  pair.set_steam(false, now);
  CHECK(pair.text().find("Steam not open") != std::string::npos);
}
