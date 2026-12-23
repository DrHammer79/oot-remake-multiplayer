// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// design-ruto-meeting-under-way-0153 (docs/scenes.md "One game at a time"): a story scene that waits for a named NPC's
// own AI can only be played by the game that started it, so nobody joins it (coop_shared_scenes.h, *npc*). While one
// player's game plays it, the others' games must not start it a second time, and must get it if that player drops out.
// - The starter's game says the start (DUNGEON_EVENT, the scene's name) and says it again every kRepeatUs while its
//   event runs; its end goes as STORY_END.
// - Every other game holds that name for kSilentUs after the last word. While a hold lives, its own request of that name
//   is answered "not taken" at the event request wrap (hookshot wrap 3, Gate). Silence ends a hold: no game has to
//   notice that the starter left, crashed or changed scene.
// - The way back: the asker may ask only once, as its trigger rises. A held ask is remembered with our Link's place;
//   once no hold lives and the scene is still open, our game asks it again through the asker's own performer
//   (Requester::WantByAsker), only while our Link still stands there.
// No session (Solo, co-op idle): nothing is ever heard, so no hold exists and every request passes.
// Pure rules, no game access: tested in tests/lichii/scene_hold_test.cpp.

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace CoopSceneHold {

inline constexpr std::uint64_t kRepeatUs = 2'000'000;    // the starter says it again this often
inline constexpr std::uint64_t kSilentUs = 6'000'000;    // a hold lives this long after the last word
inline constexpr std::uint64_t kEndedUs = 3'000'000;     // ... and this long after STORY_END (the shared flag lands first)
inline constexpr std::uint64_t kHoldMaxUs = 300'000'000; // never longer in a row (a game that hangs but still sends)
inline constexpr std::uint64_t kOverUs = 1'000'000;      // our event counts as over after this long without one
inline constexpr std::uint64_t kQuietUs = 1'000'000;     // the way back: our game has not asked by itself for this long
inline constexpr std::uint64_t kAskAgainUs = 2'000'000;  // ... and again this long after an ask the game did not take
inline constexpr int kAsksMax = 5;
inline constexpr std::uint64_t kAskAgeUs = 3'000'000;    // our ask waits at most this long behind another event
inline constexpr float kPlaceM = 2.0f;                   // our Link still stands where our game asked

using Vec3 = std::array<float, 3>;

struct Row {
    std::string_view name;   // the event setting its EventRequestActor asks
    std::string_view scene;
    Vec3 asker;              // that actor's place (Banc)
    std::uint32_t done;      // the saved flag that ends the scene's areas (NOT always its own played flag)
    // Its areas go by the live quest step instead, which our game gets up to a second after `done` and only outside
    // events (CoopQuest::Challenges): once another player's game played it here, ours stays refused past `done` too.
    bool by_step = false;
};
std::span<const Row> Rows();
// The row of a request's name (the bare setting or its path), or null.
const Row* RowOf(std::string_view request);

// Our game this frame.
struct Frame {
    std::string scene = {};                 // empty: not known now
    std::optional<Vec3> link = std::nullopt;
    std::optional<bool> event_running = std::nullopt;
    bool can_start = false;                 // no event, menu, talk or load
    std::vector<std::string> taken = {};    // the event requests the game took since the last frame, oldest first
    std::uint64_t now_us = 0;
};

struct Step {
    const Row* say = nullptr;   // send DUNGEON_EVENT of this row now
    bool first = false;         // ... its first (the log)
    const Row* over = nullptr;  // send STORY_END of this row now
    const Row* ask = nullptr;   // ask it through its asker now
};

class Book {
public:
    // The network thread: another player's game plays a row's scene. False: no row of that name and scene.
    bool Heard(std::uint8_t player, std::string_view name, std::string_view scene, std::uint64_t now_us);
    // Another player's STORY_END (`name`: the flag_hash of the name its start was sent by).
    void Ended(std::uint8_t player, std::uint32_t name, std::uint64_t now_us);
    // The wrap (any game thread): our game asks for `request`. True: answer "not taken".
    bool Gate(std::string_view request, std::uint64_t now_us);
    // The hook's frame. `flag`: a saved Bool of our game, if read.
    Step Tick(const Frame& frame, const std::function<std::optional<bool>(std::uint32_t)>& flag);
    // A save loads: the held asks were at our Link's old place, and its story may be before the scene.
    void Loaded();
    // The session begins or ends.
    void Forget();
    // Log lines since the last take.
    std::vector<std::string> TakeLines();

private:
    struct Hold {
        std::uint64_t since = 0;
        std::uint64_t heard = 0;
        std::uint64_t until = 0;
        bool ended = false;  // its STORY_END came
        bool said_over = false;
    };
    struct Refused {
        std::optional<Vec3> place = std::nullopt;
        std::uint64_t own_at = 0;    // our game's own last ask
        std::uint64_t asked_at = 0;  // our way back's last ask (0: none)
        int asks = 0;
        bool said_again = false;
    };
    struct Ours {
        std::size_t row = 0;
        std::uint64_t ran_at = 0;
        std::uint64_t say_at = 0;
        bool first = true;
    };
    bool Lives(std::size_t row, std::uint64_t now_us) const;  // lock held
    void OwnAsk(Refused& r, std::size_t row, std::uint64_t now_us);
    void Say(std::string line);

    mutable std::mutex mutex_;
    std::map<std::pair<std::uint8_t, std::size_t>, Hold> holds_;  // (player, row)
    std::map<std::size_t, Refused> refused_;                      // by row
    std::map<std::size_t, bool> done_;                            // by row, as last read
    std::map<std::size_t, bool> played_here_;  // by_step rows heard since our Link came to this scene; true: refusal said
    std::optional<Ours> ours_;
    std::string scene_;
    std::optional<Vec3> link_;
    bool fresh_ = true;  // no frame of this session yet
    std::vector<std::string> lines_;
};
Book& TheBook();

}  // namespace CoopSceneHold
