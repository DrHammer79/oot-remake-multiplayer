// One door opened by several players at the same moment costs the group one key (docs/dungeon.md, "Locked doors").
#include <doctest/doctest.h>

#include <algorithm>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "coop/host/flag_watcher.hpp"
#include "coop/protocol/codec.hpp"

namespace {
using namespace coop::host;
namespace proto = coop::protocol;
using proto::FlagEntry;
using proto::FlagKey;
using proto::FlagKind;
using Received = FlagWatcher::Received;

constexpr FlagKey kKeys{0x877bdceeu, 0};

std::uint32_t bits(std::int32_t v) { return static_cast<std::uint32_t>(v); }
FlagEntry total(std::int32_t n) { return {kKeys, FlagKind::int32, bits(n)}; }

// A game with one count of small keys, written as ItemFlagStore writes it (a change stops at 0, a total does not).
class KeyGame : public FlagStore {
 public:
  explicit KeyGame(std::int32_t n) : keys(n) {}
  std::optional<FlagEntry> read(FlagKey key) override {
    if (key != kKeys) return std::nullopt;
    return total(keys);
  }
  bool write(const FlagEntry& e) override {
    if (e.key != kKeys) return false;
    keys = e.kind == FlagKind::count_delta ? std::max(keys + static_cast<std::int32_t>(e.value), 0)
                                           : static_cast<std::int32_t>(e.value);
    lowest = std::min(lowest, keys);
    return true;
  }
  bool is_count(FlagKey key) override { return key == kKeys; }
  std::int32_t keys;
  std::int32_t lowest = 0;  // written by us
};

// The host (0) and guests over an ordered link, as the client and the server pass counts on: a guest's change is owed,
// one on its way at a time, and added to every total but a give-back.
struct Group {
  struct Guest {
    explicit Guest(std::int32_t keys) : game(keys) {}
    KeyGame game;
    FlagWatcher watcher{SharedFlags({kKeys}), FlagRole::player};
    std::deque<FlagEntry> owed;
    bool sent = false;
    std::vector<Received> got;
  };
  KeyGame host;
  FlagWatcher watcher{SharedFlags({kKeys}), FlagRole::host};
  std::vector<Received> host_got;
  std::deque<Guest> guests;
  std::uint32_t seq = 0;

  Group(std::int32_t keys, int n) : host(keys) {
    for (int i = 0; i < n; ++i) guests.emplace_back(keys);
    host_frame();
    for (auto& g : guests) guest_frame(g);
  }
  std::uint8_t number(const Guest& g) const {
    for (std::size_t i = 0; i < guests.size(); ++i) {
      if (&guests[i] == &g) return static_cast<std::uint8_t>(i + 2);
    }
    return 0;
  }
  static std::vector<proto::Message> decoded(const std::vector<Outgoing>& out) {
    std::vector<proto::Message> all;
    for (const auto& o : out) {
      proto::Message m;
      REQUIRE(proto::decode(o.bytes, m) == proto::Error::none);
      all.push_back(std::move(m));
    }
    return all;
  }
  void give_total(Guest& g, FlagEntry e) {
    std::int32_t sum = static_cast<std::int32_t>(e.value);
    for (const auto& o : g.owed) {
      if (o.kind == FlagKind::count_delta) sum += static_cast<std::int32_t>(o.value);
    }
    e.value = bits(sum);
    g.watcher.receive(proto::FlagState{1, {e}});
  }
  void guest_frame(Guest& g) {
    for (const auto& m : decoded(g.watcher.frame(g.game))) {
      if (const auto* set = std::get_if<proto::FlagSet>(&m)) g.owed.insert(g.owed.end(), set->flags.begin(), set->flags.end());
    }
    const auto got = g.watcher.take_received();
    g.got.insert(g.got.end(), got.begin(), got.end());
  }
  void send(Guest& g) {
    if (g.owed.empty() || g.sent) return;
    g.sent = true;
    const std::uint8_t n = number(g);
    watcher.receive(proto::FlagDelta{n, n, ++seq, 0, g.owed.front()});
    for (auto& o : guests) {
      if (&o != &g) o.watcher.receive(proto::FlagOrigin{n, {g.owed.front()}});
    }
  }
  void host_frame() {
    for (const auto& m : decoded(watcher.frame(host))) {
      if (const auto* ack = std::get_if<proto::FlagDeltaAck>(&m)) {
        Guest& g = guests[ack->to_player - 2u];
        g.owed.pop_front();
        g.sent = false;
        give_total(g, ack->entry);
      } else if (const auto* state = std::get_if<proto::FlagState>(&m)) {
        for (auto& g : guests) give_total(g, state->flags.front());
      } else if (const auto* reset = std::get_if<proto::FlagReset>(&m)) {
        for (auto& g : guests) g.watcher.receive(proto::FlagReset{1, reset->flags, 1});
      } else if (const auto* set = std::get_if<proto::FlagSet>(&m)) {
        for (const auto& e : set->flags) {
          if (e.kind != FlagKind::count_back) continue;
          for (auto& g : guests) g.watcher.receive(proto::FlagOrigin{1, {e}});
        }
      }
    }
    const auto got = watcher.take_received();
    host_got.insert(host_got.end(), got.begin(), got.end());
  }
  void settle() {
    for (int i = 0; i < 12; ++i) {
      for (auto& g : guests) guest_frame(g);
      for (auto& g : guests) send(g);
      host_frame();
    }
  }
  static bool rose(const std::vector<Received>& got) {
    return std::any_of(got.begin(), got.end(), [](const Received& r) {
      return static_cast<std::int32_t>(r.after.value) > static_cast<std::int32_t>(r.before.value);
    });
  }
  // Every game has `n`, none was ever written below 0, and nobody was told of a find.
  void check(std::int32_t n, bool find = false) {
    CHECK(host.keys == n);
    CHECK(host.lowest == 0);
    if (!find) CHECK_FALSE(rose(host_got));
    for (auto& g : guests) {
      CHECK(g.game.keys == n);
      CHECK(g.game.lowest == 0);
      if (!find) CHECK_FALSE(rose(g.got));
    }
  }
};
}  // namespace

