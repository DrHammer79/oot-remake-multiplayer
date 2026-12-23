// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit: how much life one down state of a rally boss (Phantom Ganon's stage 2, Ganondorf) may take when more
// than one player is up in his room, so that several players' hits in one down never skip the final volley.
//
// Read in the game's files (addresses and numbers only): Phantom Ganon has 42 life and three rally steps (from 58 % and
// 29 % of it on), Ganondorf 70 and five (each 20 %): 14 life a step for both. The chance time agrees: 12 damage use up
// the extra time a hit adds (AdditionalChanceTimeUnuseDamage), then he gets up by himself. So a solo fight has 3 and 5
// downs, and kDownLife is 14. Co-op keeps the solo count.
//
// Applied in one place, the owner's Life step (hookshot's LIFE_STEP), to every hit alike: our Link's, another player's
// and a late one. The hit itself stays (flinch, flash, sound): only the life it takes is cut. Every game follows the
// boss, a copy too, so a new owner knows what the down under way began with; nothing is sent for it.
//
// A share begins with a down and ends when he has been up for kDownGapMs. A hit outside a down is the game's own: it
// takes no share. Only for the two rally bosses it stops where it would save the group a down (UpFloor), at 1 at last.
//
// boss-down-limit-rest: the other main bosses have it too (kRest). They have no volley: a hit outside a down is the
// game's own, and any down that begins at its share or less may kill. A boss whose down is not read has no limit.
#ifndef COOP_BOSS_DOWN_H
#define COOP_BOSS_DOWN_H

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CoopBossDown {

struct Limit {
    std::string_view boss;
    std::int32_t down_life;  // the most life one down takes; a volley that starts at this or less is the final one
    std::int32_t downs;      // the downs of a fight at full damage: the solo count
    bool rally = false;      // his last down needs a final volley, and no hit outside a down takes one of his downs
};
inline constexpr Limit kPhantomGanon{"Enemy_DungeonBoss_PhantomGanon", 14, 3, true};
inline constexpr Limit kGanondorf{"Enemy_DungeonBoss_Ganondorf", 14, 5, true};

// The others, from the game's files too: the damage that uses up the extra time of one opening and one sword hit (2), as
// 12 and 14 above. Barinade 15 life (2), Volvagia 60 (10), Morpha 48 (8), Bongo Bongo 56, Twinrova 48 and Ganon 36,
// then 18 (12 each). Gohma (21) and King Dodongo (24) name no such damage: three downs each (chosen; King Dodongo also
// changes at 70 % and 40 % of his life). Not here: Koume and Kotake, whom only a beam sent back hurts.
inline constexpr Limit kRest[] = {
    {"Enemy_DungeonBoss_Gohma", 7, 3},
    {"Enemy_DungeonBoss_Dodongo", 8, 3},
    {"Enemy_DungeonBoss_Barinade", 4, 4},
    {"Enemy_DungeonBoss_Volvagia", 12, 5},
    {"Enemy_DungeonBoss_Morpha", 10, 5},
    {"Enemy_DungeonBoss_BongoBongo", 14, 4},
    {"Enemy_DungeonBoss_Twinrova", 14, 4},
    {"Enemy_DungeonBoss_Ganon", 14, 3},
    {"Enemy_DungeonBoss_Ganon_SecondHalfBattle", 14, 2},
};

// No down animation for this long: the down is over (his own knockdown goes from one animation into the next).
inline constexpr std::uint64_t kDownGapMs = 2000;
// One share holds for this long at most (the longest opening in the game's files is 1088 frames, Ganon's second half).
// A group that brings him down again within kDownGapMs, or keeps him flinching, would else hold him at a used-up share
// for ever. Counted in the walk's own steps of at most kWalkStepMs, so a menu in which the walk stands still is not in it.
inline constexpr std::uint64_t kShareMaxMs = 40'000;
inline constexpr std::uint64_t kWalkStepMs = 1000;

const Limit* LimitOf(std::string_view boss);
// A volley that starts at this life is the final one.
bool FinalAt(std::string_view boss, std::int32_t life);
// A rally boss is up with `downs` still to come: the least life a hit may leave him, so that it takes none of them.
std::int32_t UpFloor(const Limit& limit, std::int32_t downs);

class Budget {
public:
    struct Look {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool down = false;    // he plays a down animation
        bool ours = false;    // our game owns him
        bool others = false;  // another player is up in his room
        bool ball = false;    // a rally ball of his flies (his stage before the rally has no limit)
        bool passed = false;  // a final volley was completed (Rally::Passed)
        bool again = false;   // too few players hit in the last down: this one is it again (CoopBossGroup::Counter)
        bool reaction = false;  // he plays a hit reaction: a down under way goes on, none starts
        bool too_few = false;   // not enough players have hit at this opening: his floor stays between two downs too
        bool last = false;      // the group count: this opening is the last one
    };
    // The object walk, each time. True: a down that could kill him is over and he lives: a new final volley is due.
    bool See(std::string_view boss, const Look& look, std::uint64_t now_ms);
    // One down has held longer than any does (kShareMaxMs): the next See begins a new share in it, and the group count a
    // new opening with it.
    bool Spent(std::string_view boss, std::uint64_t actor, std::uint64_t now_ms) const;
    // The boss whose Life step is limited now (0: none). Any thread.
    std::uint64_t Guarded() const { return guarded_.load(std::memory_order_acquire); }
    // The owner's Life step: what a sum of `hurt` may take from `life`. `enough`: enough players have hit in this down
    // (CoopBossGroup::Counter::Enough); without it he is not finished.
    std::int32_t Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, bool enough = true) const;
    std::string BossOf(std::uint64_t actor) const;  // his name (empty: not known)
    // Why Step cuts a hit on him now, for the log (empty: he is not known).
    std::string_view Why(std::uint64_t actor, bool enough = true) const;
    void Forget();

private:
    struct State {
        std::uint64_t actor = 0;
        bool began = false;       // the first ball or down was seen
        bool rally = false;
        std::int32_t start = 0;   // his life when the last down began
        std::int32_t floor = 0;   // no hit takes him under this
        bool down = false;
        bool lies = false;        // he plays a down animation now (`down` goes on for kDownGapMs after it)
        bool killable = false;    // this down may finish him
        bool again = false;       // this down is the last one again (Look::again)
        bool ours = false;
        bool others = false;
        std::uint64_t down_ms = 0;
        std::uint64_t seen_ms = 0;
        std::uint64_t held_ms = 0;  // how long this share holds already
    };
    mutable std::mutex mutex_;
    std::map<std::string, State, std::less<>> bosses_;
    std::atomic<std::uint64_t> guarded_{0};
};

