// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ganon's three combos against a group (docs/boss-multiplayer.md "Ganon's combos"). Two parts each, the second with a
// warning of its own, then an opening:
//   leap:  he roars, then the leap his AI asked for
//   blade: his swing, he turns to another player and holds, then his back swing at that player
//   spin:  his rush, he holds, then his spin
// The idea is deanrather/ootrr's (GPL-3.0; no code taken): it edits the game's files for a seed, we change what his own AI
// asks for while the game runs.
//
// How: the wrap of the game's action request function (main+0xc08f0) sees every move his AI asks for. When an attack has
// ended by itself and the AI asks for something calm, that ask is turned into the combo's next move until the move has
// finished. In the opening its asks for an attack are answered "slot busy", which its node asks again. Only in the game
// that runs him, before the ask is recorded, so the copies play the same moves by the usual way. Every roll and choice is
// made before the move is asked for. The boss aim (coop_boss_game.cpp) turns him to the other player.
//
// The whole combo with its opening stays under the 8 s for which the server holds an attacking boss's owner: he plays a
// second part only once this game has seen how long his own takes, and only if it fits.
//
// Threads: the wrap (any game thread), the objects walk and the boss aim take one lock. No game code: tested in
// tests/lichii/combos_ganon_test.cpp.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "coop_boss_aim.h"
#include "coop_boss_one_at_a_time.h"

namespace CoopCombos {

// The game's action verbs (the enum named in coop_enemy_forms_kinds.h).
namespace verb {
inline constexpr std::int32_t kBasicAttack = 112;
inline constexpr std::int32_t kJumpAttack = 114;
inline constexpr std::int32_t kRushAttack = 116;
}  // namespace verb

inline constexpr int kStartTries = 10;   // a move the game does not take: the combo is dropped

struct Ask {
    std::int32_t verb = 0;
    bool attack = false;     // the verb's attributes
    bool reaction = false;   // Interrupt, or its death: never touched
};
struct Now {
    std::int32_t running = 0;    // the main slot's verb
    bool finished = false;       // and whether it has ended by itself
    std::int32_t brain = 0;
    std::uint64_t frame = 0;
};
struct Answer {
    enum class Do : std::uint8_t { pass, busy, play } what = Do::pass;
    std::int32_t verb = 0;     // play: this move in the ask's place
    bool start = false;        // from its start
    bool operator==(const Answer&) const = default;
};

}  // namespace CoopCombos

namespace CoopCombos::Ganon {

inline constexpr std::string_view kFirstHalf = "Enemy_DungeonBoss_Ganon";
inline constexpr std::string_view kSecondHalf = "Enemy_DungeonBoss_Ganon_SecondHalfBattle";
inline constexpr bool Is(std::string_view name) { return name == kFirstHalf || name == kSecondHalf; }
inline constexpr std::string_view kCutBack = "CutBack";   // the back swing: a variation of BasicAttack

namespace verb {
inline constexpr std::int32_t kTurn = 22;
inline constexpr std::int32_t kWait = 40;
inline constexpr std::int32_t kGetAngry = 41;   // the roar: only its animation, no hit
inline constexpr std::int32_t kSpinAttack = 117;
}  // namespace verb

// In frames of the walk (30 a second; they stand still while the game does). First guesses, for a play test to set.
inline constexpr std::uint64_t kHold = 30;       // the warning, once he has turned
inline constexpr std::uint64_t kTurnMost = 30;   // turning to the other player, at most
inline constexpr std::uint64_t kOpen = 60;       // the opening: he stands still
inline constexpr std::uint64_t kBetween = 600;   // from one combo's start to the next, and before the first
inline constexpr std::uint64_t kWhole = 235;     // the whole combo with its opening: under the server's 8 s attack hold
inline constexpr unsigned kChance = 50;          // percent, of an attack that could go on
inline constexpr float kReachM = 15.0f;          // the other player: this near and in front of him

enum class Kind : std::uint8_t { none, leap, blade, spin };
inline constexpr std::string_view KindName(Kind k) {
    return k == Kind::leap ? "roar and leap" : k == Kind::blade ? "returning blade" : k == Kind::spin ? "rush and spin" : "none";
}

struct May {
    bool any = false;        // two or more players, the option on, no ring, not his last round
    bool cut_back = false;   // his own ask for the back swing is known
    unsigned roll = 0;       // 0-99
};

class Fighter {
public:
    explicit Fighter(std::uint64_t frame = 0) : next_(frame + kBetween) {}

