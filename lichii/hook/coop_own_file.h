// SPDX-License-Identifier: GPL-3.0-or-later
//
// fix-own-save-host-flags-0153: a new join made with a file loaded closes that file (CoopAutoRejoin::AfterJoined
// to_title): the host's save loads from the title, and until then the game plays the player's own file, from the
// player's own save folder (coop_save.cpp PendingFrame). In that time the file is not the session's: a save the game
// makes (its autosave, the save prompt, Game Over's) goes into the player's own slot, so nothing of the host's may be
// written into it, and nothing of it is the group's progress.
//
// Set by the join (CoopPause::Join, not one that keeps the game being played), asked each session frame by the hook:
//  - the flag watcher keeps what the group states aside and sends nothing (FlagWatcher::set_run, as in a Trial run);
//    the first load from the title gets it;
//  - the client neither sends nor takes the live world (coop::protocol::own_file_private);
//  - the hook's world parts run as with no session (as in race mode).
// Over at the title, in race mode (own saves on purpose, nothing is shared) and when this game hosts. A link lost on
// the way does not end it: that file is still played, so the rejoin is a new join and goes to the title
// (CoopAutoRejoin::KeepsGame). No join, no session: always off.
#pragma once

#include <atomic>
#include <cstdint>

namespace CoopOwnFile {

class Hold {
public:
    // A new join (not one that keeps the game being played). Also at the title: a file picked there before the
    // connection is in is the player's own too.
    void NewJoin() { state_.store(State::armed); }
    // This game hosts: its file is the group's.
    void Hosting() { state_.store(State::none); }

    struct In {
        bool connected = false;
        bool on_title = false;   // CoopSave::OnTitle
        bool race = false;       // race mode in force in this session
        bool run = false;        // a Trial of Courage run or its trips (CoopRogue::FlagsLocal): its own rules
    };
    // Each session frame, before the session's: whether the file being played is not the session's.
    bool Frame(const In& in) {
        State s = state_.load();
        if (s == State::none) return false;
        if (in.connected && in.race) {
            state_.compare_exchange_strong(s, State::none);
            return false;
        }
        if (in.run) return false;   // (its title is the run's, not the way to the host's save)
        if (in.on_title) {
            // (not connected yet: a file may still be picked before the welcome)
            if (in.connected || s == State::held) state_.compare_exchange_strong(s, State::none);
            return false;
        }
        if (in.connected && s == State::armed) state_.compare_exchange_strong(s, State::held);
        return true;
    }
    // Whether Frame's answer can be yes (else the hook asks the client nothing).
    bool Waiting() const { return state_.load(std::memory_order_relaxed) != State::none; }

private:
    enum class State : std::uint8_t {
        none,
        armed,   // joined, not seen connected with a file played yet
        held,    // connected and the player's own file played
    };
    std::atomic<State> state_{State::none};
};

inline Hold& TheHold() {
    static Hold hold;
    return hold;
}

}  // namespace CoopOwnFile
