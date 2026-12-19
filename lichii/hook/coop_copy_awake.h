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
//
// Phase 2 (design 2026-12-19 a, Hookshot patch 0101 / patches-v4 0087, hos_coop_far_skip.h): a held copy is one whose
// game's far-skip is REFUSED. The actor's own pre-calc reads the level-of-detail flags [[actor+0x270]+0xb0]+0xc4 at two
// tests and adds a "far" request for each (calc skip 0x248e9a85, level 0x69eb5887); while the Table below holds
// anything (its held count, one word), the patch asks it there (world events CALC_SKIP_ASK / LEVEL_SKIP_ASK) and an
// actor it holds takes the test's own "not far" exit. Only a copy in actor state 4 with no sleep reason (+0x30 bits
// 0-9 all 0) is held: a sleeper (state 6) is never. No game call on a hold or a release, nothing written to the game:
// release = the Table stops answering. LICHII_COOP_COPY_AWAKE=0 (or the emulator: no events) keeps phase 1's "would"
// lines and holds nothing (SetReal(false); the Table's count stays 0).

#include <array>
#include <atomic>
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
inline constexpr std::uint32_t kRangeReason = 3;           // the game's range sleep reason (phase 2: held never either)
inline constexpr std::uint32_t kSleepReasons = 0x3ffu;     // actor +0x30 bits 0-9: the sleep reasons (any: never held)
inline constexpr std::uint32_t kDeleteAsked = 1u << 16;    // actor +0x30 bit 16: the game's delete request was made
inline constexpr std::uint32_t kStateAwake = 4;            // actor +0x2c
inline constexpr std::uint32_t kStateAsleep = 6;
inline constexpr std::uint64_t kCountUs = 60'000'000;      // the count line, at most once in this long
inline constexpr std::uint64_t kActorRequests = 0x464;     // u32: the OR of the actor's requests (+0x468's tree)
inline constexpr int kRefusedWalks = 2;                    // the held line's second word: this many walks after a hold
inline constexpr std::uint32_t kSiteCalc = 1;              // the far-skip ask's sites (= HOS_COOP_FAR_SKIP_CALC)
inline constexpr std::uint32_t kSiteLevel = 2;             // (= HOS_COOP_FAR_SKIP_LEVEL)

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
    std::optional<std::uint32_t> requests;  // actor +0x464 as the walk read it (phase 2's held line)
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
    asleep,         // actor state 6: the game's own sleep (phase 2: never held)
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
    enum class Kind : std::uint8_t { hold, let_go, count, refused } kind = Kind::hold;
    bool real = false;              // phase 2: the hold is real (the far-skip is refused); false: phase 1's "would"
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
    std::uint64_t refused_calc = 0;   // count (real): far-skip asks refused since the last count, site 1 (the walk fills)
    std::uint64_t refused_level = 0;  // ... site 2
    std::optional<std::uint32_t> requests_before;  // refused: actor +0x464 when it was held
    std::optional<std::uint32_t> requests_after;   // ... kRefusedWalks walks later
};
// "coop: awake: would hold 'Enemy_Tektite_Blue' of player 2 (life 1.2 s ago, 34 m, in view)" (real: "hold ..."), ...;
// refused: "coop: awake: held Enemy_Dekubaba of player 1: its game's far-skip is refused (requests 0x2e241 -> 0x20000)"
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
    // Phase 2: holds are real (the Table refuses the far-skip: Hookshot with LICHII_COOP_COPY_AWAKE not 0) or not
    // (phase 1's "would" lines only). Lines made from now on say which.
    void SetReal(bool real) { real_ = real; }
    bool Real() const { return real_; }
    // The held copies now (for Table::Publish), at most kHoldCap.
    std::vector<std::uint64_t> HeldAddresses() const;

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
        std::optional<std::uint32_t> requests;         // +0x464 on the last walk
        std::optional<std::uint32_t> requests_before;  // ... when held (the held line)
        int refused_walks = 0;                         // walks until the held line (0: none to say)
    };
    Why Reason(const Copy& c, const State& st, std::uint64_t now_us) const;
    void Release(std::uint64_t address, State& st, Why why, std::uint64_t now_us, std::vector<Line>& out);

    std::unordered_map<std::uint64_t, State> state_;
    std::string scene_;
    std::uint64_t serial_ = 0;
    std::uint64_t count_at_ = 0;
    std::size_t holds_ = 0;
    std::size_t cap_skips_ = 0;
    bool real_ = false;
};

// The walk's one rule (coop_objects.cpp).
Rule& TheRule();

// Phase 2: the table the far-skip ask reads (Hookshot patch 0101 / patches-v4 0087 through the world events
// CALC_SKIP_ASK and LEVEL_SKIP_ASK). One writer, the walk (Publish, Clear, SetOn); Ask from any game thread (the
// actors' pre-calcs run on the game's workers): atomics only, no lock, no game call. Ask answers true only for an actor
// in the held set; a release is the next Publish without it (the next ask answers false). The held count is the one
// word the patch reads before it asks (0: nothing asked: solo, co-op idle, nothing held, off).
class Table {
public:
    // The held set now (at most kHoldCap are kept). Off: nothing held (count 0).
    void Publish(const std::vector<std::uint64_t>& held);
    void Clear();  // nothing held (a scene change, the session's end)
    // LICHII_COOP_COPY_AWAKE (on unless "0"): off empties the table and keeps it empty.
    void SetOn(bool on);
    bool On() const { return on_.load(std::memory_order_relaxed); }
    // The far-skip ask at `site` (kSiteCalc, kSiteLevel) for `actor`: true = refuse the skip (counted).
    bool Ask(std::uint64_t actor, std::uint32_t site);
    std::uint32_t Count() const;
    const std::uint32_t* Word() const { return &count_; }  // for Hookshot (hos_coop_far_skip_words); module's life
    // Hookshot looked the word up (hos_coop_far_skip_words was called): its game has the far-skip ask (patch 0101 /
    // patches-v4 0087). Not yet (an older game, the emulator): holds are not real, phase 1's "would" lines.
    void MarkLinked() { linked_.store(true, std::memory_order_relaxed); }
    bool Linked() const { return linked_.load(std::memory_order_relaxed); }
    struct Refused {
        std::uint64_t calc = 0;
        std::uint64_t level = 0;
    };
    Refused TakeRefused();  // asks refused since the last take

private:
    std::array<std::atomic<std::uint64_t>, kHoldCap> slots_{};
    alignas(4) mutable std::uint32_t count_ = 0;  // a plain word (Hookshot's C loads it); written via std::atomic_ref
    std::atomic<bool> on_{true};
    std::atomic<bool> linked_{false};
    std::atomic<std::uint64_t> refused_calc_{0};
    std::atomic<std::uint64_t> refused_level_{0};
};
Table& TheTable();

}  // namespace CoopCopyAwake
