// SPDX-License-Identifier: GPL-3.0-or-later
// boss-down-limit: how much life one down state of a boss may take when more than one player is up in his room, so that
// several players' hits in one down never skip the fight. Phantom Ganon and Ganondorf as the others: no volley
// decides their last down.
//
// boss-down-limit-rest: the other main bosses have it too (kRest). A hit outside a down is the
// game's own, and any down that begins at its share or less may kill. A boss whose down is not read has no limit.
#ifndef COOP_BOSS_DOWN_H
#define COOP_BOSS_DOWN_H

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_boss.h"

namespace CoopBossDown {

// fix-boss-count-by-place-0152: who is up near a boss, for every rule that counts players (the limit per down, the group
// hits, the sisters). By the place each player sends, never by a body a boss could aim at (FightCandidatePlace): that
// body is parked 500 m up while its player acts near our Link or in lift reach, and always in the fight of a boss that
// is not steered (Twinrova), so a player with the Mirror Shield up was counted by nobody but their own game.
struct Person {
    std::uint8_t number = 0;
    bool up = false;       // not down, loading, in a menu or a cutscene
    bool villain = false;  // on the villains' side (heroes vs villains)
    std::optional<coop::protocol::Vec3> place;  // in our scene; none: elsewhere or not heard from
};
struct Near {
    std::uint16_t players = 0;  // bit n - 1: player n counts
    std::uint16_t here = 0;     // near him and in his room, also when not up (who has a menu up goes on counting there)
    std::string why;            // for the log: each player and the reason they do not count
};
// `room`: the boss's own (CoopBoss::RoomOfScene), asked too: a dungeon is one scene, so who stands before the boss door or
// on another floor is within the 40 m but cannot hit. StillInside, not Inside: Twinrova's platform has a lower edge that
// players fall to. None (Ganondorf, Ganon, a rematch stage): the 40 m alone.
Near WhoIsNear(const coop::protocol::Vec3& boss_at, const std::vector<Person>& people,
               const CoopBoss::Room* room = nullptr);

struct Limit {
    std::string_view boss;
    std::int32_t down_life;  // the most life one down takes; a down that starts at this or less is the last one
    std::int32_t downs;      // the downs of a fight at full damage: the solo count
};
inline constexpr Limit kPhantomGanon{"Enemy_DungeonBoss_PhantomGanon", 14, 3};
inline constexpr Limit kGanondorf{"Enemy_DungeonBoss_Ganondorf", 14, 5};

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

const Limit* LimitOf(std::string_view boss);
// A down that starts at this life is the last one.
bool FinalAt(std::string_view boss, std::int32_t life);

class Budget {
public:
    struct Look {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool down = false;    // he plays a down animation
        bool ours = false;    // our game owns him
        bool others = false;  // another player is up in his room
        bool again = false;   // too few players hit in the last down: this one is it again (CoopBossGroup::Counter)
        bool reaction = false;  // he plays a hit reaction: a down under way goes on, none starts
        bool too_few = false;   // not enough players have hit at this opening: his floor stays between two downs too
    };
    // The object walk, each time.
    void See(std::string_view boss, const Look& look, std::uint64_t now_ms);
    // The boss whose Life step is limited now (0: none). Any thread.
    std::uint64_t Guarded() const { return guarded_.load(std::memory_order_acquire); }
    // The owner's Life step: what a sum of `hurt` may take from `life`. `enough`: enough players have hit in this down
    // (CoopBossGroup::Counter::Enough); without it he is not finished.
    std::int32_t Step(std::uint64_t actor, std::int32_t life, std::int32_t hurt, bool enough = true) const;
    std::string BossOf(std::uint64_t actor) const;  // his name (empty: not known)
    void Forget();

private:
    struct State {
        std::uint64_t actor = 0;
        bool began = false;       // the first ball or down was seen
        std::int32_t start = 0;   // his life when the last down began
        std::int32_t floor = 0;   // no hit takes him under this
        bool down = false;
        bool killable = false;    // this down may finish him
        bool ours = false;
        bool others = false;
        std::uint64_t down_ms = 0;
    };
    mutable std::mutex mutex_;
    std::map<std::string, State, std::less<>> bosses_;
    std::atomic<std::uint64_t> guarded_{0};
};

Budget& TheBudget();

}  // namespace CoopBossDown

#endif