Budget& TheBudget();

// The one place that says whether a fight has the multiplayer changes: this down limit, the random target of a volley's
// balls and the final volley at everyone. The answer is the session's option (CoopEnhance::ForFight), asked from the
// fight's start on, not when the body is first seen: an ask before the server knows the player is in the boss room is
// answered when it does. The server gives every game in the fight the same answer and keeps it to the end. Off, and until the answer is here: none of them; the
// shared ball goes back at whoever returned it. How many players are up is asked by each change itself, all the time.
class Fights {
public:
    struct Body {
        std::string_view boss;
        std::uint64_t actor = 0;
        bool begun = false;  // his fight runs (once is enough, until the body is gone)
        std::uint64_t group = 0;  // bodies of one fight (Koume, Kotake, Twinrova) have the same; 0: a fight of its own
    };
    // The object walk, each time: the boss bodies here. Gives the begun fights whose body is gone (of a group: when no
    // begun one of it is left).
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

// The game's side (coop_boss_game.cpp): Walk, with the option asked for every begun fight and told the ones that ended.
// `begun` of a boss with a room of his own is read here (our boss fight's phase); the caller gives it for Ganondorf.
void WalkFights(std::vector<Fights::Body> here);
void ForgetFights();
// This boss body has lost life (any boss, every walk): one player's fight is no group's any more (CoopEnhance::Hurt).
void HurtFight(std::string_view boss);

}  // namespace CoopBossDown

#endif
