// SPDX-License-Identifier: GPL-3.0-or-later
//
// Rows 1949, A256: after our own save load, a quest step the save should not hold (a boss fight's, or one on the way to a
// boss at which the game refuses to save, both shared into it by an older build) is put right: CoopBossBeaten::
// SavedFightStep in GameData, and the game's ChallengeMgr asked for the same step (CoopQuest::StepWant::mend).
// One for the game (coop_hook.cpp), with or without a session: a load made alone is used up alone, so a later Host or
// Join never takes the step of a player who really stands in the boss room for the save's.
#pragma once

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/protocol/codec.hpp"
#include "coop_boss_beaten.h"
#include "coop_quest.h"
#include "coop_quests.h"

namespace CoopBossBeaten {

class SavedFights {
public:
    // The lists (one a second, outside events) that still ask the manager after a load.
    static constexpr int kTries = 30;

    // Our game loaded a save (not Game Over's Try Again).
    void Loaded() {
        tries_ = kTries;
        read_ = false;
        wants_.clear();
    }
    // A list falls in an event. After the save's steps were read it may be a boss's intro: the asks end, so a fight
    // started since is not asked out of.
    void Event() {
        if (!read_) return;
        tries_ = 0;
        wants_.clear();
    }
    // A list outside events, our Link in play. The save's steps are read once, at the first list that reads a quest: one
    // GameData holds later is our Link's own, never mended. Returns what to ask the manager for.
    std::vector<CoopQuest::StepWant> List(const GameIo& io) {
        if (tries_ <= 0) return {};
        if (!read_) {
            const auto read = [&](std::uint32_t h) { return Read(io, h); };
            for (const auto& quest : CoopQuests::Quests()) {
                const auto was = io.read_enum(quest.hash);
                if (!was) continue;
                read_ = true;
                const auto put = SavedFightStep(quest.hash, [&](std::uint32_t h) {
                    return h == quest.hash ? was : read(h);
                });
                if (!put || !io.write_enum(quest.hash, *put)) continue;
                std::string note = std::string("quest ") + quest.name + " " + Hex(*was) + " -> " + Hex(*put) +
                                   ": this save held a step of a boss fight or of the way to it (shared by an older "
                                   "build): the game warped Link into the boss room at every load (row 1949) or refused "
                                   "every save (A256)";
                for (const std::uint32_t flag : TrapFlagsToClear(quest.hash, *put, read)) {
                    note += io.write_bool(flag, false) ? "; her door trap's flag " + Hex(flag) + " -> 0"
                                                       : "; could not write her door trap's flag " + Hex(flag);
                }
                notes_.push_back(std::move(note));
                CoopQuest::StepWant w{coop::protocol::flag_hash(quest.name), *put, {}, quest.name, true};
                for (const char* step : quest.steps) w.steps.push_back(coop::protocol::flag_hash(step));
                wants_.push_back(std::move(w));
            }
            if (!read_) return {};  // no quest read yet (the load still going): the next list
        }
        --tries_;
        auto out = wants_;
        if (tries_ == 0) wants_.clear();
        return out;
    }
    std::vector<std::string> TakeNotes() { return std::exchange(notes_, {}); }

private:
    static std::string Hex(std::uint32_t v) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%#x", v);
        return buf;
    }
    int tries_ = 0;
    bool read_ = false;
    std::vector<CoopQuest::StepWant> wants_;
    std::vector<std::string> notes_;
};

} // namespace CoopBossBeaten
