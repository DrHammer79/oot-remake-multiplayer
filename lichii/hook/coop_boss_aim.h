// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// design-boss-target-steer-0142 phase 1 (Gohma): who a steered boss goes at, and the hits it landed on another player's
// real-Player copy in its owner's game. Pure rules (tests/lichii/boss_aim_test.cpp); the hook (coop_boss_game.cpp
// AimFrame) reads the places and puts the chosen body in the boss's Target slot 0 through the game's own
// ActorLink::Set; the object walk (coop_objects_sync.cpp) carries the pick and the hits in the boss's samples
// (ObjectComponent::aim), and the hit player's own game takes each hit on its own Link (CoopObjects::HurtOurLink).
// One decision maker: only the boss OWNER's game picks; a copy's game only shows the same pick (its copy boss faces
// that player) and takes the hits aimed at its own Link. No session (Solo): nothing here is called.

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopBossAim {

// The nearest rule's hysteresis: the boss keeps its player until another is this much nearer (design phase 1).
inline constexpr float kHysteresisM = 2.0f;
// A player farther from the boss than this is not in its fight (outside the boss's area: never chosen). Guess
// (logged): every boss room of the eight dungeons fits in it.
inline constexpr float kAreaM = 40.0f;
// How long one hit rides the boss's samples (they may be lost; the receiver takes each seq once), as row 230's.
inline constexpr std::uint64_t kHitShowUs = 1'500'000;

// A Target slot's ActorLink sits at slot + 0x08 (record +0x10, generation +0x18: CoopBossWatch::aim_addr). The game's
// own write of an actor into an ActorLink is ActorLink::Set main+0x2bc440 (link, actor, u16 0), as our lock-on's
// (coop_pvp_native.h kActorLinkSet; it stores [actor+0x1b0] and [actor+0x18] and lets the old actor go first).
inline constexpr std::uint64_t kSlotLink = 0x08;
inline constexpr std::uint64_t kActorLinkSet = 0x2bc440;
inline constexpr std::uint64_t kActorPosition = 0x31c;  // 3 x f32 (coop_boss_shots.h)
// The most Sets per boss per second: the game's own node may write slot 0 again (N3); we put ours back at most this
// often and say how often we had to.
inline constexpr std::uint32_t kSetsPerSecond = 4;
// Phase 2: the player who last hit the boss is gone at for this long (design: "last hitter for 4 s").
inline constexpr std::uint64_t kHitterUs = 4'000'000;

// The bosses in kSteeredBosses (their N4 rows are clean, docs/boss-multiplayer.md "Boss target steer"). The server's
// no-turn row (server/boss_turns.hpp TurnRule::steered) names the same bosses.
bool Steered(std::string_view actor);
// The bosses steered so far (one added per phase 3 commit, each a clean N4 row).
inline constexpr std::string_view kSteeredBosses[] = {
    // Phase 3. N4 clean: QueryPerceptionFilterConditionIsPlayerInteracted is his bomb pick, not his target; his
    // roll corner stays in slot 1.
    "Enemy_DungeonBoss_Dodongo",
    "Enemy_DungeonBoss_Barinade",  // N4 clean; her parts with owners of their own keep their own targets
    "Enemy_DungeonBoss_Volvagia",  // N4 clean (event only)
    // N4 clean (none by name). His second half is a plain part of his group (the server reads his row) but fights
    // as its own body with its own Target slot: steered where this game's walk names it (guess, logged).
    "Enemy_DungeonBoss_Ganon",
    "Enemy_DungeonBoss_Ganon_SecondHalfBattle",
    "Enemy_DungeonBoss_Gohma",  // phase 1; N4 clean (only her event's OneShotSetOwnAsInstrumentPlayer)
};

// One player who may be gone at. player 0 = our own Link (the owner's), else the other player's number.
struct Candidate {
    std::uint8_t player = 0;
    coop::protocol::Vec3 at{};
    bool ok = false;  // shown as a real-Player copy (not parked, not a pack look), not downed
};
// Phase 2: what the owner's game knows of the boss this frame besides places (Board::MoodOf).
struct Mood {
    std::optional<std::uint8_t> hitter;  // who hit it within kHitterUs (0 = our Link)
    bool stunned = false;                // its own stun animation plays (IsStunFor): the nearest, not the hitter
};
enum class Why : std::uint8_t { nearest, hitter, stunned };
struct Pick {
    std::uint8_t player = 0;
    float metres = 0.0f;
    bool changed = false;  // another player than the frame before (or the first pick)
    Why why = Why::nearest;
};
std::string_view WhyName(Why why);

// The owner's rule, per boss: the nearest player in the area, kept until another is kHysteresisM nearer.
class Policy {
public:
    // Phase 2: stunned -> the nearest; else a hitter who may be chosen (ok, in the area) -> the hitter; else the
    // nearest with hysteresis. Ball returner (Phantom Ganon, Ganondorf): not built, both bosses' N4 rows are open.
    std::optional<Pick> Choose(std::uint64_t boss, const coop::protocol::Vec3& boss_at,
                               std::span<const Candidate> candidates, const Mood& mood = {});
    void Keep(std::span<const std::uint64_t> bosses);  // bosses not listed are forgotten
    void Forget() { current_.clear(); }

private:
    std::map<std::uint64_t, std::uint8_t> current_;
};

float Distance(const coop::protocol::Vec3& a, const coop::protocol::Vec3& b);

// The owner's picks and hits (calc thread) for the object walk's samples, and the copy side's received picks and
// hits for our Link (the walk's Apply). One mutex.
class Board {
public:
    struct Given {
        std::uint32_t seq = 0;
        std::int32_t quarters = 0;
        coop::protocol::Vec3 at{};
        coop::protocol::Vec3 from{};  // the boss's place in the owner's game
    };
    // Owner side. player 0 = our own Link (sent as our number, SetSelf).
    void SetSelf(std::uint8_t self);
    std::uint8_t Self() const;
    void Own(std::uint64_t boss, std::optional<std::uint8_t> player);
    std::uint32_t Hit(std::uint64_t boss, std::uint8_t player, std::int32_t quarters, const coop::protocol::Vec3& at,
                      std::uint64_t now_us);
    // The component for the boss's next sample (none: not steered); fresh: another pick or hit than the last asked
    // (the walk then sends at once).
    std::optional<coop::protocol::BossAim> Out(std::uint64_t boss, std::uint64_t now_us, bool* fresh);
    void KeepOwned(std::span<const std::uint64_t> bosses);
    // Phase 2 (owner side, the object walk): a hit on our boss by a player (0 = our Link), and its stun now.
    void HitBy(std::uint64_t boss, std::uint8_t player, std::uint64_t now_us);
    void Stunned(std::uint64_t boss, bool stunned);
    Mood MoodOf(std::uint64_t boss, std::uint64_t now_us) const;
    // Copy side: the owner's component on the sample of our copy at `copy`. Hits for `self` not taken yet are kept for
    // TakeOurs; the pick is kept for AimedAt.
    // `owner`: the player whose sample carried it (its seqs are that game's own: another owner starts the count anew).
    void In(std::uint64_t copy, const coop::protocol::BossAim& aim, std::uint8_t self, const coop::protocol::Vec3& from,
            std::uint8_t owner = 0);
    std::optional<std::uint8_t> AimedAt(std::uint64_t copy) const;  // a player's number (ours too)
    std::vector<Given> TakeOurs();
    void Forget();

private:
    struct Owned {
        std::optional<std::uint8_t> player;
        std::uint32_t seq = 0;
        std::vector<std::pair<std::uint64_t, coop::protocol::BossAimHit>> hits;  // (sent until, hit)
        std::uint64_t sent_key = 0;
    };
    struct Copy {
        std::uint8_t player = 0;
        std::uint32_t seq_in = 0;
        std::uint8_t owner = 0;  // whose seqs seq_in counts
    };
    mutable std::mutex mutex_;
    std::uint8_t self_ = 0;
    std::map<std::uint64_t, Owned> owned_;
    std::map<std::uint64_t, Copy> copies_;
    struct Marks {
        std::uint8_t hitter = 0;
        std::uint64_t hit_at = 0;  // 0: no hit
        bool stunned = false;
    };
    std::map<std::uint64_t, Marks> marks_;
    std::vector<Given> ours_;
    // Hit seqs rise across every boss and never restart in this game (an Owned entry is dropped whenever its boss
    // leaves the frame's reads, and a fresh count from 1 would be taken as old by the copies).
    std::uint32_t next_seq_ = 0;
};
Board& TheBoard();

}  // namespace CoopBossAim
