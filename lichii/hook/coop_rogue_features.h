// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the run's features (design-trial-six-merge-0153 section 4): ONE list of what each feature does with
// the run (its wire value, a wave's start, the run's end, a host change), driven from ONE call of the module
// (coop_rogue_module.cpp FeaturesFrame). A new feature adds its line to hookshot/src/coop_rogue_feature_list.cpp and
// edits neither the module, nor coop_rogue_run, nor the director. The driver is pure (tests/lichii/rogue_features_test.cpp).
//
// Every call is made on the emulator thread with the module's lock held: a feature reads the run from the Now it is
// given and never calls a CoopRogueModule function that takes that lock (AddXp, MenuState ...; RunNow is fine).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop_rogue_run.h"
#include "coop_rogue_wire.h"

namespace CoopRogueFeatures {

using Bytes = CoopRogueWire::Bytes;

// The run as this frame has it.
struct Now {
    CoopRogue::RunInfo run{};
    bool owner = false;      // the run is ours: solo, the host, or the host's run taken over
    bool in_arena = false;   // our Link is in the arena, in the run
    bool session = false;    // others may be here (false: nothing is sent or read)
    bool props = true;       // every game in the run knows the props (coop_rogue_run.h KnowsProps)
    std::uint8_t from = 0;   // a guest: the player whose trial_run we follow
    std::vector<std::uint8_t> versions{};   // the trial_me versions of the other players in the run or on their way in
};

// One feature's line. Every call may be left out.
struct Feature {
    std::string_view name{};   // for the log
    // Its value of mod "coop.trial" (coop_rogue_wire.h); "": none.
    std::string_view key{};
    bool each = false;         // false: the run owner's value (the head: version, tag); true: each player's own ("ask")
    bool prop = false;         // it stands in the arena: no value while a game in the run does not know it (Now::props)
    std::uint32_t gap_ms = 0;  // the least time between two values of one state of the run (0: on every change)
    std::size_t least = 1;     // the bytes of the body a reader needs
    // The writer, each frame of the run: the body after the head (at most kMostBody bytes); empty: cleared. The driver
    // sends it when it differs from the last.
    Bytes (*pack)(const Now&) = nullptr;
    // A reader, on each change: the body after the head, longer than we know when a newer game wrote it; empty: cleared.
    // An owner's value: guests only (the owner has its own state), 'player' the owner. An 'each' value: every other
    // player's, in every game.
    void (*on_value)(const Now&, std::uint8_t player, std::span<const std::uint8_t> body) = nullptr;
    // Every game, solo too: each frame of the run, before the values are read, a wave's start and the values' packing.
    void (*on_step)(const Now&) = nullptr;
    // Every game, solo too: once a wave, before the owner's value is packed. A joiner: at the wave it comes in.
    void (*on_wave_start)(const Now&) = nullptr;
    // Every game: the run is over for us (home, dropped, or the next one after Again); 'Now' is its last frame.
    void (*on_run_end)(const Now&) = nullptr;
    // We host the run from here: what on_value gave us is ours to go on with (packed in this same step).
    void (*on_take_over)(const Now&) = nullptr;
};

// The features of this build, in their order (hookshot/src/coop_rogue_feature_list.cpp).
std::span<const Feature> List();

// A host change: a value of an owner that is gone is kept this long for the new owner's (its first goes out in the
// step it takes over, at one a kSendGapMs with trial_run's), so nothing blinks. An owner's own clear counts at once.
inline constexpr std::uint64_t kKeepMs = 3000;

// The MOD_DATA store as the driver uses it (mod "coop.trial" throughout).
struct Io {
    std::function<std::string(std::string_view key, std::span<const std::uint8_t> value)> set;   // "": kept
    std::function<std::optional<Bytes>(std::uint8_t player, std::string_view key)> get;
    std::function<bool(std::uint8_t player, std::string_view key)> cleared;   // CoopModData::Cleared
    std::function<std::vector<std::uint8_t>()> others;                        // the other players' numbers
    std::function<void(const std::string&)> log;
};

class Driver {
public:
    explicit Driver(std::span<const Feature> list) : list_(list), slots_(list.size()) {}
    // Each frame the module runs, also with no run (what is left of the last one is ended and cleared). 'wall' ms.
    void Step(const Now& now, std::uint64_t wall, const Io& io);

private:
    struct Slot {
        Bytes sent{};               // our value in the store
        std::uint64_t sent_at = 0;
        CoopRogue::RunState sent_state = CoopRogue::RunState::idle;
        bool said = false;          // a refused value said
        Bytes heard{};              // the owner's value as last given to on_value
        std::uint8_t heard_from = 0;
        std::optional<std::uint64_t> gone_at{};   // its owner's value is missing since
        std::map<std::uint8_t, Bytes> each{};     // an 'each' key: the other players' values
    };
    void End();
    void Put(std::size_t i, Bytes value, const Now& now, std::uint64_t wall, const Io& io);
    void Hear(std::size_t i, const Now& now, std::uint64_t wall, const Io& io);
    void HearEach(std::size_t i, const Now& now, const Io& io);

    std::span<const Feature> list_;
    std::vector<Slot> slots_;
    std::uint32_t run_id_ = 0;   // the run our features are in (0: none)
    std::uint16_t wave_ = 0;
    bool ours_ = false;          // we write the owner's values
    Now last_{};
};

// Hero kits: the kit of our next / current run, sent as trial_me's byte 8 (0: the Starter kit). Any thread.
void SetMyKit(std::uint8_t kit);
std::uint8_t MyKit();

}  // namespace CoopRogueFeatures