    Answer On(const Ask& ask, bool cut_back, const Now& now, const May& may) {
        if (ask.reaction) {
            Drop();
            armed_ = timing_ = false;
            return {};
        }
        if (phase_ != Phase::idle && now.brain != brain_) {
            Drop();   // a stun, a scene, a knock-down: the second part does not come late
            armed_ = false;
            return {};
        }
        switch (phase_) {
        case Phase::idle: return Idle(ask, cut_back, now, may);
        case Phase::roar:
        case Phase::turn:
        case Phase::hold:
        case Phase::second: return Go(ask, now);
        case Phase::opening:
            if (now.frame >= until_) {
                phase_ = Phase::idle;
                return Idle(ask, cut_back, now, may);
            }
            return Stand(ask, now);
        }
        return {};
    }

    // One attack to the server and to the choice of his target, to the opening's end: a new owner would not know of it.
    bool Running(std::uint64_t frame) const {
        return phase_ != Phase::idle && frame - began_ <= kWhole && (phase_ != Phase::opening || frame < until_);
    }
    // The second part goes at another player.
    bool AtOther(std::uint64_t frame) const {
        return kind_ == Kind::blade && phase_ != Phase::opening && Running(frame);
    }
    // The move that runs is the attack his AI asked for last (leap), or the back swing.
    bool Strikes() const { return phase_ == Phase::second; }
    Kind Last() const { return kind_; }
    unsigned Played() const { return played_; }
    bool Attacked() const { return attacked_; }

private:
    enum class Phase : std::uint8_t { idle, roar, turn, hold, second, opening };

    bool Free(Kind k, const Now& now, const May& may) const {
        return may.any && now.frame >= next_ && kind_ != k && may.roll < kChance;
    }
    // How long his own second part took last (its ask to its end; 0: not seen yet).
    std::uint64_t& Took(Kind k) { return took_[static_cast<std::size_t>(k)]; }
    // The second part and the opening after it still fit, `before` frames from now.
    bool Fits(Kind k, std::uint64_t began, std::uint64_t before, const Now& now) {
        return Took(k) != 0 && now.frame - began + before + Took(k) + kOpen <= kWhole;
    }
    void Time(const Now& now) {
        if (!timing_ || now.running != trigger_ || !now.finished) return;
        timing_ = false;
        const Kind k = trigger_ == CoopCombos::verb::kJumpAttack ? Kind::leap
                       : trigger_ == verb::kSpinAttack           ? Kind::spin
                       : was_cut_back_                           ? Kind::blade
                                                                 : Kind::none;
        if (k != Kind::none) Took(k) = now.frame - first_at_;
    }
    Answer Idle(const Ask& ask, bool cut_back, const Now& now, const May& may) {
        Time(now);
        if (ask.attack) {
            attacked_ = true;
            const bool fresh = !timing_ || now.running != ask.verb || cut_back != was_cut_back_;
            // The roar comes before the leap; not after a roar of his own (a seed's chain, his first move).
            if (fresh && ask.verb == CoopCombos::verb::kJumpAttack && now.running != ask.verb &&
                now.running != verb::kGetAngry && !judged_ && Free(Kind::leap, now, may) &&
                Fits(Kind::leap, now.frame, roar_took_, now)) {
                Begin(Kind::leap, now, now.frame);
                return Play(Phase::roar, verb::kGetAngry, now);
            }
            judged_ = ask.verb == CoopCombos::verb::kJumpAttack;   // (one roll for each leap)
            if (fresh) first_at_ = now.frame;
            armed_ = !cut_back;
            timing_ = true;
            was_cut_back_ = cut_back;
            trigger_ = ask.verb;
            brain_ = now.brain;
            return {};
        }
        judged_ = false;
        timing_ = timing_ && now.running == trigger_;
        if (!armed_ || now.running != trigger_ || !now.finished) {
            armed_ = armed_ && now.running == trigger_;
            return {};
        }
        armed_ = false;
        if (now.brain != brain_) return {};
        if (trigger_ == CoopCombos::verb::kBasicAttack && may.cut_back && Free(Kind::blade, now, may) &&
            Fits(Kind::blade, first_at_, kTurnMost + kHold, now)) {
            Begin(Kind::blade, now, first_at_);
            return Play(Phase::turn, verb::kTurn, now);
        }
        if (trigger_ == CoopCombos::verb::kRushAttack && Free(Kind::spin, now, may) &&
            Fits(Kind::spin, first_at_, kHold, now)) {
            Begin(Kind::spin, now, first_at_);
            return Play(Phase::hold, verb::kWait, now);
        }
        return {};
    }
    void Begin(Kind k, const Now& now, std::uint64_t began) {
        kind_ = k;
        began_ = began;
        brain_ = now.brain;
        next_ = now.frame + kBetween;
        armed_ = judged_ = timing_ = false;
        ++played_;
    }
    Answer Play(Phase p, std::int32_t v, const Now& now) {
        phase_ = p;
        move_ = v;
        since_ = now.frame;
        starting_ = true;
        tries_ = 1;
        return {Answer::Do::play, v, true};
    }
    Answer Go(const Ask& ask, const Now& now) {
        if (now.frame - began_ > kWhole) {
            Drop();   // a move that does not end: his AI goes on by itself
            return {};
        }
        if (starting_) {
            if (now.running == move_ && !now.finished) {
                starting_ = false;
                since_ = now.frame;
            } else if (++tries_ > kStartTries) {
                if (phase_ == Phase::turn) return Play(Phase::hold, verb::kWait, now);   // (the back swing turns too)
                Drop();
                return {};
            } else {
                return {Answer::Do::play, move_, true};
            }
        }
        if (now.running != move_) {
            Drop();   // something else took its place
            return {};
        }
        const std::uint64_t ran = now.frame - since_;
        switch (phase_) {
        case Phase::roar:
            if (now.finished) {
                roar_took_ = now.frame - began_;
                if (!Fits(kind_, began_, 0, now)) return Open(ask, now);
                return Play(Phase::second, CoopCombos::verb::kJumpAttack, now);
            }
            break;
        case Phase::turn:
            if (now.finished || ran >= kTurnMost) return Play(Phase::hold, verb::kWait, now);
            break;
        case Phase::hold:
            if (ran >= kHold) {
                if (!Fits(kind_, began_, 0, now)) return Open(ask, now);
                return Play(Phase::second, kind_ == Kind::blade ? CoopCombos::verb::kBasicAttack : verb::kSpinAttack, now);
            }
            if (now.finished) return {Answer::Do::play, move_, true};   // (his Wait has a time of its own)
            break;
        default:
            if (now.finished) return Open(ask, now);
            break;
        }
        return {Answer::Do::play, move_, false};
    }
    Answer Open(const Ask& ask, const Now& now) {
        phase_ = Phase::opening;
        until_ = std::min(now.frame + kOpen, began_ + kWhole);
        return Stand(ask, now);
    }
    // He stands: his Wait for whatever he asks; once it runs, an attack waits for the opening's end.
    static Answer Stand(const Ask& ask, const Now& now) {
        const bool stands = now.running == verb::kWait && !now.finished;
        if (stands && ask.attack) return {Answer::Do::busy};
        return {Answer::Do::play, verb::kWait, !stands};
    }
    void Drop() { phase_ = Phase::idle; }

