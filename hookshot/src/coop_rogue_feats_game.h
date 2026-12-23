// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the feats' side in the module (lichii/hook/coop_rogue_feats.h; design-trial-feats-0153 phase 1):
// the run's numbers fed to the engine 4 times a second, the feat lines of the records file, a banner per feat done, and
// what is done told to CoopRogueFeats::SetDone (what the feats give asks there).
// The run module calls all of it under its own lock, from its frame and from the menu's look at the page (DoneIn: any
// thread).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "coop_rogue_module.h"

namespace CoopRogueFeatsGame {

// The records file's path now ("" none known yet).
using PathOf = std::function<std::filesystem::path()>;

// The text of a file of ours: "" when there is none yet; nothing when it is there and cannot be read (nobody writes
// over it then).
std::optional<std::string> ReadWhole(const std::filesystem::path& file);

// Each frame of the run module with a run on, and once more when it is idle again ('run' nothing).
void Step(const std::optional<CoopRogueModule::RunView>& run, std::uint64_t now_ms, const PathOf& path);

// The page's rows: every feat in the table's order. Reads the file at the first look with a path.
struct Shown {
    std::uint8_t id = 0;
    std::uint32_t have = 0;   // of the row's number
    bool done = false;
    bool operator==(const Shown&) const = default;
};
std::vector<Shown> Rows(std::uint64_t now_ms, const PathOf& path);

// The feats done in run 'run_id', in their order, for the result card (the last run that did one). Any thread.
std::vector<std::uint8_t> DoneIn(std::uint32_t run_id);

// Tests: as at the game's start.
void Reset();

}  // namespace CoopRogueFeatsGame
