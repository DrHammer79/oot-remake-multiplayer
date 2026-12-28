// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fire and ice rings in boss fights (docs/boss-multiplayer.md, "Fire rings"): a multiplayer change of the fights, on only where
// CoopEnhance says so. The game that owns the boss picks the moment and a player's place; every game runs the same ring
// from BOSS_RING, judges its own Link, and a touch that counts hurts everyone who is up, once a ring. It counts while the boss is
// quiet and while he attacks. In an opening, and a second after, none does, so nobody pays for running in to hit him: the
// game that leads the fight has the last word on it.
//
// Pure: the bosses' calm moments and the ring's course. Tests: tests/lichii/boss_rings_test.cpp. The game side:
// coop_boss_rings_game.h.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "coop/protocol/messages.hpp"
#include "coop_boss_watch.h"
#include "coop_enhance.h"

namespace CoopBossRings {

using Vec3 = coop::protocol::Vec3;
using Kind = coop::protocol::BossRingKind;

inline constexpr std::uint64_t kWarnUs = 1'500'000;      // the warning: hurts nobody
inline constexpr std::uint64_t kGraceUs = 300'000;       // burning, not judged yet (the flames may show a little late)
// A game that does not lead shows the fire this much later: a call-off sent at the end of the warning is there first.
// Under kGraceUs, so the touch is judged at the same time in every game.
inline constexpr std::uint64_t kFollowUs = 200'000;
inline constexpr std::uint64_t kBurnUs = 4'500'000;
inline constexpr std::uint64_t kOutUs = 1'000'000;       // the flames going out; a touch told late still counts
inline constexpr std::uint64_t kCalmUs = 500'000;        // calm this long before a ring
inline constexpr std::uint64_t kFirstUs = 12'000'000;    // of the fight, before its first ring
inline constexpr std::uint64_t kPauseUs = 15'000'000;    // between two rings
inline constexpr std::uint64_t kAfterFreeUs = 1'000'000; // an opening over this long before a touch counts
inline constexpr std::uint64_t kAskAgainUs = 250'000;    // a touch asked for and not counted is asked for again
inline constexpr std::uint64_t kAfterCancelUs = 5'000'000;
inline constexpr std::uint64_t kTurnWaitUs = 5'000'000;     // calm time the other kind's game gets for its turn
inline constexpr std::uint64_t kSteadyUs = 300'000;      // a player at one height this long stands on the ground
inline constexpr float kSteadyM = 0.1f;
// The touch, a little inside the drawn flames or ice (Twinrova_Bullet_FireField and _IceField: their sensor is 5 m; the
// lane measures them).
inline constexpr float kRadiusM = 4.0f;
inline constexpr float kHeightM = 1.0f;
// The sisters' own ice or fire on the floor hides our warning (#578): no ring starts with its middle this near one (twice
// kRadiusM: nearer, the two circles overlap).
inline constexpr float kCoverM = 8.0f;
// Calm time a ring waits for such floors to go; then it starts over one, so rings never stop while floors keep coming.
inline constexpr std::uint64_t kFieldWaitUs = 8'000'000;

// Quarter hearts a touch takes in the fight of BOSS_SCENE's boss index; 0: a fight without rings.
std::int32_t QuartersOf(std::uint8_t boss);

// What a boss does, by its animation: calm (a ring may start), busy (an attack or another move of his: none starts),
// opening (he is down, stunned, hurt or waits to be hit) or unknown (not known here). A ring that runs goes on in all of
// them. Of several bodies the last in this order says it.
enum class Mood : std::uint8_t { calm, busy, opening, unknown };
constexpr bool Costs(Mood mood) { return mood == Mood::calm || mood == Mood::busy; }   // a touch then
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
    Mood mood = Mood::unknown;
    bool living = false; // one of them is in the fight
    bool lead = false;   // this game calls a ring off (it owns the first living body: one game, also after a hand-over)
    Source fire, ice;    // who places which kind: the sisters may belong to two games
    const Source& of(Kind kind) const { return kind == Kind::ice ? ice : fire; }
};
// What made the mood, for the log and for the end of a ring by a cutscene.
struct Cause {
    std::string actor;
    std::string animation;
    bool listed = false;      // an animation known here
    bool attacking = false;
    bool event = false;       // any of them is in an event
};
Judged Judge(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies,
             Cause* cause = nullptr);

