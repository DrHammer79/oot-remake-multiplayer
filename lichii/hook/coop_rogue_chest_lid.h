// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the spoils chests (coop_rogue_chest.h): the lid of the run's chest in this game, read and played on
// the game's own thread (a CoopSvc caller).
//  - Read: a made chest has no placement, so no flag says it was opened. It plays its closed idle ("Close") until its
//    own opening begins: the first frame it left that by itself, a Link of this game opened it.
//  - Played: another player opened his copy. Ours plays the chest's own opening command, then its open idle, by the
//    game's play call (as the objects sync does for a story chest another player opened). A play alone leaves the chest
//    closed for its own AI, which offered "Open" again and paid a second time (run-trial-props-0152 finding 2), so its
//    blackboard Bool IsOpened is set too, by the game's own setter.
// The chest's actor is checked by its name each frame before anything is read or called. No emulator code
// (tests/lichii/rogue_chest_test.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop_puppet.h"
#include "coop_rogue_chest.h"

namespace CoopRogueChest {

inline constexpr std::uint64_t kLidMs = 1500;     // the opening, then the open idle over it (Sync::kChestLidUs)
inline constexpr std::string_view kOpenedKey = "IsOpened";   // the chest's blackboard Bool (docs/items.md, "Chests")
inline constexpr unsigned kMarkTries = 3;
inline constexpr std::uint64_t kLidTryMs = 1000;  // an opening that did not take is played once more

class LidPlayer {
public:
    struct Facts {
        std::function<bool(std::uint64_t actor, const std::string& name)> is{};         // on the actor list, of this name
        std::function<std::optional<std::string>(std::uint64_t actor)> pose{};          // its slot 0's command
    };
    // The run's chest here now (address 0: none); another number: another chest. 'opening': its opening command.
    void Watch(std::uint64_t address, std::uint16_t number, std::string actor, std::string opening);
    void Show();       // another player opened it
    Lid Now() const;
    std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t now_ms, std::uint64_t main, const Facts& facts);
    std::vector<std::string> TakeNotes();

private:
    enum class Play : std::uint8_t { none, asked, lid, done };
    std::optional<CoopPuppet::Call> PlayAs(CoopPuppet::Guest& guest, const std::string& command, std::uint64_t main);

    std::optional<CoopPuppet::Call> Lift(CoopPuppet::Guest& guest, std::uint64_t now_ms, std::uint64_t main,
                                         const std::string& pose);
    std::optional<CoopPuppet::Call> Mark(CoopPuppet::Guest& guest, std::uint64_t main);

    mutable std::mutex mutex_;
    std::uint64_t address_ = 0;
    std::uint16_t number_ = 0;
    std::string actor_{};
    std::string opening_{};
    bool seen_closed_ = false;
    bool left_ = false;
    Play play_ = Play::none;
    unsigned plays_ = 0;
    std::uint64_t played_ms_ = 0;
    bool marked_ = false;       // IsOpened is set, or given up
    unsigned marks_ = 0;
    std::uint64_t block_ = 0;
    bool asked_malloc_ = false;
    std::vector<std::string> notes_{};
};

}  // namespace CoopRogueChest
