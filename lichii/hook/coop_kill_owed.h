#pragma once

// A kill that is another player's (KILL_CREDIT) is owed to them until their game says it has it
// (fix-kill-credit-sent-once-0153, docs/enemy-forms.md). KILL_CREDIT went once: with a link that died in that second it
// was lost, and a boss or mini-boss the game keeps dead dies once per save, so that player never got its form.
//
// The enemy's game sends KILL_CREDIT as before (an older game counts that one) and right after it KILL_OWED (574), the
// same kill with a number of its own; KILL_OWED goes again until the player's game answers it settled. That game counts
// each kill once, whichever of the two arrive and how often: a KILL_CREDIT is counted and waits for its number, a
// KILL_OWED takes such a waiting one or, with none waiting, is counted itself. Both go on channel 0, in order. An older
// game or server skips KILL_OWED: as before.
//
// Pure: no emulator. The Ledger is the enemy's game's, Taken the player's; TheKills holds both for the module (the
// frame and the messages: coop_form_copies_game.cpp).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop/protocol/os_random.hpp"

namespace CoopKillOwed {

using Roster = std::map<std::uint8_t, std::string>;  // who is in the session: player number -> name

class Ledger {
public:
    static constexpr std::uint64_t kAgainMs = 5'000;      // the first wait; twice as long each time
    static constexpr std::uint64_t kAgainMostMs = 60'000;  // up to this (an older game never answers)
    static constexpr int kMostWaits = 5;  // waits of kAgainMostMs, then a kill that can be made again is dropped: the
                                          // player may be a split-screen seat, which nobody answers for
    static constexpr std::size_t kMost = 64;

    // `stream`: this game run's own random number (not 0), so a restarted game's seq 1 is another kill.
    explicit Ledger(std::uint64_t stream) : stream_(stream) {}

    // Each frame with a session: its players, and its room (FLAG_LOAD; 0 not known yet). Another room is another
    // group: nothing is owed there. A player who comes back is told at once.
    void Session(const Roster& players, std::uint32_t room) {
        if (room != 0) {
            if (room_ != 0 && room != room_) {
                owed_.clear();
            }
            room_ = room;
        }
        if (players.empty() || players == players_) {
            return;
        }
        for (Entry& e : owed_) {
            if (NumberOf(players_, e.name) != NumberOf(players, e.name)) {
                e.next_ms = 0;
                e.wait_ms = kAgainMs;
                e.most_waits = 0;
            }
        }
        players_ = players;
    }

    // Each frame, before Session: Enemy forms on (in co-op the host's switch). Off: no game counts or answers a kill
    // (coop_enemy_forms_unlock.h InPlay), so none is owed and nothing goes again. The ones owed from while it was on
    // are kept, not dropped: after our own rejoin the switch reads off until the host's settings are here again.
    void Forms(bool on) {
        forms_on_ = on;
    }

    void Renamed(const std::string& from, const std::string& to) {
        for (Entry& e : owed_) {
            if (e.name == from) {
                e.name = to;
            }
        }
    }

    // A KILL_CREDIT is being sent: the KILL_OWED to send right after it. By the player's name, as a rejoin may give
    // another number. `once`: the kill cannot be made again on this save (a full list drops the others first).
    // Nothing for a player we have no name of, or with the forms off.
    std::optional<coop::protocol::KillOwed> Note(const coop::protocol::KillCredit& credit, bool once,
                                                 std::uint64_t now_ms) {
        const auto who = players_.find(credit.killer);
        if (!forms_on_ || who == players_.end()) {
            return std::nullopt;
        }
        if (owed_.size() >= kMost) {
            const auto drop = std::find_if(owed_.begin(), owed_.end(), [](const Entry& e) { return !e.once; });
            owed_.erase(drop == owed_.end() ? owed_.begin() : drop);
        }
        owed_.push_back(Entry{++seq_, who->second, credit.enemy, once, now_ms + kAgainMs, kAgainMs});
        return Say(owed_.back(), credit.killer);
    }

