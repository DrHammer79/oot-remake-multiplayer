// SPDX-License-Identifier: GPL-3.0-or-later
// design-boss-rally-0151 P-C: the rally ball goes to every player (PC-1, R2), on the owner's side.
//
// While a rally ball (CoopEnemyShots::IsRallyBall) of our boss flies, its target slot 0 is locked: Steer
// (coop_boss_game.cpp) does not steer it, so the boss's parry sends the ball back to the player it was aimed at. When a
// player returns it (the owner's applied return, CoopBossShooter::Table::ApplyReturn, or our own Link's), the next
// pick is random: any player in the boss's area who is not down, the one who returned it too (NextPick). A volley's
// first ball goes at a random one as well (FirstPick). Steer puts the next pick in slot 0 before the owner's reflect
// call is made (R2: the table's reflect waits for Picked, at most kPickWaitMs), so the boss's parry of the same ball
// goes to the next player inside one ball's life.
// Player numbers are local ones: 0 is our own Link, another player their number (CoopBossAim::Board).
#ifndef COOP_BOSS_RALLY_H
#define COOP_BOSS_RALLY_H

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CoopBossRally {

inline constexpr std::uint64_t kLockKeepMs = 1500;   // no ball of the boss seen this long: the lock ends
inline constexpr std::uint64_t kLeftMs = 1000;  // Rally::Fit: a round whose last missing player left ends after this
inline constexpr std::uint64_t kSteeredKeepMs = 2000;  // Steer has not seen the boss this long: not ours

// The final volley: at the life one down state may take or less (CoopBossDown::FinalAt), a volley goes to every player
// before he is done with it (Rally::StillToReturn). The next down state may finish him there.
// It is split (Rally::Split): every game flies its own ball at its own Link at the same time, so each player of the round
// has one to send back. All sent back: the last one goes on to the boss (Event complete). One not sent back: everyone
// does the round again (Event again).
// There is no time limit (asked for): whoever is up has to send theirs back. Who goes down, leaves or is kicked is not
// waited for.

// The next pick after `returner` sent the ball back: any fit player (Steer's candidates: within CoopBossAim::kAreaM of
// the boss, not downed or away) with the same chance, `returner` too. Nobody fits: `returner`. `random`: a random number.
std::uint8_t NextPick(std::span<const std::uint8_t> fit, std::uint8_t returner, std::uint32_t random);

// The bosses with a ball rally (the makers of the IsRallyBall balls).
bool HasRally(std::string_view boss);
// Whether it laughs (its own Provoke) before its final volley starts again: Ganondorf only.
bool LaughsAtAMiss(std::string_view boss);

// Whom a boss with a rally goes at between its balls, so a volley's first ball goes at a random player too. The pick is
// kept (the ball flies at whoever slot 0 holds when it is shot) and made anew when a ball of it has ended, when an
// attack of it has ended, and when the picked player is not fit any more. Calc thread only.
class FirstPick {
public:
    // A ball of `boss` flies: the next Of picks anew.
    void Ball(std::uint64_t boss);
    // attacking: its own attack sequence runs (none: not read). None: nobody fits.
    std::optional<std::uint8_t> Of(std::uint64_t boss, std::span<const std::uint8_t> fit, std::optional<bool> attacking,
                                   std::uint32_t random);
    void Keep(std::span<const std::uint64_t> bosses);  // bosses not listed are forgotten
    void Forget() { state_.clear(); }

private:
    struct State {
        std::optional<std::uint8_t> player;
        bool attacked = false;
    };
    std::map<std::uint64_t, State> state_;
};

class Rally {
public:
    // The object walk: the makers (CoopEnemyShots::MakersOf, a boss name or its start) of the rally balls alive in our
    // game now (RallyMakers).
    void Balls(std::span<const std::string_view> makers, std::uint64_t now_ms);
    // A return of our boss's ball: the owner's applied one (ApplyReturn) or our own Link's (player 0). Only for a
    // boss Steer steers (ours); the next pick is Steer's to make. `boss`: its name or a maker (its name's start).
    // False: no boss of ours by that name is steered now (no next pick will come).
    bool Returned(std::string_view boss, std::uint8_t player, std::uint64_t now_ms);

    // A held return by `player` was not ended (the game refused its sleep: Table::TakeUnheld): it does not count.
    void NotHeld(std::string_view boss, std::uint8_t player);

    struct Frame {
        bool locked = false;                    // a ball of the boss flies: slot 0 is not steered
        bool fresh = false;                     // the first locked frame of this ball
        std::optional<std::uint8_t> target;     // whom the ball goes at
        std::optional<std::uint8_t> returner;   // a return waiting for its next pick
        std::uint64_t leg_ms = 0;               // when the ball's present leg began
    };
    // Steer, each frame, for each steered boss of ours.
    Frame See(std::string_view boss, std::uint64_t now_ms);
    // Steer: whom the boss goes at (unlocked: its pick; locked: the next pick it set, which ends the waiting return).
    void Aimed(std::string_view boss, std::uint8_t player, std::uint64_t now_ms);
    // The object walk: bosses whose next pick was set since the last ask (their owner's reflect may go now, R2).
    std::vector<std::string> TakePicked();
    // Our boss shot a rally ball himself (the shooter table saw his own shoot; a parry is none). In the final volley a
    // round starts with it: the fit players now, nobody has returned one.
    void Launched(std::string_view boss);
    // The balls of `boss` are split: his final volley, not completed yet, with another player in the round (no round
    // yet: up in the room). False: one shared ball, as in every earlier volley and alone.
    bool Split(std::string_view boss) const;
    // The object walk, our bosses: what the split round came to since the last ask.
    struct Event {
        std::string boss;
        bool complete = false;  // everyone returned one: a ball goes on to him. False: the round starts again
        std::uint8_t last = 0;  // complete: whose return was the last
        bool flies = false;     // complete: it is our own Link's ball, flying at him already (none to be made)
    };
    std::vector<Event> TakeEvents();
    // The object walk: a boss's life as our game reads it. Above what one down may take no volley is final, and the
    // returns counted so far are dropped.
    void Life(std::string_view boss, std::int32_t life);
    // A final volley was completed (everyone returned one) and no down has used it up yet: the
    // next down may finish him (CoopBossDown::Budget).
    bool Passed(std::string_view boss) const;
    // That down is over and he lives: the next volley is a final one again.
    void UsedUp(std::string_view boss);
    // Another player is up in the room of our boss.
    bool OthersUp(std::string_view boss, std::uint64_t now_ms) const;
    // Steer: `boss` is in its down state: the next volley counts anew.
    void Down(std::string_view boss);
    // `player` did not send the final volley's ball back (it hit them, or it ended without a return): the count is
    // dropped and everyone has to return one again. False: no miss (no final volley, it is completed, `player` has
    // returned theirs, or came up after the ball was shot).
    bool Missed(std::string_view boss, std::uint8_t player);
    // Steer, each frame, after See (now_ms: the same): the fit players now. Who went down, left or was kicked is not in it, so is not
    // waited for. Those of a round's first ball make the round: who comes up later is waited for from the next round on.
    // Whoever was still missing is gone: the round is complete after kLeftMs (a miss said on the way down comes first),
    // or starts again when nobody had returned one.
    void Fit(std::string_view boss, std::vector<std::uint8_t> fit, std::uint64_t now_ms = 0);
    // A return by `from` must not reach the boss (it is counted and its ball ended): the final volley, and another fit
    // player of this round has not returned one yet. `boss`: its name or a maker, as Returned. Ask
    // before Returned.
    bool Hold(std::string_view boss, std::uint8_t from, std::uint64_t now_ms) const;
    // Whom the next ball may go at. Split: our own Link (0) when it is up, since the ball in our game is ours and every
    // other game aims its own; else, or not split, every fit player. So it is empty only when `fit` is.
    std::vector<std::uint8_t> StillToReturn(std::string_view boss, std::span<const std::uint8_t> fit) const;
    // Who returned one in the final volley, as component 44 says it (bit n - 1: player n; `self` is our number).
    // nullopt: nobody.
    std::optional<std::uint16_t> DoneMask(std::string_view boss, std::uint8_t self) const;
    // The round's players the same way (0: no round) and how often a round started again (component 45).
    std::uint16_t RoundMask(std::string_view boss, std::uint8_t self) const;
    std::uint8_t Again(std::string_view boss) const;
    // The same from another game that owns `boss`. Handed to us: a round everyone has returned one in is completed; any
    // other starts again with our own first ball (the old owner's balls belong to no round of ours).
    void Handed(std::string_view boss, std::uint16_t mask, std::uint8_t self, std::uint16_t round = 0,
                std::uint8_t again = 0);
    // Whom the ball of `boss` goes at now (ApplyReturn's target), none when not locked.
    std::optional<std::uint8_t> Target(std::string_view boss, std::uint64_t now_ms) const;
    void Forget();

private:
    struct State {
        std::uint64_t ball_ms = 0;      // a ball of it seen (0: never)
        std::uint64_t steered_ms = 0;   // Steer saw it
        bool flying = false;            // locked as of the last See
        std::optional<std::uint8_t> target;
        std::optional<std::uint8_t> returner;
        std::uint64_t leg_ms = 0;
        bool final_volley = false;
        bool passed = false;            // Passed
        std::vector<std::uint8_t> fit;   // Steer's fit players, all of them
        std::vector<std::uint8_t> done;  // who returned a ball in the final volley, once for each ball
        std::vector<std::uint8_t> round;  // the fit players when the round's ball was shot (empty: not known, all fit)
        bool launched = false;            // a new ball flies: the next Fit makes `round` if there is none
        std::uint8_t again = 0;           // Again
        bool handed = false;              // done and round are another owner's (Handed)
        std::uint64_t left_ms = 0;        // nobody is missing any more, by leaving, since then (0: not so)
    };
    static bool SplitNow(const State& s);
    void StartAgain(const std::string& name, State& s);  // (mutex_ held)
    static bool Locked(const State& s, std::uint64_t now_ms);
    static bool Done(const State& s, std::uint8_t player);
    static bool InRound(const State& s, std::uint8_t player);
    // a fit player of the round other than `from` has not returned one
    static bool Missing(const State& s, std::uint8_t from);
    mutable std::mutex mutex_;
    std::map<std::string, State, std::less<>> bosses_;
    std::vector<std::string> picked_;
    std::vector<Event> events_;
};

Rally& TheRally();

}  // namespace CoopBossRally

#endif