TEST_CASE("one door, both at once: one key for the group, whoever is first, never below 0, no find told") {
  for (const int keys : {1, 2, 3}) {
    for (const bool guest_first : {false, true}) {
      for (const bool host_gives : {false, true}) {
        for (const bool late : {false, true}) {
          CAPTURE(keys);
          CAPTURE(guest_first);
          CAPTURE(host_gives);
          CAPTURE(late);
          Group t(keys, 1);
          auto& b = t.guests[0];
          --b.game.keys;
          if (guest_first) {
            t.guest_frame(b);
            t.send(b);
            t.host_frame();
          }
          --t.host.keys;  // the game's own use does not stop at 0
          t.host_frame();
          CHECK(t.watcher.take_own_count_drops().size() == 1);
          t.guest_frame(b);
          if (late) t.settle();
          if (host_gives) {
            t.watcher.give_back(kKeys);
          } else {
            b.watcher.give_back(kKeys);
          }
          t.settle();
          t.check(keys - 1);
        }
      }
    }
  }
}

TEST_CASE("one door, a guest's use is no use of the host's own: the host has none to give back") {
  Group t(2, 1);
  --t.guests[0].game.keys;
  t.settle();
  CHECK(t.host.keys == 1);
  CHECK(t.watcher.take_own_count_drops().empty());
}

TEST_CASE("one door, a game that counts below 0: our use at 0 is no key, and its give-back brings none") {
  Group t(1, 1);
  auto& b = t.guests[0];
  --b.game.keys;
  t.guest_frame(b);
  t.send(b);
  t.host_frame();
  t.host.keys = -1;
  t.host_frame();
  CHECK(t.host.keys == 0);
  CHECK(t.watcher.take_own_count_drops().size() == 1);
  t.watcher.give_back(kKeys);
  t.settle();
  t.check(0);
}

TEST_CASE("one door, the total comes in before our own use is sent: 0 is shown and one use goes out") {
  Group t(1, 1);
  auto& b = t.guests[0];
  --t.host.keys;
  t.host_frame();
  --b.game.keys;  // the host's total is on its way
  t.guest_frame(b);
  REQUIRE(b.owed.size() == 1);
  CHECK(b.owed[0] == FlagEntry{kKeys, FlagKind::count_delta, bits(-1)});
  CHECK(b.game.keys == 0);
  b.watcher.give_back(kKeys);
  t.settle();
  t.check(0);
}

TEST_CASE("one door, three players at once: one key, with one to three keys") {
  for (const int keys : {1, 2, 3}) {
    CAPTURE(keys);
    Group t(keys, 2);
    --t.host.keys;
    for (auto& g : t.guests) --g.game.keys;
    t.host_frame();
    for (auto& g : t.guests) t.guest_frame(g);
    for (auto& g : t.guests) g.watcher.give_back(kKeys);
    t.settle();
    t.check(keys - 1);
  }
}

