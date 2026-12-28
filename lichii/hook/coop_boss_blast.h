// SPDX-License-Identifier: GPL-3.0-or-later
// twinrova-everyone, the fused Twinrova: she stays up until enough players have landed a Mirror Shield blast. Half of
// the players who count (rounded up) in each round, every one of them in the last (she gets up with kLastLife or less).
// Counting and rules only: the owner's game tells it who landed a blast and asks it whether the fall is held.
// Players are numbers from 1; a set of them is a mask, bit n - 1: player n. `eligible`: up in her room and owning the
// Mirror Shield (CoopBossShield::Table::Owners). Who went down, left or has no shield is not waited for; a blast they
// landed before stays counted towards the half.
// A blast counts only for a player whose own shield shot just before (Fired): the other game's replay of a hit comes
// back as that game's own (NEXT440), and its player shot nothing.
#ifndef COOP_BOSS_BLAST_H
#define COOP_BOSS_BLAST_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_boss_group.h"

namespace CoopBossBlast {

inline constexpr std::int32_t kLastLife = 14;  // one down takes up to 14 of her 48
// Enough have landed and she still stands this long: the owner asks for the fall itself (the last missing player left,
// or the completing blast did not bring her down).
inline constexpr std::uint64_t kFallGraceMs = 2'000;
inline constexpr std::uint64_t kFiredMs = 4'000;  // a shot lands within this of its shield's shoot

inline constexpr unsigned kTypeBeam = 12;  // the game's DamageType

class Round {
public:
    struct Look {
        std::uint64_t actor = 0;
        std::int32_t life = 0;
        std::int32_t max = 0;
        bool down = false;  // she plays a Down_ animation
        bool ours = false;
        bool on = false;    // this fight has the multiplayer changes
        std::uint16_t eligible = 0;
        std::uint8_t self = 0;  // our player number
        bool stopped = false;   // our game is paused or plays an event
        std::uint16_t paused = 0;  // owners who only have a menu up: whoever counted goes on counting
        std::string who{};         // for the log: why each player counts or not (CoopBossShield::Table::Why)
    };
    // The object walk, each time, in every game.
    void See(const Look& look, std::uint64_t now_ms);
    // `player`'s Mirror Shield shot (0: our own shield).
    void Fired(std::uint8_t player, std::uint64_t now_ms);
    // A hit that took life came as `player`'s (the owner's game). It counts when their shield just shot. One count per
    // player and round; none while she is down.
    void Blast(std::uint8_t player, std::uint64_t now_ms);
    // A hit of `player` on her, by its record's damage type mask: a beam is their blast, also when it takes no life
    // (the hit on her guard; the life comes later, from a hit by nobody that only her fall makes).
    void Hit(std::uint8_t player, std::uint32_t types, std::uint64_t now_ms) {
        if ((types >> kTypeBeam & 1u) != 0) Blast(player, now_ms);
    }
    // In a counted fight and not down: a stored blast that is not paid now was held.
    bool Up() const;
    // The fall (verb 139) is held back: too few have landed a blast, and no shot in the air completes the count.
    bool Held(std::uint64_t now_ms) const;
    // The game asked for her fall (the owner's game): Held, and then the 90 s clock starts.
    bool HoldFall(std::uint64_t now_ms);
    // Her Life step with `hurt` > 0 (the owner's game, our own blast is counted here): what it may take from her `life`
    // while she stands: nothing while held, else never her last.
    std::int32_t Step(std::int32_t life, std::int32_t hurt, std::uint64_t now_ms);
    // Our boss whose Life step Step guards; 0: none.
    std::uint64_t Guarded() const;
    // The owner asks for the fall now (true once per kFallGraceMs).
    bool TakeFall(std::uint64_t now_ms);

    std::optional<coop::protocol::BossGroup> Out() const;  // component 52
    void In(const coop::protocol::BossGroup& in);          // the owner's newest, for our copy
    std::vector<std::string> TakeLines();                  // banner notices
    std::vector<std::string> TakeLog();                    // log lines
    void Forget();

private:
    bool Met() const;  // the count is full (also with nobody or one player who counts)
    bool HeldLocked(std::uint64_t now_ms) const;
    bool FiredLately(std::size_t index, std::uint64_t now_ms) const;
    void BlastLocked(std::uint8_t player, std::uint64_t now_ms);
    void Say();
    mutable std::mutex mutex_;
    std::uint64_t actor_ = 0;
    std::uint16_t eligible_ = 0;
    std::uint16_t done_ = 0;
    std::array<std::uint64_t, 17> fired_{};  // when [player]'s shield last shot, [0] ours; 0: none unused
    std::uint8_t self_ = 0;
    std::uint8_t round_ = 1;  // component 52 `opening`
    bool last_ = false;
    bool down_ = false;
    bool ours_ = false;
    bool on_ = false;
    bool tried_ = false;  // a blast has landed this round, counted or held
    CoopBossGroup::IdleClock idle_;
    bool log_on_ = false;
    std::string who_;
    std::uint32_t who_lines_ = 0;
    std::uint64_t met_ms_ = 0;  // since when she stands with the count full (0: not)
    std::uint32_t said_ = 0;
    std::vector<std::string> lines_;
    std::vector<std::string> log_;
};

Round& TheRound();

// What one hit of `sum` may take under several limits: the smallest, so her life is raised once and never past it.
inline std::int32_t OneLimit(std::int32_t sum, std::optional<std::int32_t> a, std::optional<std::int32_t> b) {
    std::int32_t out = sum;
    if (a && *a < out) out = *a;
    if (b && *b < out) out = *b;
    return out;
}

}  // namespace CoopBossBlast

#endif