    // The ones to send (again) now. A player who is away is waited for.
    std::vector<coop::protocol::KillOwed> Due(std::uint64_t now_ms) {
        std::vector<coop::protocol::KillOwed> out;
        if (!forms_on_) {
            return out;
        }
        std::erase_if(owed_, [&](const Entry& e) {
            return !e.once && e.most_waits >= kMostWaits && now_ms >= e.next_ms && NumberOf(players_, e.name) != 0;
        });
        for (Entry& e : owed_) {
            const std::uint8_t to = NumberOf(players_, e.name);
            if (to == 0 || now_ms < e.next_ms) {
                continue;
            }
            e.next_ms = now_ms + e.wait_ms;
            if (e.wait_ms == kAgainMostMs && e.most_waits < kMostWaits) {
                ++e.most_waits;
            }
            e.wait_ms = std::min(e.wait_ms * 2, kAgainMostMs);
            out.push_back(Say(e, to));
        }
        return out;
    }

    // A KILL_OWED with `settled` came: true when it ended one of ours.
    bool Settled(const coop::protocol::KillOwed& answer) {
        return answer.settled && answer.stream == stream_ &&
               std::erase_if(owed_, [&](const Entry& e) { return e.seq == answer.seq; }) != 0;
    }

    std::size_t Size() const {
        return owed_.size();
    }

private:
    struct Entry {
        std::uint32_t seq = 0;
        std::string name;
        std::string enemy;
        bool once = false;
        std::uint64_t next_ms = 0;
        std::uint64_t wait_ms = kAgainMs;
        int most_waits = 0;
    };

    static std::uint8_t NumberOf(const Roster& players, const std::string& name) {
        for (const auto& [number, n] : players) {
            if (n == name) {
                return number;
            }
        }
        return 0;
    }

    coop::protocol::KillOwed Say(const Entry& e, std::uint8_t to) const {
        return {coop::protocol::kPlayerSelf, to, stream_, e.seq, false, e.enemy};
    }

    std::uint64_t stream_;
    std::uint32_t seq_ = 0;
    std::uint32_t room_ = 0;
    bool forms_on_ = true;
    Roster players_;
    std::vector<Entry> owed_;
};

class Taken {
public:
    // Our game counted a KILL_CREDIT for `enemy`: its KILL_OWED is not counted too.
    void Counted(const std::string& enemy) {
        ++unnamed_[enemy];
    }

    // A KILL_OWED for us: true when it is settled now (answer it), false when it could not be counted yet (it comes
    // again). `count` adds the kill to our record; called only for a kill we do not have.
    template <typename Count>
    bool Take(const coop::protocol::KillOwed& owed, Count&& count) {
        const std::pair<std::uint64_t, std::uint32_t> id{owed.stream, owed.seq};
        if (had_.contains(id)) {
            return true;
        }
        if (const auto it = unnamed_.find(owed.enemy); it != unnamed_.end()) {
            if (--it->second == 0) {
                unnamed_.erase(it);
            }
        } else if (!count()) {
            return false;
        }
        had_.insert(id);
        return true;
    }

private:
    std::map<std::string, std::uint32_t> unnamed_;
    std::set<std::pair<std::uint64_t, std::uint32_t>> had_;
};

struct Kills {
    std::mutex mutex;  // everything below
    Ledger ledger{NewStream()};
    Taken taken;
    std::vector<coop::protocol::KillOwed> in;  // for us, from the network thread; the frame takes them

    static std::uint64_t NewStream() {
        std::uint64_t stream = 0;
        while (stream == 0) {
            stream = coop::protocol::os_random_u64();
        }
        return stream;
    }
};

inline Kills& TheKills() {
    static Kills kills;
    return kills;
}

}  // namespace CoopKillOwed
