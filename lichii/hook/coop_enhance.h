// SPDX-License-Identifier: GPL-3.0-or-later
//
// The fights' multiplayer changes (docs/protocol.md, "Multiplayer fights"): one option of the session, set by the
// host, and the values each fight keeps from its start to its end. Sync, bug fixes and Difficulty never ask this.
//
// Pure: the fights' table and the /enhance command. Tests: tests/lichii/enhance_test.cpp. The game side, with the one
// function a fight asks (ForFight): coop_enhance_game.h.
#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopEnhance {

using Kind = coop::protocol::EnhanceKind;

// A fight: a boss room (its index), or an enemy (its shared object id; a pack's: its root's).
struct Key {
    Kind kind = Kind::boss_room;
    std::uint64_t id = 0;
    auto operator<=>(const Key&) const = default;
};

// What a fight plays with. The default is the original fight.
struct Fight {
    bool on = false;
    unsigned players = 1;   // taking part at its start, the downed too
    bool operator==(const Fight&) const = default;
};

// /enhance in the chat: nothing for other text; alone it shows the value, on / off (1/0, yes/no, any case) ask.
enum class Command : std::uint8_t { show, on, off, bad };
std::optional<Command> Parse(std::string_view text);

// This game's fights. Each is asked for once; its answer stays until End or Clear, whatever changes meanwhile. One thing
// may still change it: an open fight counted for one player becomes a group's when the next one is in it before the
// first damage (Hurt). On never goes back to off, a lost connection included.
class Fights {
public:
    // The fight's values: the original fight until the server has answered.
    // `open`: whoever asks tells the first damage with Hurt; else it is fixed at once.
    Fight Ask(const Key& key, unsigned players, bool open = false);
    void Hurt(const Key& key);   // it lost its first life (as often as wanted; a fight not asked for: nothing)
    void Answer(const coop::protocol::EnhanceFight& m);   // (one we no longer wait for, or a later one but the turn to on: ignored)
    void End(const Key& key);
    void Clear(bool tell);   // our Link left the scene (the server is told), or a new session
    // Our Link's scene, each frame; none while a game loads. Another scene ends the fights at once. None ends them
    // after kNoSceneFrames in a row, once: that is a load (Try Again into the same scene asks anew).
    static constexpr int kNoSceneFrames = 30;
    void Scene(const std::optional<std::string>& scene);
    // The same session again after a lost connection: the server may have forgotten us or everything, so each fight is
    // asked for again, with the values it had.
    void Reconnected();
    std::vector<coop::protocol::EnhanceFight> TakeOut();   // to send
    std::size_t size() const { return fights_.size(); }

private:
    struct Entry {
        bool answered = false;
        bool hurt = false;
        std::uint8_t asked = 1;   // the players it was asked with
        Fight fight;
    };
    std::map<Key, Entry> fights_;
    std::vector<coop::protocol::EnhanceFight> out_;
    std::string scene_;
    int none_ = 0;   // frames in a row without a scene
};

}  // namespace CoopEnhance
