#pragma once

// design-enemy-copy-awake-0145 phase 1 (reports/design-enemy-copy-awake-0145.md, section 4.2): the hold rule.
//
// A copy of another player's enemy that its owner fights, in our camera's view within kHoldFarM of our Link, is
// HELD: the game's range sleep is not to put it to sleep, so a watcher 25-60 m away sees the fight. Phase 1 is the
// rule only: pure, fed by the Objects walk (coop_objects.cpp, after the boss feeder) from what the walk already read,
// and it says "would hold" / "would let go" in the log. It writes nothing into the game and calls no game function.
//
// Threads: one, the walk's (Step, Clear). Solo or co-op idle: Step is not called; an empty walk on an empty rule
// allocates nothing. Never a boss or a boss part. No wire (protocol 27): each game holds for itself.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace CoopCopyAwake {

using Vec3 = std::array<float, 3>;  // x, y (up), z

// ---- The rule's constants (design 4.2 / 4.5; one block). ----
inline constexpr std::uint64_t kFightKeepUs = 4'000'000;   // fight evidence counts this long
inline constexpr std::uint64_t kHoldInUs = 300'000;        // a candidate this long is held
inline constexpr std::uint64_t kHoldOutUs = 2'000'000;     // a held copy not a candidate this long is let go
inline constexpr float kHoldFarM = 60.0f;                  // the owner's place of it within this of our Link
inline constexpr std::size_t kHoldCap = 6;                 // held at once in one game
inline constexpr float kViewMargin = 0.15f;                // in view: |ndc x|, |ndc y| <= 1 + this, in front
inline constexpr float kFallM = 3.0f;                      // fall guard: our read place this far under the owner's
inline constexpr int kFallWalks = 10;                      // ... on this many walks in a row
inline constexpr std::uint64_t kFallBanUs = 30'000'000;    // ... then not held again for this long
inline constexpr std::uint32_t kRangeReason = 3;           // the game's range sleep reason (phase 0a may change it)
inline constexpr std::uint32_t kSleepReasons = 0x3ffu;     // actor +0x30 bits 0-9: the sleep reasons
inline constexpr std::uint32_t kDeleteAsked = 1u << 16;    // actor +0x30 bit 16: the game's delete request was made
inline constexpr std::uint32_t kStateAwake = 4;            // actor +0x2c
inline constexpr std::uint32_t kStateAsleep = 6;
inline constexpr std::uint64_t kCountUs = 60'000'000;      // the count line, at most once in this long

// One copy as the walk read it this walk.
struct Copy {
    std::uint64_t address = 0;
    std::string name;
    std::uint8_t owner = 0;          // its owner's player number (0: unknown)
    bool boss = false;               // a boss or a boss part (IsBossOrPart): never held
    bool plain = false;              // a plain enemy (Enemy_, not a boss or part)
    bool form = false;               // a formed player's body (its Foe copy)
    std::optional<std::int32_t> life;  // its life as the walk read it (the owner's, through our copy)
    std::string move;                // the owner's move now: its newest animation (form body: the body's own)
    bool owner_rests = false;        // the owner's enemy rests (its LOD stand-in animation)
    std::optional<Vec3> owner_place; // the owner's place of it (the Mover's pose; none: stale samples)
    Vec3 place{};                    // where our game has it
    std::uint32_t state = 0;         // actor +0x2c
    std::uint32_t mask = 0;          // actor +0x30
    bool in_view = false;            // owner_place inside our camera's view (InView)
    float metres = 0.0f;             // owner_place to our Link
    bool refused = false;            // the event gate refuses it now
};

// Why a copy is not (or no longer) a candidate; none: it is one.
enum class Why : std::uint8_t {
    none,
    fight_over,     // no fight evidence newer than kFightKeepUs
    out_of_view,
    far,            // over kHoldFarM from our Link
    owner_rests,
    other_reason,   // its sleep mask holds a reason but the range one
    not_alive,      // neither awake nor asleep (dying, going)
    refused,        // the event gate refuses it
    no_place,       // no fresh owner place
    banned,         // the fall guard's ban
    // At once (held only):
    owner_now_us,
    owner_unknown,
    gone,           // not in the walk
    deleted,        // the game's delete request (+0x30 bit 16)
    fell,           // the fall guard
    scene,          // scene change
    cap,            // (no seat: counted, never a release)
};
std::string_view WhyName(Why why);

struct Line {
    enum class Kind : std::uint8_t { hold, let_go, count } kind = Kind::hold;
    std::uint64_t address = 0;
    std::string name;
    std::uint8_t owner = 0;
    Why why = Why::none;
    bool life_evidence = false;     // hold: its evidence was a life change (else a move change)
    std::uint64_t evidence_age_us = 0;
    float metres = 0.0f;
    std::uint64_t held_us = 0;      // let go: how long it was held
    std::size_t held_now = 0;       // count
    std::size_t holds = 0;          // count: holds since the last count
    std::size_t cap_skips = 0;      // count: ready copies refused a seat since the last count
};
// "coop: awake: would hold 'Enemy_Tektite_Blue' of player 2 (life 1.2 s ago, 34 m, in view)", ...
std::string Text(const Line& line);

// Whether `place` is inside the camera `clip_from_world` (row-major, clip = m * p) with kViewMargin, in front.
bool InView(const std::array<float, 16>& clip_from_world, const Vec3& place, float margin = kViewMargin);

class Rule {
public:
    // The walk's copies of other players' enemies (and anything else: what is not a remote plain enemy or form
    // body is skipped). `self` our player number; `scene` the scene now. Returns the lines to log.
    std::vector<Line> Step(const std::vector<Copy>& walk, std::uint8_t self, std::string_view scene,
                           std::uint64_t now_us);
    // Everything let go (no lines): a new session, co-op off.
    void Clear();

    bool Held(std::uint64_t address) const;
    std::size_t HeldCount() const;
    std::size_t Tracked() const { return state_.size(); }

private:
    struct State {
        std::string name;
        std::uint8_t owner = 0;
        std::optional<std::int32_t> life;
        std::string move;
        bool form = false;
        bool known = false;              // seen on an earlier walk (a change needs a before)
        std::uint64_t evidence_at = 0;   // last fight evidence (0: none)
        std::uint64_t life_at = 0;       // last life change (0: none)
        std::uint64_t candidate_since = 0;
        std::uint64_t out_since = 0;     // held, not a candidate since (0: is one)
        Why last_why = Why::none;
        bool held = false;
        std::uint64_t held_since = 0;
        int fall_walks = 0;
        std::uint64_t banned_until = 0;
        bool cap_skipped = false;
        float metres = 0.0f;
        std::uint64_t seen_serial = 0;
    };
    Why Reason(const Copy& c, const State& st, std::uint64_t now_us) const;
    void Release(std::uint64_t address, State& st, Why why, std::uint64_t now_us, std::vector<Line>& out);

    std::unordered_map<std::uint64_t, State> state_;
    std::string scene_;
    std::uint64_t serial_ = 0;
    std::uint64_t count_at_ = 0;
    std::size_t holds_ = 0;
    std::size_t cap_skips_ = 0;
};

// The walk's one rule (coop_objects.cpp).
Rule& TheRule();

}  // namespace CoopCopyAwake