TEST_CASE("one door, the host's use at 0 and a guest's in the same frame: both took nothing, no key comes back") {
  Group t(1, 2);
  auto& b = t.guests[0];
  auto& c = t.guests[1];
  --b.game.keys;
  --c.game.keys;
  t.guest_frame(b);
  t.guest_frame(c);
  t.send(b);
  t.host_frame();
  REQUIRE(t.host.keys == 0);
  t.send(c);
  --t.host.keys;  // below 0 as the host's frame takes the guest's use
  t.host_frame();
  CHECK(t.host.keys == 0);
  CHECK(t.watcher.take_own_count_drops().size() == 1);
  b.watcher.give_back(kKeys);
  c.watcher.give_back(kKeys);
  t.settle();
  t.check(0);
}

TEST_CASE("one door, two guests, the higher number's use is in first and it gives back: one key") {
  Group t(1, 2);
  auto& b = t.guests[0];
  auto& c = t.guests[1];
  --b.game.keys;
  --c.game.keys;
  t.guest_frame(c);
  t.send(c);
  t.host_frame();
  t.guest_frame(b);
  t.send(b);
  t.host_frame();
  c.watcher.give_back(kKeys);
  t.settle();
  t.check(0);
}

TEST_CASE("two doors at once: each costs a key while there is one, and a key found later is kept") {
  for (const int keys : {1, 2}) {
    CAPTURE(keys);
    Group t(keys, 1);
    auto& b = t.guests[0];
    --t.host.keys;
    --b.game.keys;
    t.host_frame();
    t.settle();
    t.check(0);
    ++b.game.keys;  // found: no debt takes it
    t.settle();
    t.check(1, true);
    CHECK(Group::rose(t.host_got));
  }
}

TEST_CASE("one door, both at once, and a real key found in the same moment: it counts and is told") {
  Group t(1, 1);
  auto& b = t.guests[0];
  --t.host.keys;
  --b.game.keys;
  t.host_frame();
  t.guest_frame(b);
  b.watcher.give_back(kKeys);
  t.guest_frame(b);
  ++b.game.keys;
  t.settle();
  t.check(1, true);
  CHECK(Group::rose(t.host_got));
}

TEST_CASE("a shortfall no give-back was for is over after a while") {
  Group t(1, 1);
  auto& b = t.guests[0];
  --t.host.keys;  // two doors, one key
  --b.game.keys;
  t.host_frame();
  t.settle();
  for (int i = 0; i < 1000; ++i) t.watcher.frame(t.host);
  t.host.keys += 2;
  t.settle();
  --t.host.keys;  // one door now
  --b.game.keys;
  t.host_frame();
  t.guest_frame(b);
  b.watcher.give_back(kKeys);
  t.settle();
  t.check(1, true);
}

TEST_CASE("a shortfall ends with the host's own save load: a give-back after it is added") {
  Group t(1, 1);
  auto& b = t.guests[0];
  t.watcher.set_native_loads(true);
  --t.host.keys;  // two doors, one key
  --b.game.keys;
  t.host_frame();
  t.settle();
  t.check(0);
  t.watcher.note_save_load_start();
  for (int i = 0; i < 3; ++i) t.host_frame();
  t.host.keys = 2;
  t.watcher.note_save_loaded(false, false);
  for (int i = 0; i < FlagWatcher::kSettleFrames + 10; ++i) {
    t.host_frame();
    t.guest_frame(b);
  }
  REQUIRE(t.watcher.stats().host_resets == 1);
  t.settle();
  REQUIRE(b.game.keys == 2);
  --t.host.keys;  // one door
  --b.game.keys;
  t.host_frame();
  t.guest_frame(b);
  b.watcher.give_back(kKeys);
  t.settle();
  t.check(1, true);
}

TEST_CASE("a give-back our client hands our game as host: added once, no find, not sent again or acked") {
  Group t(1, 1);
  t.watcher.receive(proto::FlagDelta{proto::kPlayerSelf, 9, 4, 0, FlagEntry{kKeys, FlagKind::count_back, 1}});
  std::vector<proto::Message> out;
  for (int i = 0; i < 4; ++i) {
    for (auto& m : Group::decoded(t.watcher.frame(t.host))) out.push_back(std::move(m));
  }
  CHECK(t.host.keys == 2);
  CHECK(t.watcher.take_received().empty());
  REQUIRE(out.size() == 1);
  REQUIRE(std::holds_alternative<proto::FlagState>(out[0]));
  CHECK(std::get<proto::FlagState>(out[0]).flags == std::vector{total(2)});
}
