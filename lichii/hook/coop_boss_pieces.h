// SPDX-License-Identifier: GPL-3.0-or-later
// Small things that fights played together get while the host's Enhancement option is on (docs/boss-multiplayer.md):
// - Ganon turns 15% faster (his own turn speeds, as his AI reads them).
// - A Like Like holds its catch up to 8 seconds instead of 5.5 while a friend is near to free them.
// Solo, with the option off or with one player there, nothing is written: the game's own values.
//
// They are floats on the actor's own AI board (an AI graph's blackboard, coop_pivot.h `ai`), written per
// actor, so nothing else in the game reads them. Each is put back by Tuner only while it is still what we wrote.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "coop_pivot.h"

namespace CoopBossPieces {

using Read = CoopPivot::ReadFn;
using Write = std::function<bool(std::uint64_t address, float value)>;

// ---- Ganon ----
inline constexpr std::array<std::string_view, 2> kGanon{"Enemy_DungeonBoss_Ganon",
                                                        "Enemy_DungeonBoss_Ganon_SecondHalfBattle"};
bool IsGanon(std::string_view actor);
// Enemy_DungeonBoss_Ganon.action.root: how fast he turns in an attack, in the last part's attack, walking, running.
inline constexpr std::array<std::string_view, 4> kGanonTurnKeys{"BasicAttackMaxRotSpeed", "ClimaxBasicAttackMaxRotSpeed",
                                                                "WalkRotateSpeed", "RunRotateSpeed"};
inline constexpr float kGanonTurn = 1.15f;

// Ganon's fight under Multiplayer fights, per body (by its shared id). Asked as an open fight: a game that loads his
// scene first counts one player, and the next one in before his first lost life turns it on for both. Over when he is
// dead or gone, so a retry asks anew.
struct FightCalls {
    std::function<bool(std::uint64_t id)> on;    // CoopEnhance::ForFight, open
    std::function<void(std::uint64_t id)> hurt;  // CoopEnhance::Hurt
    std::function<void(std::uint64_t id)> over;  // CoopEnhance::End
};
class OpenFights {
public:
    // One live body this walk; `lost_life`: under its full life. Whether the fight's changes are on.
    bool Step(std::uint64_t id, bool lost_life, const FightCalls& calls);
    // The bodies alive this walk: every other fight asked for is over.
    void Keep(const std::set<std::uint64_t>& alive, const FightCalls& calls);
    void Forget() { asked_.clear(); }

private:
    std::set<std::uint64_t> asked_;
};

// ---- Like Like ----
inline constexpr std::string_view kLikeLike = "Enemy_LikeLike";
// Enemy_LikeLike.action.BasicAttack.module: frames (60 a second) it keeps its catch; read as the hold starts.
inline constexpr std::array<std::string_view, 1> kHoldKeys{"GachaInputFrame"};
inline constexpr float kHoldFrames = 480.0f;  // 8 s (its own: 330)
inline constexpr float kFriendNearM = 30.0f;  // a friend this near can come and hit it

// ---- floats on an actor's AI boards ----
namespace board {
inline constexpr std::uint64_t kNamesF32 = 0x18;  // in the AINB's name table: u16 count, u16 first
inline constexpr std::uint64_t kCount = 0x40;
inline constexpr std::uint64_t kValues = 0x48;
inline constexpr std::uint64_t kBindCount = 0xb0;
inline constexpr std::uint64_t kBinds = 0xb8;
}  // namespace board
// Where board `in` keeps its float `name` itself; none when it does not name it, takes it from another board, or a read fails.
std::optional<std::uint64_t> FloatAt(const Read& read, std::uint64_t in, std::string_view name);

// The floats we changed, by actor, with what they were.
class Tuner {
public:
    enum class Mode { times, value };
    // Sets every key of `keys` on `actor`'s boards (its own value times `by`, or `by`). Looks at the boards only when
    // the actor is new, ours were overwritten, or (nothing found) every kRetryMs. Answers how many floats it wrote now.
    std::size_t Set(std::uint64_t actor, const std::string_view* keys, std::size_t count, Mode mode, float by,
                    std::uint64_t now_ms, const Read& read, const Write& write);
    std::size_t Restore(std::uint64_t actor, const Read& read, const Write& write);
    std::size_t RestoreAll(const Read& read, const Write& write);
    std::vector<std::uint64_t> Actors() const;
    bool Any() const { return !actors_.empty(); }
    void Forget() { actors_.clear(); }
    static constexpr std::uint64_t kRetryMs = 500;

private:
    struct Entry {
        std::uint64_t board = 0, file = 0, at = 0;
        float was = 0, wrote = 0;
    };
    struct Actor {
        std::uint64_t looked_ms = 0;
        std::vector<Entry> entries;
    };
    static bool Ours(const Entry& e, const Read& read);
    std::map<std::uint64_t, Actor> actors_;
};

}  // namespace CoopBossPieces
