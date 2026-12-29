// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fire and ice rings in boss fights (docs/boss-multiplayer.md, "Fire rings"): a multiplayer change of the fights, on only where
// CoopEnhance says so. The game that owns the boss picks the moment and the place; every game runs the same rings
// from BOSS_RING, judges its own Link, and a touch that counts hurts everyone who is up: the player who touched the
// boss's hearts, the others half a heart (RulesOf says how many rings, how long and how often). It counts while the boss is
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

// A touch told this long after we asked for one is still our own (we may have walked out by then).
inline constexpr std::uint64_t kOursUs = 1'000'000;
// What a touch takes from every player who did not touch: half a heart.
inline constexpr std::int32_t kOthersQuarters = 2;

// A player loses hearts to rings at most once in this long, all rings together.
inline constexpr std::uint64_t kHurtEveryUs = 3'000'000;
// The game that leads says "touched" for one ring again no sooner than this (a ring that may hurt again).
inline constexpr std::uint64_t kTouchAgainUs = 1'000'000;
// A ring this close to its end holds no place against the owner's next one (a follower's rings run a little late).
inline constexpr std::uint64_t kLateUs = 2'000'000;
// A long ring is told again this often, for a player who came in after it was placed: their game shows it from there on,
// its warning first. Not in its last seconds; the game that leads then also says when it went out.
inline constexpr std::uint64_t kTellAgainUs = 5'000'000;
inline constexpr std::uint64_t kTellLastUs = 5'000'000;
inline constexpr float kPlaceSpreadM = 6.0f;     // a random place is at most this far from the player it is put round

// How a fight's rings run. every_us 0: one ring at a time, at a player's place, kPauseUs after the last one, one hit
// each. Else (Ganon): up to `most` at once, the next no sooner than every_us after the last was placed plus a random
// time up to random_us, round a random player and not over another ring, and a ring hurts again and again.
struct Rules {
    std::uint64_t burn_us = kBurnUs;
    std::size_t most = 1;
    std::uint64_t every_us = 0;
    std::uint64_t random_us = 0;
};
Rules RulesOf(std::uint8_t boss);

// Quarter hearts a touch takes from the player who touched, in the fight of BOSS_SCENE's boss index; 0: a fight without
// rings.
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
    std::vector<std::uint32_t> not_seen;  // rings whose burn does not run here, though `seen`
    std::optional<Vec3> ours;
    std::vector<Target> targets;        // the players a ring may be put at (up, in the room)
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
    bool touch_was_kept = false;        // a touch told before our ring burned counts now
    Vec3 from{};                        // the middle of the ring that hurt
};

class Rings {
public:
    struct View {
        std::uint32_t id = 0;
        Kind kind = Kind::fire;
        Vec3 at{};
        Look look = Look::none;
    };
    void Take(const coop::protocol::BossRing& m, std::uint64_t now_us);
    Out Step(const In& in);
    void Clear();   // the connection went
    // Every ring there is now, the oldest first. look(), at(), id() and kind() are the newest one's.
    std::vector<View> views() const;
    Look look() const { return rings_.empty() ? Look::none : rings_.back().look; }
    Vec3 at() const { return rings_.empty() ? Vec3{} : rings_.back().at; }
    std::uint32_t id() const { return rings_.empty() ? 0 : rings_.back().id; }
    // No opening now, nor just before: a touch counts.
    bool touch_counts(std::uint64_t now_us) const { return costs_since_ && now_us - *costs_since_ >= kAfterFreeUs; }
    Kind kind() const { return rings_.empty() ? Kind::fire : rings_.back().kind; }

private:
    struct Ring {
        std::uint32_t id = 0;
        Kind kind = Kind::fire;
        Vec3 at{};
        std::uint64_t start_us = 0;
        std::optional<std::uint64_t> out_us;   // it goes (or went) out then
        Look look = Look::warning;
        bool cancelled = false;                // called off (a cutscene, the option off, its sender gone)
        bool touched = false;
        bool kept = false;                     // told before ours burned
        bool ours = false;                     // the touch told is our Link's own
        bool judged_whose = false;             // `ours` is decided (at the first step that knows of the touch)
        bool asked = false;                    // another game asked for a touch since our last step
        std::optional<std::uint64_t> told_us;  // we, leading, last said "touched"
        std::optional<std::uint64_t> we_asked_us;
        std::uint64_t placed_us = 0;           // its place was last told then (the game that leads: kTellAgainUs)
        bool told_again = false;               // ... more than once
        bool settled = false;                  // our Link's part is done: hurt, or not to be hurt
    };
    struct Height {
        float y = 0.0f;
        std::uint64_t since_us = 0;
    };
    Ring* Find(std::uint32_t id);
    std::size_t Live() const;               // warning or burning
    void Start(std::uint32_t id, Kind kind, const Vec3& at, std::uint64_t now_us);
    void GoOut(Ring& r, std::uint64_t now_us, bool cancelled);
    std::optional<Vec3> Place(const std::vector<const Target*>& standing, std::uint64_t now_us) const;

    std::optional<std::uint8_t> boss_;
    std::vector<Ring> rings_;
    Kind turn_ = Kind::fire;                   // the next ring's, where both can come: the other than the last one's
    std::uint64_t next_us_ = 0;                // no ring before
    std::uint64_t free_until_us_ = 0;          // our Link lost hearts to a ring: none more before
    std::uint64_t step_us_ = 0;                // the last step
    std::uint64_t waited_us_ = 0;              // calm time since then in which the turn's ring could have come
    std::optional<std::uint64_t> calm_since_;
    std::optional<std::uint64_t> costs_since_; // no opening since then
    std::map<std::uint8_t, Height> heights_;
};

}  // namespace CoopBossRings
