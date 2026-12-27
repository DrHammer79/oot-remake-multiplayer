// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer's desk: Squadala.exe's Randomizer page makes a seed while NO game runs, with the module's own code
// (docs/randomizer.md "In the launcher"). The launcher starts a second, windowless Squadala.exe that loads
// hookshot_coop.dll and calls hos_coop_rando_desk(request file). There is no second copy of the build rules: the desk makes
// the same CoopMods::Loader and CoopRando::Rando as coop_mods_runtime.cpp Start on Squadala's profile, so the seed has the
// same folder, files, settings store and size tables as one made in the game.
//
// The request file, "key = value" lines (UTF-8):
//   action = show (read only: nothing is written) | make | on | off   (on: the seed made before, switched on again)
//   home   = Squadala's folder (profile\ and tools\ootrr\ in it)      kit = the kit's folder (hookshot\OOTRR.txt)
//   answer = the file the desk writes (whole, a new one moved over it)   stop = a file: once it is there the desk stops
//   parent = the launcher's process id: gone = stop                      seed, preset, settings = as the Mods tab's rows
// The answer file, the same lines: state (what the desk does: working | done | failed | stopped | read), CoopRando::State as
// kind (KindWord), now_seed, now_preset, step (0 to 3), seconds and reason, then text, on, seed, preset, settings (the saved rows), folder, built, playing, made_seed, made_settings, spoiler, release, ootrr, game,
// blocked (why no seed can be made now; empty: it can) and one "choice = <preset><TAB><name>" per offered preset.
//
// New settings count only once their seed is made: a stop, a failure or a closed launcher puts the settings store and the
// randomizer's small files back as they were, so the seed played before plays on.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_rando.h"
#include "coop_start_merge.h"

namespace CoopRandoDesk {

struct Request {
    std::string action = {};
    std::filesystem::path home = {};
    std::filesystem::path kit = {};
    std::filesystem::path answer = {};
    std::filesystem::path stop = {};
    unsigned long parent = 0;
    std::string seed = {};
    std::string preset = {};
    std::string settings = {};
};
Request ParseRequest(std::string_view text);

struct Answer {
    std::string state = "working";
    CoopRando::State now = {};   // the page's status (CoopRando::StateFrom, as in the game)
    std::string text = {};
    bool on = false;
    std::string seed = {}, preset = {}, settings = {};
    std::string folder = {};
    bool built = false;     // the saved rows' seed is made
    bool playing = false;   // ... and on for the next start
    std::string made_seed = {}, made_settings = {}, spoiler = {}, release = {}, blocked = {};
    std::string ootrr = {}, game = {};   // where the kit's OOTRR and the game's files are
    std::vector<std::pair<std::string, std::string>> choices = {};
};
std::string AnswerText(const Answer& a);

struct Hooks {
    CoopRando::Rando::Hooks rando = {};   // run, probe_run, entropy; the places are the desk's
    std::function<bool(unsigned long)> runs = {};                            // whether a process runs (the parent)
    std::function<std::unique_ptr<CoopStartMerge::Io>()> io = {};            // empty: CoopStartMerge::RealIo
    std::atomic<bool>* stop = nullptr;   // what `run` watches: set when the player stops it
};

// A release the kit brings (hookshot/OOTRR.txt) that is not the one in place yet: the kit's next start puts it in and
// makes every seed again, so a seed made now would be another world. Empty: none, or its setup failed (then the one in
// place is what this PC plays with).
std::string NewerRelease(const std::filesystem::path& kit, const std::filesystem::path& home, const std::string& have);

// The saved rows, the presets offered and how their seed stands. Reads only.
Answer Read(const Request& r);
// Does the request; the last answer is also in r.answer. 0: done or read.
int Run(const Request& r, const Hooks& hooks);

}  // namespace CoopRandoDesk
