// SPDX-License-Identifier: GPL-3.0-or-later
// fix-own-save-host-flags-0153: a guest that joined with a file loaded plays its own file until the title
// (lichii/hook/coop_own_file.h): nothing of the group is written into it, nothing of it goes to the group.
#include <doctest/doctest.h>

#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "coop/host/flag_watcher.hpp"
#include "coop/protocol/codec.hpp"
#include "coop_own_file.h"

using namespace coop::host;
namespace proto = coop::protocol;
using CoopOwnFile::Hold;

namespace {

constexpr FlagKey kChest{0x1000u, 0};
constexpr FlagKey kDoor{0x2000u, 0};
constexpr FlagKey kBoss{0x3000u, 0};

proto::FlagEntry entry(FlagKey key, std::uint32_t value) { return {key, proto::FlagKind::boolean, value}; }

class Game : public FlagStore {
 public:
  std::map<FlagKey, std::uint32_t> values{{kChest, 0}, {kDoor, 0}, {kBoss, 0}};
  int writes = 0;
  std::optional<proto::FlagEntry> read(FlagKey key) override {
    const auto it = values.find(key);
    if (it == values.end()) return std::nullopt;
    return entry(key, it->second);
  }
  bool write(const proto::FlagEntry& e) override {
    ++writes;
    values[key_of(e)] = e.value;
    return true;
  }
};

// The hook's frame, as far as this goes: the hold's answer, then the watcher's frame.
struct Guest {
  Game game;
  Hold hold;
  FlagWatcher w{SharedFlags({kChest, kDoor, kBoss}), FlagRole::player};
  Hold::In in{};
  int flags_sent = 0;   // FLAG_SET entries

  bool Frame() {
    const bool own = hold.Frame(in);
    w.set_run(in.run || own);
    w.set_title(in.on_title);
    if (!in.connected) return own;
    w.set_loading(in.on_title);
    w.set_scene(!in.on_title);
    for (const auto& o : w.frame(game)) {
      proto::Message m;
      REQUIRE(proto::decode(o.bytes, m) == proto::Error::none);
      if (const auto* set = std::get_if<proto::FlagSet>(&m)) flags_sent += static_cast<int>(set->flags.size());
    }
    return own;
  }
  void Frames(int n) {
    for (int i = 0; i < n; ++i) Frame();
  }
  // The welcome is in, the host's table with it: the door open and the boss beaten.
  void Welcome() {
    in.connected = true;
    w.receive(proto::FlagLoad{0xabcdu, 2});
    w.receive(proto::FlagSnapshot{0, 1, {entry(kDoor, 1), entry(kBoss, 1)}});
  }
  // The title, then a file with these values loads.
  void TitleThenFile(std::uint32_t chest, std::uint32_t door, std::uint32_t boss) {
    in.on_title = true;
    Frames(5);
    game.values = {{kChest, 0}, {kDoor, 0}, {kBoss, 0}};   // (the title's defaults)
    Frames(FlagWatcher::kTitleFrames + 2);
    game.values = {{kChest, chest}, {kDoor, door}, {kBoss, boss}};
    in.on_title = false;
    Frames(FlagWatcher::kSettleFrames + 5);
  }
};

}  // namespace

TEST_CASE("own file: a new join with a file loaded writes nothing of the host's into it, sends nothing of it") {
  Guest g;
  g.game.values = {{kChest, 1}, {kDoor, 0}, {kBoss, 0}};   // the player's own file: a chest of theirs
  g.hold.NewJoin();
  g.Frames(3);   // connecting
  g.Welcome();
  CHECK(g.Frame());
  g.Frames(600);   // the walk to the title, 10 s: an autosave in it is the player's own progress only
  CHECK(g.game.writes == 0);
  CHECK(g.game.values == std::map<FlagKey, std::uint32_t>{{kChest, 1}, {kDoor, 0}, {kBoss, 0}});
  g.game.values[kChest] = 0;   // our own play in it, both ways
  g.Frame();
  g.game.values[kChest] = 1;
  g.w.receive(proto::FlagState{1, {entry(kDoor, 1)}});   // and the group's
  g.Frames(10);
  CHECK(g.flags_sent == 0);
  CHECK(g.game.writes == 0);

  // The title, the host's save (the boss was beaten after it was made): shared from here on, the group's whole table.
  g.TitleThenFile(0, 1, 0);
  CHECK_FALSE(g.hold.Waiting());
  CHECK(g.game.values == std::map<FlagKey, std::uint32_t>{{kChest, 0}, {kDoor, 1}, {kBoss, 1}});
  CHECK(g.flags_sent == 0);   // the own file's chest never went out
  g.game.values[kChest] = 1;   // play in the host's save
  g.Frame();
  CHECK(g.flags_sent == 1);
}

