// SPDX-License-Identifier: GPL-3.0-or-later
// Small things that fights played together get while the host's Enhancement option is on (docs/boss-multiplayer.md):
// - Ganon turns 20% faster (his own turn speeds, as his AI reads them).
// - A Like Like holds its catch up to 8 seconds instead of 5.5 while a friend is near to free them.
// Solo, with the option off or with one player there, nothing is written: the game's own values.
//
// They are floats an AI graph's blackboard names (coop_pivot.h `ai`). A key is kept on the board itself (per actor) or,
// as all of these are, taken from a parameter file (Like Like: RestraintParam; Ganon: DungeonBossGanon, MovementParam):
// that value is in the file's object, one for every actor that uses the file, and stays when the actor is gone. So it is
// changed once however many use it, and put back when the last one is done. Only while it is still what we wrote.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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
inline constexpr float kGanonTurn = 1.20f;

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
inline constexpr float kHoldFrames = 480.0f;  // 8 s by the number (its own: 330); seen: 7.3 s and 5.2 to 5.5 s
inline constexpr bool kLongerHold = false;  // not switched on until a friend's hit frees the one caught (#585)
inline constexpr float kFriendNearM = 30.0f;  // a friend this near can come and hit it

// ---- floats on an actor's AI boards ----
namespace board {
inline constexpr std::uint64_t kNamesF32 = 0x18;  // in the AINB's name table: u16 count, u16 first
inline constexpr std::uint64_t kCount = 0x40;
inline constexpr std::uint64_t kValues = 0x48;
inline constexpr std::uint64_t kBindCount = 0xb0;
inline constexpr std::uint64_t kBinds = 0xb8;
inline constexpr std::uint64_t kBindParam = 0x8;   // in a bind: where the parameter file's value is; 0: none
inline constexpr std::uint64_t kSharedF32 = 0x48;  // in [board + ai::kBoardShared]: a bit per float its setter leaves alone
}  // namespace board
struct FloatPlace {
    std::uint64_t at = 0;
    bool param = false;  // in a parameter file's object: other actors read the same one
};
// Where the float `name` of board `in` is, as the game's own getter finds it; none when the board does not name it, takes
// it from another board, or a read fails.
std::optional<FloatPlace> FindFloat(const Read& read, std::uint64_t in, std::string_view name);
std::optional<std::uint64_t> FloatAt(const Read& read, std::uint64_t in, std::string_view name);

// The floats we changed, by actor, with what they were.
// What the game's own value of a key can be. Anything else is not that value: left alone, and said.
struct Range {
    float low = 0, high = 0;
};
inline constexpr Range kHoldRange{60.0f, 1800.0f};  // frames (the Like Like's file: 330)
inline constexpr Range kTurnRange{0.1f, 12.5f};     // radians a second (Ganon in the game: 0.5236, 1.047, 2.793, 2.985)

class Tuner {
public:
    enum class Mode { times, value };
    // Sets every key of `keys` on `actor`'s boards (its own value times `by`, or `by`). Looks at the boards only when
    // the actor is new, ours were overwritten, or (nothing found) every kRetryMs. Answers how many floats it wrote now.
    std::size_t Set(std::uint64_t actor, const std::string_view* keys, std::size_t count, Mode mode, float by,
                    Range range, std::uint64_t now_ms, const Read& read, const Write& write);
    std::size_t Restore(std::uint64_t actor, const Read& read, const Write& write);
    std::size_t RestoreAll(const Read& read, const Write& write);
    std::vector<std::uint64_t> Actors() const;
    bool Any() const { return !actors_.empty(); }
    // For the log. What the last Set wrote: "GachaInputFrame 330 to 480, ...".
    const std::string& Wrote() const { return wrote_; }
    // The values the last Set found outside their range, each told once per actor until Forget; empty: none.
    const std::string& Odd() const { return odd_; }
    // Whether Set has looked for kMissMs and found none of the actor's keys: true once per actor until Forget.
    bool Missed(std::uint64_t actor, std::uint64_t now_ms);
    void Forget() {
        missed_.clear();
        odd_said_.clear();
        actors_.clear();
        params_.clear();
    }
    static constexpr std::uint64_t kRetryMs = 500;
    static constexpr std::uint64_t kMissMs = 5000;

private:
    struct Entry {
        std::uint64_t board = 0, file = 0, at = 0;
        float was = 0, wrote = 0;
        bool param = false;
    };
    struct Param {  // a parameter file's float we changed, by its address
        float was = 0, wrote = 0;
        std::set<std::uint64_t> users;
    };
    struct Actor {
        std::uint64_t looked_ms = 0;
        std::uint64_t first_ms = 0;
        bool found = false;  // a value of its keys was there, changed or not
        std::vector<Entry> entries;
    };
    bool Ours(const Entry& e, const Read& read) const;
    bool PutBack(std::uint64_t actor, const Entry& e, const Read& read, const Write& write);
    std::map<std::uint64_t, Actor> actors_;
    std::map<std::uint64_t, Param> params_;
    std::string wrote_, odd_;
    std::set<std::uint64_t> missed_;                               // told so already
    std::set<std::pair<std::uint64_t, std::string>> odd_said_;     // (actor, key)
};

}  // namespace CoopBossPieces
