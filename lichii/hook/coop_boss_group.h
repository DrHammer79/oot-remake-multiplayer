// SPDX-License-Identifier: GPL-3.0-or-later
// boss-group-hits: who has hit a boss at this opening. Half of the players up in his room (rounded up) must hit him at
// every opening, everyone at the last one. Hits stay counted: an opening that ends with too few comes again, and only
// those who missed have to hit. Nobody fills in for another player.
//
// This file only counts. What his life does is decided in one place, CoopBossDown::Budget: while Enough is false the
// next down keeps the last one's floor, and the last down does not finish him.
// The owner counts (its own Link's hits, and the others' by their DAMAGE) and says it in component 52. Every other game
// keeps the owner's newest count, so a new owner goes on with it and every screen shows the same "2/4".
// Players here are numbers from 1; a set of them is a mask, bit n - 1: player n.
#ifndef COOP_BOSS_GROUP_H
#define COOP_BOSS_GROUP_H

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopBossGroup {

enum class Counts : std::uint8_t {
    any,       // any hit of his opening, and the one that made it (Gohma: the seed in her eye, a slash at it)
    no_life,   // only a hit that takes no life: the one that stuns him (King Dodongo: a bomb in his mouth)
};
enum class Last : std::uint8_t {
    kept,   // everyone hits, the hits stay counted
    round,  // everyone hits in the same down: one miss and all go again
    none,   // he has another fight after this one: half, as at the other openings
};
struct Rule {
    std::string_view boss;
    std::string_view title;  // for the banner
    Counts counts;
    Last last = Last::kept;
    bool opener = true;  // the hit that made the opening counts too (Ganondorf's own ball sent back does not)
};
const Rule* RuleOf(std::string_view boss);  // nullptr: this boss is not counted

inline constexpr std::uint64_t kOpenerMs = 1500;  // a hit this long before the down made it
inline constexpr std::uint64_t kSettleMs = 500;   // with no `opener`: a hit counts from this long after the down began
inline constexpr std::uint64_t kLateMs = 1000;    // another player's hit still counts this long after the down
inline constexpr std::uint64_t kFitKeepMs = 3000;  // who is up was not said this long: nobody is waited for
// No time lets a player off who is up in the room (no idle rule, the host kicks), but the tries do: an opening that came
// again this often lets the fight go on. Someone may be waited for whose hits never count: a guest's split-screen player
// (his hits come as that guest's), a standing host, a hit no game could name. A boss must always be able to die.
inline constexpr std::uint8_t kLetOffTries = 3;

// twinrova-everyone: the fight must never stick. Once someone has tried, a player who has not done their part within
// this much game time counts as done.
inline constexpr std::uint64_t kIdleDoneMs = 90'000;  // 0: no limit, a standing player is waited for
inline constexpr std::uint64_t kIdleTickMs = 1'000;  // (a hitch or a load counts as no more than this)

struct IdleClock {
    std::uint64_t last_ms = 0;
    std::uint64_t waited_ms = 0;
    std::uint64_t limit_ms = kIdleDoneMs;
    void Restart() { waited_ms = 0; }
    // Each walk. `waiting`: the fight waits for someone (else the clock starts over). `stopped`: paused or an event.
    // True once the wait has lasted limit_ms.
    bool Tick(std::uint64_t now_ms, bool waiting, bool stopped) {
        const std::uint64_t passed = last_ms != 0 && now_ms > last_ms ? now_ms - last_ms : 0;
        last_ms = now_ms;
        if (!waiting) {
            waited_ms = 0;
        } else if (!stopped) {
            waited_ms += passed < kIdleTickMs ? passed : kIdleTickMs;
        }
        return limit_ms != 0 && waited_ms >= limit_ms;
    }
};

// Our own game is paused or plays an event (the frame's reading of our Link): that clock stands. Any thread.
inline std::atomic<bool> g_clock_stopped{false};

// How many of `group` players must hit: half, rounded up; all of them at the last opening.
unsigned Need(unsigned group, bool last);
// twinrova-everyone: "Still to do: P2, P4" for one to three players; nothing for none or more.
std::optional<std::string> StillToDo(std::uint16_t missing);

class Counter {
public:
    // Steer, each frame, our bosses: the players up in the boss's room now.
    void Fit(std::string_view boss, std::uint16_t players, std::uint64_t now_ms);
    // `player` hit him: in the owner's game anyone (by DAMAGE), in every game its own Link (it may be the owner next).
    void Hit(std::string_view boss, std::uint8_t player, bool took_life, std::uint64_t now_ms);

    struct Look {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool down = false;
        bool reaction = false;  // he plays a hit reaction: a down under way goes on, none starts
        bool last = false;  // a down that starts at this life is the last one (CoopBossDown::FinalAt)
        bool ours = false;
        bool on = false;    // this fight has the multiplayer changes (asked while he is down, the answer comes later)
    };
    // The object walk, each time, before Budget::See. True: this down is the last one again (too few had hit).
    bool See(std::string_view boss, const Look& look, std::uint64_t now_ms);
    // Enough players have hit at this opening. Always true for a boss without a rule, alone, or with the option off.
    bool Enough(std::string_view boss, std::uint64_t now_ms) const;

    // Component 52. nullopt: nothing to say (no opening yet, alone, off).
    std::optional<coop::protocol::BossGroup> Out(std::string_view boss) const;
    void In(std::string_view boss, const coop::protocol::BossGroup& in);  // the owner's newest, for our copy

    std::vector<std::string> TakeLines();  // banner notices
    void Forget();

private:
    struct State {
        std::uint64_t actor = 0;
        std::int32_t start = 0;       // his life when this opening began
        std::uint16_t fit = 0;
        std::uint64_t fit_ms = 0;
        std::uint16_t group = 0;      // who was up when this down began
        std::uint16_t done = 0;
        std::uint8_t opening = 0;     // counts the openings, from 1 (0: none yet; it wraps past 0)
        std::uint8_t down_opening = 0;  // the opening of the last down we saw
        bool last = false;
        bool down = false;
        bool again = false;
        std::uint8_t tries = 0;       // how often this opening came again with too few
        std::uint64_t began_ms = 0;   // when this down began
        bool ours = false;
        bool on = false;
        std::uint64_t down_ms = 0;    // last seen down
        std::map<std::uint8_t, std::uint64_t> early;  // hits while he was not down: they may have made the next one
        std::uint16_t said_done = 0;
        std::uint8_t said_opening = 0;
    };
    static bool Met(const State& s, std::uint64_t now_ms);
    void SayMissed(const Rule& rule, const State& s);                                    // (mutex_ held)
    void Say(const Rule& rule, State& s);  // (mutex_ held)
    mutable std::mutex mutex_;
    std::map<std::string, State, std::less<>> bosses_;
    std::vector<std::string> lines_;
};

Counter& TheCounter();

// Where bombs and bombchus ended, whoever threw them. King Dodongo is stunned only by a bomb he eats, and the hit it
// makes does not always name the bomb or our Link, so the hit alone cannot say whose it was. The bomb can: each game
// knows its own, and another player's by its copy (gone here first: he ate the copy) or by its OBJECT_REMOVE.
class Bombs {
public:
    void Note(std::uint8_t player, const coop::protocol::Vec3& at, std::uint64_t now_ms);
    struct End {
        std::uint8_t player = 0;
        coop::protocol::Vec3 at{};
        std::uint64_t ms = 0;
    };
    // The ends near `boss`, each given once.
    std::vector<End> Take(const coop::protocol::Vec3& boss, std::uint64_t now_ms);
    void Forget();

    static constexpr float kReach = 8.0f;  // from his place to his mouth and the blast in it (not measured in a game)
    static constexpr std::uint64_t kKeepMs = 1000;

private:
    std::mutex mutex_;
    std::vector<End> ends_;
};
Bombs& TheBombs();

}  // namespace CoopBossGroup

#endif
