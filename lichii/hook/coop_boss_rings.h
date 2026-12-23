// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fire and ice rings in boss fights (docs/boss-multiplayer.md, "Fire rings"): a multiplayer change of the fights, on only where
// CoopEnhance says so. The game that owns the boss picks the moment and a player's place; every game runs the same ring
// from BOSS_RING, judges its own Link, and a touch hurts everyone who is up, once a ring.
//
// Pure: the bosses' calm moments and the ring's course. Tests: tests/lichii/boss_rings_test.cpp. The game side:
// coop_boss_rings_game.h.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_boss_watch.h"

namespace CoopBossRings {

using Vec3 = coop::protocol::Vec3;
using Kind = coop::protocol::BossRingKind;

inline constexpr std::uint64_t kWarnUs = 1'500'000;      // the warning: hurts nobody
inline constexpr std::uint64_t kGraceUs = 300'000;       // burning, not judged yet (the flames may show a little late)
inline constexpr std::uint64_t kBurnUs = 4'500'000;
inline constexpr std::uint64_t kOutUs = 1'000'000;       // the flames going out; a touch told late still counts
inline constexpr std::uint64_t kCalmUs = 500'000;        // calm this long before a ring
inline constexpr std::uint64_t kFirstUs = 12'000'000;    // of the fight, before its first ring
inline constexpr std::uint64_t kPauseUs = 15'000'000;    // between two rings
inline constexpr std::uint64_t kAfterCancelUs = 5'000'000;
inline constexpr std::uint64_t kTurnWaitUs = 5'000'000;     // calm time the other kind's game gets for its turn
inline constexpr std::uint64_t kSteadyUs = 300'000;      // a player at one height this long stands on the ground
inline constexpr float kSteadyM = 0.1f;
// The touch, a little inside the drawn flames or ice (Twinrova_Bullet_FireField and _IceField: their sensor is 5 m; the
// lane measures them).
inline constexpr float kRadiusM = 4.0f;
inline constexpr float kHeightM = 1.0f;

// Quarter hearts a touch takes in the fight of BOSS_SCENE's boss index; 0: a fight without rings.
std::int32_t QuartersOf(std::uint8_t boss);

// What a boss does, by its animation: calm (a ring may start), between (none starts, one running goes on), busy (an
// attack, an opening, anything not known here: a running ring goes out).
enum class Mood : std::uint8_t { calm, between, busy };
Mood MoodOf(std::string_view actor, std::string_view animation);

// The kinds of ring a boss sends: Koume fire, Kotake ice, the joined Twinrova both, every other boss fire.
bool Sends(std::string_view actor, Kind kind);

// One kind of ring in the fight now.
struct Source {
    bool living = false; // a living body sends it
    bool ours = false;   // this game places it (it owns the first such body)
};

// The fight's bosses as this game reads them.
struct Judged {
    Mood mood = Mood::busy;
    bool living = false; // one of them is in the fight
    bool lead = false;   // this game calls a ring off (it owns the first living body: one game, also after a hand-over)
    Source fire, ice;    // who places which kind: the sisters may belong to two games
    const Source& of(Kind kind) const { return kind == Kind::ice ? ice : fire; }
};
Judged Judge(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies);

struct Target {
    std::uint8_t player = 0;
    Vec3 at{};
};

struct In {
    std::uint64_t now_us = 0;
    std::optional<std::uint8_t> boss;   // the fight our Link is in (nothing: none, every ring is forgotten)
    bool on = false;                    // CoopEnhance: this fight has the multiplayer changes
    Judged judged;
    bool may_be_hurt = false;           // our Link is up and in no cutscene
    bool shown = false;                 // our game can show a ring: one nobody sees is neither started nor judged
    std::optional<Vec3> ours;
    std::vector<Target> targets;        // the players a ring may be put at (up, in the room)
};

// What is shown at the ring's place: one key of the effect at a time.
enum class Look : std::uint8_t { none, warning, burning, going_out };

struct Out {
    std::vector<coop::protocol::BossRing> send;
    std::int32_t hurt_quarters = 0;     // our Link is hurt now
};

class Rings {
public:
    void Take(const coop::protocol::BossRing& m, std::uint64_t now_us);
    Out Step(const In& in);
    void Clear();   // the connection went
    Look look() const { return look_; }
    Vec3 at() const { return ring_ ? ring_->at : Vec3{}; }
    std::uint32_t id() const { return ring_ ? ring_->id : 0; }
    Kind kind() const { return ring_ ? ring_->kind : Kind::fire; }

private:
    struct Ring {
        std::uint32_t id = 0;
        Kind kind = Kind::fire;
        Vec3 at{};
        std::uint64_t start_us = 0;
        std::optional<std::uint64_t> out_us;   // it goes (or went) out then
        bool cancelled = false;                // by the boss's next attack
        bool touched = false;
        bool settled = false;                  // our Link's part is done: hurt, or not to be hurt
    };
    struct Height {
        float y = 0.0f;
        std::uint64_t since_us = 0;
    };
    void Start(std::uint32_t id, Kind kind, const Vec3& at, std::uint64_t now_us);
    void GoOut(std::uint64_t now_us, bool cancelled);

    std::optional<std::uint8_t> boss_;
    std::optional<Ring> ring_;
    Look look_ = Look::none;
    Kind turn_ = Kind::fire;                   // the next ring's, where both can come: the other than the last one's
    std::uint64_t next_us_ = 0;                // no ring before
    std::uint64_t step_us_ = 0;                // the last step
    std::uint64_t waited_us_ = 0;              // calm time since then in which the turn's ring could have come
    std::optional<std::uint64_t> calm_since_;
    std::map<std::uint8_t, Height> heights_;
};

}  // namespace CoopBossRings
