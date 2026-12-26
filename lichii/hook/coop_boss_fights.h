// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a rally boss's fight (Phantom Ganon, Ganondorf) has the multiplayer changes of the session's option
// (coop_enhance.h; docs/boss-multiplayer.md). Today that is the random target of a volley's balls and of its first ball;
// off, and until the server's answer is here, the ball goes back at whoever returned it.
//
// Pure: the fights here. Tests: tests/lichii/boss_fights_test.cpp. The game's side is in coop_boss_game.cpp.
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CoopBossFights {

// The option is asked from the fight's start on, not when the body is first seen. The server gives every game in the
// fight the same answer and keeps it to the end (CoopEnhance::ForFight).
class Fights {
public:
    struct Body {
        std::string_view boss;
        std::uint64_t actor = 0;
        bool begun = false;  // his fight runs (once is enough, until the body is gone)
        std::uint64_t group = 0;  // bodies of one fight (Koume, Kotake, Twinrova) have the same; 0: a fight of its own
    };
    // The object walk, each time: the boss bodies here. Gives the begun fights whose body is gone.
    std::vector<std::string> Walk(std::span<const Body> here);
    bool Begun(std::string_view boss) const;
    // The option's answer for a begun fight.
    void Told(std::string_view boss, bool on);
    bool On(std::string_view boss) const;
    // All of them; gives the begun ones.
    std::vector<std::string> Forget();

private:
    struct Fight {
        std::uint64_t actor = 0;
        bool begun = false;
        bool on = false;
        std::uint64_t group = 0;
    };
    mutable std::mutex mutex_;
    std::map<std::string, Fight, std::less<>> fights_;
};
Fights& TheFights();

// (Of a group: over when no begun one of it is left.)
// The game's side: Walk, with the option asked for every begun fight and told the ones that ended. `begun` of a boss
// with a room of his own is read here (our boss fight's phase); the caller gives it for Ganondorf.
void WalkFights(std::vector<Fights::Body> here);
void ForgetFights();
// This boss body has lost life (any boss, every walk): one player's fight is no group's any more (CoopEnhance::Hurt).
void HurtFight(std::string_view boss);

}  // namespace CoopBossFights
