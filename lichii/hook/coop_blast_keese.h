// SPDX-License-Identifier: GPL-3.0-or-later
//
// Exploding Keese (docs/boss-multiplayer.md "Changed enemies"): in a multiplayer fight (coop_enhance_game.h) the seven
// Keese placed below light when a player comes near, flash red, then go off as one of the game's own bombs. The idea
// and the numbers are the OOTRR randomizer's (kamikaze Keese); nothing of its code is here, and a seed's own ones are
// other actors (Enemy_C_*), never named here.
//
// Every game runs the fuse for the flashes (each knows where all players stand), so each player is warned; the owner's
// alone makes the bomb. It is an Item_Bomb made by the copy director (Director::SetBlasts) and
// shared as a thrown bomb is, so each game's bomb hurts that game's Link once. It kills the Keese the game's own way
// (a room's enemy counter counts it). A Keese beaten before its fuse ends never goes off.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "coop_caller_orders.h"
#include "coop_colors.h"
#include "coop_puppet.h"

namespace CoopBlastKeese {

using Vec3 = std::array<float, 3>;

inline constexpr float kArmM = 3.0f;                 // a player this near lights it
inline constexpr float kFightM = 12.0f;              // its fight starts (the server is asked before it can light)
inline constexpr float kFightEndM = 20.0f;           // ... and ends when everyone is further than this
inline constexpr std::uint64_t kFuseMs = 833;        // 25 frames of the game's 30 a second
inline constexpr std::uint64_t kFlashMs = 200;       // red for the first half of each: 6 frames
inline constexpr std::uint64_t kBlastWaitMs = 3000;  // a bomb the game has not made or blown by then is let go

// The placements (placement hash): one in each of these areas, 7 of the game's 42.
inline constexpr std::array<std::uint64_t, 7> kPlaced{
    0x820d4f4cd5173371ull,  // Dodongo's Cavern
    0x7fdbd27c11f2e642ull,  // the graveyard, adult
    0x5603538a68bc2432ull,  // Fire Temple
    0x1eb352c29f05c0d9ull,  // Water Temple
    0x1eb355d5ec718e75ull,  // Shadow Temple
    0xee1571d33f3d6433ull,  // Spirit Temple
    0x8c1b813298ed0061ull,  // Bottom of the Well
};
bool Takes(std::string_view name, std::uint64_t placement);

// Whether its fight is on: from kFightM until everyone is past kFightEndM.
constexpr bool InFight(bool was, float nearest_m) { return nearest_m <= (was ? kFightEndM : kFightM); }

struct Keese {              // one of ours or a copy, alive, as this walk saw it
    std::uint64_t id = 0;   // its object id
    std::uint64_t actor = 0;
    Vec3 at{};
    float nearest_m = 0.0f;  // the nearest player
    bool on = false;         // CoopEnhance::ForFight
    bool ours = true;        // a copy only flashes: its owner's game makes the bomb
};

struct Blast {
    std::uint64_t key = 0;
    Vec3 at{};
    bool explode = false;  // made: blown now
};

class Table {
public:
    static constexpr int kCallerOrder = CoopCallerOrders::kBlastKeese;

    // Present thread, every walk: ours and copies; one left out is dead or gone (its fuse is out).
    // `live`: the director's made actors (key to actor). The answer: the bombs wanted now.
    std::vector<Blast> Walk(const std::vector<Keese>& ours, const std::map<std::uint64_t, std::uint64_t>& live,
                            std::uint64_t key_bit, std::uint64_t now_ms);
    // The caller (coop_callers.h), once a game frame: the flashes. Makes no call.
    void Step(CoopPuppet::Guest& guest);
    bool Red(std::uint64_t actor) const;
    std::vector<std::string> TakeNotes();
    void Reset();  // the scene or the connection went: the bombs too

private:
    struct Fuse {
        std::uint64_t lit_ms = 0;
        bool blown = false;
        bool ours = false;  // it was ours when it blew
    };
    struct Asked {
        Vec3 at{};
        std::uint64_t asked_ms = 0;
        bool made = false;
    };
    mutable std::mutex mutex_;
    std::map<std::uint64_t, Fuse> fuses_;  // by object id
    std::map<std::uint64_t, Asked> asked_;  // by key
    std::map<std::uint64_t, bool> looks_;   // actor -> red now; only actors the last walk saw
    std::set<std::uint64_t> shown_;         // actors our red was written on
    std::uint64_t next_key_ = 0;
    std::vector<std::string> notes_;
};

Table& TheTable();

}  // namespace CoopBlastKeese