TEST_CASE("own file: the game's own load nodes: the own file's values never land in the host's save") {
  Guest g;
  g.game.values = {{kChest, 1}, {kDoor, 1}, {kBoss, 0}};   // the own file is ahead in the chest and the door
  g.w.set_native_loads(true);
  g.hold.NewJoin();
  g.Welcome();
  g.Frames(100);
  g.in.on_title = true;   // the own file's flags still in the game at the title's first frames
  g.Frames(20);
  g.w.receive(proto::FlagState{1, {entry(kDoor, 1)}});   // live at the title: newer than the join's table
  g.Frames(20);
  g.in.on_title = false;
  g.Frames(3);   // the title gone, the load not started yet, the flags cleared
  g.game.values = {{kChest, 0}, {kDoor, 0}, {kBoss, 0}};
  g.w.note_save_load_start();
  g.Frames(30);
  g.w.note_save_loaded();
  g.Frames(FlagWatcher::kSettleFrames + 5);
  CHECK(g.game.values == std::map<FlagKey, std::uint32_t>{{kChest, 0}, {kDoor, 1}, {kBoss, 1}});
  CHECK(g.flags_sent == 0);
  g.game.values[kChest] = 1;
  g.Frame();
  CHECK(g.flags_sent == 1);
}

TEST_CASE("own file: a link lost on the way and joined again by itself still plays the player's own file") {
  Guest g;
  g.game.values = {{kChest, 1}, {kDoor, 0}, {kBoss, 0}};
  g.hold.NewJoin();
  g.Welcome();
  g.Frames(10);
  g.in.connected = false;
  g.Frames(10);
  g.w.reset();   // (the rejoin keeps the game: no NewJoin)
  g.Welcome();
  g.Frames(100);
  CHECK(g.game.writes == 0);
  CHECK(g.flags_sent == 0);
  g.TitleThenFile(0, 1, 0);
  CHECK(g.game.values[kBoss] == 1);
}

TEST_CASE("own file: a join that keeps the game being played, or one on the title, shares as before") {
  Guest keeps;   // auto-rejoin after a drop: no NewJoin
  keeps.Welcome();
  CHECK_FALSE(keeps.Frame());
  CHECK(keeps.game.values[kDoor] == 1);

  Guest title;
  title.hold.NewJoin();
  title.in.on_title = true;
  title.Frames(3);
  CHECK(title.hold.Waiting());   // (not in yet: a file may be picked before the welcome)
  title.Welcome();
  CHECK_FALSE(title.Frame());
  CHECK_FALSE(title.hold.Waiting());
}

TEST_CASE("own file: the hold's ends") {
  const Hold::In play{.connected = true};
  Hold h;
  CHECK_FALSE(h.Frame(play));   // no join of ours: solo, a host

  h.NewJoin();   // a file picked on the title before the welcome
  CHECK_FALSE(h.Frame({.on_title = true}));
  CHECK(h.Frame({}));
  CHECK(h.Frame(play));
  CHECK_FALSE(h.Frame({.on_title = true}));   // the title ends it, connected or not
  CHECK_FALSE(h.Frame(play));

  h.NewJoin();   // race mode, told after the welcome: own saves on purpose, nothing is shared
  CHECK(h.Frame(play));
  CHECK_FALSE(h.Frame({.connected = true, .race = true}));
  CHECK_FALSE(h.Waiting());

  h.NewJoin();   // the player hosts instead
  h.Hosting();
  CHECK_FALSE(h.Frame(play));

  h.NewJoin();   // a Trial of Courage run on the way: its own rules, and its trip to the title is not this one's
  CHECK(h.Frame(play));
  CHECK_FALSE(h.Frame({.connected = true, .run = true}));
  CHECK_FALSE(h.Frame({.connected = true, .on_title = true, .run = true}));
  CHECK(h.Frame(play));
}