// Whether the fight our game asked CoopEnhance for is still the same one. A wipe and Try Again stay in the scene, so the
// scene does not say it: the next try is a new fight and asks anew.
class Attempt {
public:
    // A walk of the bosses (for Ganon, who has no boss room). A body that is another actor than before, or back after
    // kGoneUs unseen, is a new try; his second half's first body is not.
    void Walk(std::span<const CoopBossWatch::Read> reads, std::span<const std::string_view> bodies, std::uint64_t now_us);
    void Asked(const CoopEnhance::Key& key, std::uint32_t visit);
    // The fight that is over: our Link's visit to the boss room ended (CoopBoss::Visits), or a new try of Ganon. Once.
    std::optional<CoopEnhance::Key> Over(std::uint32_t visit);

private:
    static constexpr std::uint64_t kGoneUs = 1'000'000;
    struct Seen {
        std::uint64_t key = 0;
        std::uint64_t at_us = 0;
    };
    std::map<std::string, Seen, std::less<>> seen_;
    bool again_ = false;
    std::optional<CoopEnhance::Key> asked_;
    std::uint32_t visit_ = 0;
};

struct Target {
    std::uint8_t player = 0;
    Vec3 at{};
};

struct In {
    std::uint64_t now_us = 0;
    std::optional<std::uint8_t> boss;   // the fight our Link is in (nothing: none, every ring is forgotten)
    bool on = false;                    // CoopEnhance: this fight has the multiplayer changes
    Judged judged;
    bool cutscene = false;              // ours, or the boss's: a ring ends
    bool may_be_hurt = false;           // our Link is up and in no cutscene
    bool shown = false;                 // our game can show a ring: one nobody sees is neither started nor judged
    bool seen = false;                  // the ring's burn runs in our game now (not its warning): else it never hurts our Link
    std::optional<Vec3> ours;
    std::vector<Target> targets;        // the players a ring may be put at (up, in the room)
    std::vector<Vec3> fields;           // the sisters' ice and fire on the floor now (CoopBossFields)
};

// Heroes vs Villains: a Villain has no part in the rings. None is put at them, and our Link, a Villain's, is not hurt by
// one and so never asks for a touch. `self`: our player number; `villain`: whether another player is one.
template <class IsVillain>
void LeaveOutVillains(In& in, std::uint8_t self, bool we_are, IsVillain villain) {
    if (we_are) in.may_be_hurt = false;
    std::erase_if(in.targets, [&](const Target& t) { return t.player == self ? we_are : villain(t.player); });
}

// What is shown at the ring's place: one key of the effect at a time.
enum class Look : std::uint8_t { none, warning, burning, going_out };

struct Out {
    std::vector<coop::protocol::BossRing> send;
    std::int32_t hurt_quarters = 0;     // our Link is hurt now
    bool field_wait = false;            // a ring begins to wait for the floors to go
    std::optional<std::uint64_t> waited_us;   // the ring placed now waited this much calm time
    bool over_field = false;            // and starts over one all the same: the wait's limit
    std::size_t passed_over = 0;        // the ring placed now passes over this many players in the floors
    bool touch_was_kept = false;        // a touch told before our ring burned counts now
};

class Rings {
public:
    void Take(const coop::protocol::BossRing& m, std::uint64_t now_us);
    Out Step(const In& in);
    void Clear();   // the connection went
    Look look() const { return look_; }
    Vec3 at() const { return ring_ ? ring_->at : Vec3{}; }
    std::uint32_t id() const { return ring_ ? ring_->id : 0; }
    // No opening now, nor just before: a touch counts.
    bool touch_counts(std::uint64_t now_us) const { return costs_since_ && now_us - *costs_since_ >= kAfterFreeUs; }
    Kind kind() const { return ring_ ? ring_->kind : Kind::fire; }

private:
    struct Ring {
        std::uint32_t id = 0;
        Kind kind = Kind::fire;
        Vec3 at{};
        std::uint64_t start_us = 0;
        std::optional<std::uint64_t> out_us;   // it goes (or went) out then
        bool cancelled = false;                // called off (a cutscene, the option off, its sender gone)
        bool touched = false;
        bool kept = false;                 // told before ours burned
        bool asked = false;                    // another game asked for a touch since our last step
        std::optional<std::uint64_t> we_asked_us;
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
    std::uint64_t field_wait_us_ = 0;          // calm time the next ring has waited for the sisters' floors
    std::optional<std::uint64_t> calm_since_;
    std::optional<std::uint64_t> costs_since_; // no opening since then
    std::map<std::uint8_t, Height> heights_;
};

}  // namespace CoopBossRings
