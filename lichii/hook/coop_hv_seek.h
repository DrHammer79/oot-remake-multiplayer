// SPDX-License-Identifier: GPL-3.0-or-later
//
// Hide and seek (docs/heroes-villains.md "Hide and seek"): the pure part of what each game does in a seek round of
// Heroes vs Villains. Villains hide as enemies, Heroes seek. The server decides who is found and who wins.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "coop/protocol/heroes_villains.hpp"

namespace CoopHvSeek {

inline constexpr std::uint64_t kLensShowsMs = 2000;   // a seeker's one look through the Lens of Truth
inline constexpr std::uint64_t kMistakeGapMs = 1000;  // one swing that strikes twice costs once
inline constexpr std::uint64_t kFoundSpareMs = 2000;  // after a find: the rest of the swing meets the enemy let go
inline constexpr std::int32_t kMistakeQuarters = 2;   // half a heart

// A seek round runs: the rule is set (mode, Rounds and Hide and seek) and the server says a round runs.
inline bool Active(const coop::protocol::HvSettings& s, bool round_running) {
    return s.on && s.rounds && s.seek && round_running;
}

// In a seek round a Hero sees no name, map mark, spirit fairy or hearts of a Villain.
inline bool Hides(bool active, coop::protocol::HvSide viewer, coop::protocol::HvSide other) {
    return active && viewer == coop::protocol::HvSide::hero && other == coop::protocol::HvSide::villain;
}

// The enemy heart gauge of a Hero in a seek round (`seeking`: Hides for a Villain): none for an enemy of a kind a
// Villain could be hiding as, nor for a form copy. A disguise is a player's copy and has no gauge, so a real one
// must have none either.
inline bool HidesGauge(bool seeking, std::string_view name) {
    return seeking && (coop::protocol::hv_kind(name) || name.starts_with("CoopForm"));
}

// The Lens shows the hiders' names for kLensShowsMs from its first use in a round, then not again.
class LensOnce {
public:
    bool Allow(bool lens_on, std::uint64_t now_ms) {
        if (spent_) return false;
        if (!lens_on) {
            if (since_) spent_ = true;
            return false;
        }
        if (!since_) since_ = now_ms;
        if (now_ms - *since_ >= kLensShowsMs) spent_ = true;
        return !spent_;
    }
    void Reset() {
        since_.reset();
        spent_ = false;
    }

private:
    std::optional<std::uint64_t> since_;
    bool spent_ = false;
};

// A Hero's own hit landed on a real enemy of a kind a Villain could be hiding as: it costs half a heart.
class Mistake {
public:
    bool Costs(bool active, coop::protocol::HvSide mine, std::string_view name, std::uint64_t now_ms) {
        if (!active || mine != coop::protocol::HvSide::hero || !coop::protocol::hv_kind(name)) return false;
        if (now_ms < spare_until_ || (last_ && now_ms - *last_ < kMistakeGapMs)) return false;
        last_ = now_ms;
        return true;
    }
    // A Villain was found: the enemy they were in is a real one again, under the same swing.
    void Spare(std::uint64_t now_ms) { spare_until_ = now_ms + kFoundSpareMs; }

private:
    std::optional<std::uint64_t> last_;
    std::uint64_t spare_until_ = 0;
};

}  // namespace CoopHvSeek