    Phase phase_ = Phase::idle;
    Kind kind_ = Kind::none;   // the last one: never twice in a row
    std::int32_t trigger_ = 0, move_ = 0, brain_ = 0;
    bool armed_ = false, judged_ = false, starting_ = false, attacked_ = false;
    bool timing_ = false, was_cut_back_ = false;   // his own attack `trigger_` runs since `first_at_`
    std::array<std::uint64_t, 4> took_{};          // by Kind
    std::uint64_t roar_took_ = 0;
    int tries_ = 0;
    unsigned played_ = 0;
    std::uint64_t first_at_ = 0, began_ = 0, since_ = 0, until_ = 0, next_ = 0;
};

// Whom the second part goes at: the nearest player but the one he is after, near enough and in front of him. Nobody:
// none, he stays with the one he has. `facing`: the way he looks, on the ground (x, z).
inline std::optional<std::uint8_t> Other(std::span<const CoopBossAim::Candidate> players, std::optional<std::uint8_t> now_at,
                                         const coop::protocol::Vec3& boss, std::array<float, 2> facing) {
    std::optional<std::uint8_t> best;
    float best_m = kReachM;
    for (const auto& c : players) {
        const float dx = c.at[0] - boss[0], dz = c.at[2] - boss[2], metres = std::hypot(dx, dz);
        if (!c.ok || c.player == now_at || metres > best_m || dx * facing[0] + dz * facing[1] <= 0.0f) continue;
        best = c.player;
        best_m = metres;
    }
    return best;
}

class Table {
public:
    using Request = std::array<std::uint8_t, 0x60>;
    struct Here {
        std::uint64_t bsa = 0, actor = 0, id = 0;
        unsigned players = 1;       // of his fight; 1: the option is off
        bool last_round = false;    // both hands broken, or not known
    };
    struct Result {
        Answer answer{};
        Request own{};              // his own ask for the attack that is played, with his move's variation
        bool has_own = false;
        std::optional<coop::protocol::Vec3> at{};   // where the one he goes at is
    };

    bool Any() const { return count_.load(std::memory_order_acquire) != 0; }

    bool Has(std::uint64_t bsa) const {
        if (!Any()) return false;
        std::lock_guard lock(mutex_);
        return entries_.contains(bsa);
    }

