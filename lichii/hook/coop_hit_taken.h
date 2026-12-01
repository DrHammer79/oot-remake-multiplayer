// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// replay-handle-0122 (B #214): what a Life component took since a walker's last look, one rule for every walker
// (CoopObjects' NewHits, the PvP copy watch CoopPvpNative::CopyHitWatch, the scream note). Pure, no game reads.
//
// The game's "last hit taken" is Life+0x1b94 (CoopHitReplay::kLifeLastRecordId): the record's +0x2c4, the attack's
// own id, new for each attack. Life+0x1b18 is the attacker's link id, never a hit id. Our replays write no id of
// ours into the game: the Replayer keeps its own (TakenId: our replay its LIFE_STEP hook saw the step take).

#include <cstdint>

namespace CoopHitReplay {

// No id of ours (Replayer::ReplayedId, TakenId, RecordId: nothing written / nothing taken).
inline constexpr std::uint32_t kNoId = 0xffffffffu;

struct StepLook {
    std::uint32_t record = kNoId;  // the game's last taken record id (Life+0x1b94)
    std::uint32_t taken = kNoId;   // the Replayer's TakenId
};
struct StepMoves {
    bool replay = false;  // the step took a replay of ours since the last look
    bool own = false;     // it took a hit of our game's own (a new record id that is not our replay's)
};
// `our_record`: the record id of our last replay (Replayer::RecordId). A new record id equal to it, with a replay
// taken in the same span, is that replay (an own hit taken before it in the same span is not seen: the game keeps
// the last record only).
constexpr StepMoves MovesSince(const StepLook& before, const StepLook& now, std::uint32_t our_record) {
    const bool replay = now.taken != kNoId && now.taken != before.taken;
    return StepMoves{replay, now.record != before.record && !(replay && now.record == our_record)};
}

} // namespace CoopHitReplay
