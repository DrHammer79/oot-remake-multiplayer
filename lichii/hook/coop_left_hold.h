#pragma once
// design-player-left-hold-0153 phase 1: a short drop is not told in the chat. A player whose connection dropped
// (PLAYER_LEFT timed_out) is mostly back within seconds: their "X left" waits kHoldMs, and the same name back in that
// time means neither "X left" nor "X joined" is said. A Leave and a kick are told at once. Only the chat's words wait:
// the player list and every other part act on PLAYER_LEFT when it comes.
// Pure, no emulator code (tests/lichii/left_hold_test.cpp). One per session, the network thread's.
#include <cstdint>
#include <string>
#include <vector>

#include "coop/net/link_end.hpp"
#include "coop/protocol/messages/session.hpp"

namespace CoopLeftHold {

inline constexpr std::uint64_t kHoldMs = coop::net::kSeatHoldMs;   // (as long as the server keeps their seat)

class LeftHold {
public:
    // PLAYER_LEFT: true says "X left" now; false: it waits (Due).
    bool Left(const std::string& name, coop::protocol::LeaveReason reason, std::uint64_t now_ms) {
        Forget(name);   // (an older drop of theirs: this leave is the one to tell)
        if (reason != coop::protocol::LeaveReason::timed_out) return true;
        waiting_.push_back({name, now_ms + kHoldMs});
        return false;
    }

    // PLAYER_JOINED: true says "X joined"; false: they are back from a drop nobody read about.
    bool Joined(const std::string& name) { return !Forget(name); }

    // The names whose "X left" is to be said now, in the order they dropped. `connected`: we are in the room; while we
    // are not, nobody's return reaches us, so nothing is due. `here(name)`: that name is in the room (we dropped too and
    // they came back meanwhile: WELCOME lists them and no PLAYER_JOINED comes), so nothing is said.
    template <class Here>
    std::vector<std::string> Due(std::uint64_t now_ms, bool connected, Here&& here) {
        std::vector<std::string> due;
        if (!connected) return due;
        std::erase_if(waiting_, [&](const Waiting& w) {
            if (now_ms < w.due_ms) return false;
            if (!here(w.name)) due.push_back(w.name);
            return true;
        });
        return due;
    }

    // The session ended: what waits is never said.
    void Clear() { waiting_.clear(); }

private:
    struct Waiting {
        std::string name;
        std::uint64_t due_ms = 0;
    };
    bool Forget(const std::string& name) {
        return std::erase_if(waiting_, [&](const Waiting& w) { return w.name == name; }) != 0;
    }
    std::vector<Waiting> waiting_;
};

}  // namespace CoopLeftHold