    // The walk's, once a frame. One new here (made, or handed over to us) starts with the rest: no combo goes on.
    void Set(std::span<const Here> here) {
        std::lock_guard lock(mutex_);
        ++frame_;
        std::map<std::uint64_t, Entry> next;
        for (const Here& h : here) {
            if (h.bsa == 0) continue;
            const auto old = entries_.find(h.bsa);
            Entry e = old != entries_.end() && old->second.here.id == h.id ? old->second : Entry{h, Fighter(frame_)};
            e.here = h;
            next.insert_or_assign(h.bsa, e);
        }
        entries_ = std::move(next);
        count_.store(entries_.size(), std::memory_order_release);
        Tell();
    }

    // `variation` of an attack asked by name; `readable`: a stored ask's variation can still be read as kCutBack.
    template <typename Readable>
    Result On(std::uint64_t bsa, const Ask& ask, std::string_view variation, Now now, const Request& request,
              Readable&& readable) {
        std::lock_guard lock(mutex_);
        const auto found = entries_.find(bsa);
        if (found == entries_.end()) return {};
        Entry& e = found->second;
        now.frame = frame_;
        const bool cut_back = ask.verb == CoopCombos::verb::kBasicAttack && variation == kCutBack;
        May may;
        may.any = e.here.players >= 2 && !e.here.last_round && !CoopBossOneAtATime::ring_up.load();
        may.cut_back = e.cut_back && readable(*e.cut_back);
        may.roll = Random() % 100;
        const unsigned before = e.fighter.Played();
        Result r;
        r.answer = e.fighter.On(ask, cut_back, now, may);
        if (e.fighter.Played() != before) {
            e.other.reset();
            e.chosen = false;
            if (e.fighter.Last() == Kind::leap) e.leap = request;
        }
        if (cut_back && r.answer.what == Answer::Do::pass) e.cut_back = request;
        if (r.answer.what == Answer::Do::play && e.fighter.Strikes()) {
            const auto& own = e.fighter.Last() == Kind::leap ? e.leap : e.cut_back;
            if (e.fighter.Last() != Kind::spin && own) {
                r.own = *own;
                r.has_own = true;
                r.at = e.at;
            }
        }
        Tell();
        return r;
    }

    // The boss aim's, once a frame: whom he goes at instead of its own pick. Chosen once, when he begins to turn.
    std::optional<std::uint8_t> Aim(std::uint64_t actor, std::span<const CoopBossAim::Candidate> players,
                                    std::optional<std::uint8_t> now_at, const coop::protocol::Vec3& boss,
                                    std::array<float, 2> facing) {
        std::lock_guard lock(mutex_);
        for (auto& [bsa, e] : entries_) {
            if (e.here.actor != actor) continue;
            const bool other = e.fighter.AtOther(frame_);
            if (other && !e.chosen) {
                e.other = Other(players, now_at, boss, facing);
                e.chosen = true;
            }
            const auto goes_at = other && e.other ? e.other : now_at;
            e.at.reset();
            for (const auto& c : players) {
                if (c.ok && goes_at == c.player) e.at = c.at;
            }
            return other && e.at ? e.other : std::nullopt;
        }
        return std::nullopt;
    }

    bool Running(std::uint64_t bsa) const {
        if (!Any()) return false;
        std::lock_guard lock(mutex_);
        const auto e = entries_.find(bsa);
        return e != entries_.end() && e->second.fighter.Running(frame_);
    }
    // The fight's first attack, its combos so far and the last one's kind.
    struct Said {
        bool attacked = false;
        unsigned played = 0;
        Kind kind = Kind::none;
    };
    Said Of(std::uint64_t bsa) const {
        std::lock_guard lock(mutex_);
        const auto e = entries_.find(bsa);
        if (e == entries_.end()) return {};
        return {e->second.fighter.Attacked(), e->second.fighter.Played(), e->second.fighter.Last()};
    }

private:
    struct Entry {
        Here here;
        Fighter fighter;
        std::optional<Request> leap{}, cut_back{};
        std::optional<std::uint8_t> other{};
        bool chosen = false;
        std::optional<coop::protocol::Vec3> at{};
    };
    void Tell() const {
        bool busy = false;
        for (const auto& [bsa, e] : entries_) busy = busy || e.fighter.Running(frame_);
        CoopBossOneAtATime::combo_up.store(busy);
    }
    unsigned Random() {
        random_ ^= random_ << 13;
        random_ ^= random_ >> 17;
        random_ ^= random_ << 5;
        return random_ >> 8;
    }
    mutable std::mutex mutex_;
    std::map<std::uint64_t, Entry> entries_;
    std::atomic<std::size_t> count_{0};
    std::uint64_t frame_ = 0;
    std::uint32_t random_ = 0x2545f491;
};

inline Table& TheTable() {
    static Table table;
    return table;
}

}  // namespace CoopCombos::Ganon
