// SPDX-License-Identifier: GPL-3.0-or-later
//
// Titan Tektite (docs/boss-multiplayer.md "Changed enemies"): in a multiplayer fight (coop_enhance_game.h) the two Red
// Tektites placed below start small and grow while a player is near them: each growth gives them life, and the more
// life the bigger they are and the harder they hit. Hits shrink them again. The idea and the numbers are the OOTRR
// randomizer's; nothing of its code is here, and a seed's own one is another actor (Enemy_C_TitanTektite).
//
// The owner's game alone decides a growth: it raises the life. Copies follow their owner's most life and life (the
// boss copies' way, LevelsLife in coop_objects_sync.cpp), and every game sizes its own actor from the life it reads there: no message,
// and a player who joins or takes it over sees the same size. The size goes through the game's own
// ExecuteActorChangeScale (its body, hits and model follow).
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "coop_caller_orders.h"
#include "coop_puppet.h"

namespace CoopTitanTektite {

namespace addr {
inline constexpr std::uint64_t kMalloc = 0x14c6c90;        // as coop_puppet.h
inline constexpr std::uint64_t kChangeScale = 0x2621fb0;   // ExecuteActorChangeScale's run: (node)
inline constexpr std::uint64_t kActorScale = 0x34c;        // actor: float[3]
// What it reads of its node: [[node+8]+8]+0x1f0 the actor, [node+0x20] (low 2 bits off) the new size, a float.
inline constexpr std::uint64_t kNodeContext = 0x8;
inline constexpr std::uint64_t kNodeValue = 0x20;
inline constexpr std::uint64_t kContextHolder = 0x8;
inline constexpr std::uint64_t kHolderActor = 0x1f0;
}  // namespace addr

inline constexpr std::array<std::uint64_t, 2> kPlaced{
    0x33dc738bac34fcf0ull,  // Death Mountain Trail, adult
    0x7f9f528b8ade274eull,  // Hyrule Field, adult
};
inline constexpr std::int32_t kMostLife = 50;
inline constexpr std::int32_t kStartLife = 10;
inline constexpr std::int32_t kGrowLife = 10;
inline constexpr std::array<std::int32_t, 4> kTiers{10, 20, 30, 40};  // life above each is the next size
inline constexpr std::array<float, 5> kSizes{0.7f, 1.2f, 2.0f, 3.2f, 4.5f};
inline constexpr std::array<int, 5> kDamagePct{100, 100, 150, 150, 200};
inline constexpr std::uint64_t kGrowMs = 10'800;  // 180 + 30 frames at a chance of 0.65: this long on average
inline constexpr std::uint64_t kMostCheckMs = 1000;  // its new most life not read by then: asked again ...
inline constexpr int kMostTries = 3;              // ... this often in all
inline constexpr float kGrowM = 20.0f;            // it grows only with a player this near
inline constexpr float kFightM = 30.0f;
inline constexpr float kFightEndM = 45.0f;
inline constexpr float kEaseStep = 0.02f;         // of its size a frame: a growth takes about 25 frames

constexpr bool Takes(std::string_view name, std::uint64_t placement) {
    return name == "Enemy_Tektite_Red" && (placement == kPlaced[0] || placement == kPlaced[1]);
}
constexpr bool InFight(bool was, float nearest_m) { return nearest_m <= (was ? kFightEndM : kFightM); }
constexpr std::size_t TierOf(std::int32_t life) {
    std::size_t t = 0;
    while (t < kTiers.size() && life > kTiers[t]) {
        ++t;
    }
    return t;
}
// A Titan now: its most life is ours (never the game's own Tektite's).
constexpr bool Grown(std::int32_t most) { return most == kMostLife; }

struct Tektite {  // one of the placed ones, alive, as this walk saw it
    std::uint64_t id = 0;
    std::uint64_t actor = 0;
    std::int32_t life = 0;
    std::int32_t most = 0;
    float nearest_m = 0.0f;
    bool ours = false;
    bool on = false;  // CoopEnhance::ForFight
};
struct Growth {
    std::uint64_t actor = 0;
    std::int32_t most = 0;  // 0: as it is
    std::int32_t life = 0;  // 0: as it is; else raised to this
};

class Table {
public:
    static constexpr int kCallerOrder = CoopCallerOrders::kTitanTektite;

    // Present thread, every walk: all the placed ones, ours and copies. The answer: what ours get now.
    std::vector<Growth> Walk(const std::vector<Tektite>& all, std::uint64_t now_ms);
    // The percent of its hits' damage on our Link (100: not a Titan). Any thread.
    int DamagePct(std::uint64_t actor) const;
    // The caller (coop_callers.h): one size step per Titan and frame.
    std::optional<CoopPuppet::Call> Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t main);
    std::vector<std::string> TakeNotes();
    void Reset();

private:
    std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, std::uint64_t main);

    mutable std::mutex mutex_;
    struct Grew {
        std::uint64_t ms = 0;  // its last growth
        int tries = 0;         // its most life asked, and the game's own still read
    };
    std::map<std::uint64_t, Grew> grew_;                // by object id: ours
    std::map<std::uint64_t, std::size_t> tiers_;        // by actor: the Titans of the last walk
    std::vector<std::uint64_t> frame_;                  // still to size this frame
    std::uint64_t block_ = 0;                           // the node block (the game's malloc, once, kept)
    bool asked_block_ = false;
    bool failed_ = false;
    std::vector<std::string> notes_;
};

Table& TheTable();

}  // namespace CoopTitanTektite
