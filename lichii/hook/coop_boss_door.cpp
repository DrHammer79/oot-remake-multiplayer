// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_boss_door.h"

#include <array>
#include <cmath>

namespace CoopBossDoor {

namespace {
// The door placements' actors (docs/dungeons-boss.md "Boss doors"; the names have no "Boss", so a door is found by
// its place), by CoopBoss::Rooms() index.
constexpr std::array<std::string_view, 8> kDoorActors{
    "Obj_SwitchShutter_A_01",                 // InsideTheDekuTree
    "Obj_DodongoCave_SwitchShutter_A_01",     // DodongoCavern
    "Obj_InsideJabu_Jabu_SwitchShutter_A_01", // InsideJabuJabuBelly
    "Obj_ForestTemple_SwitchShutter_A_04",    // ForestTemple
    "Obj_FireTemple_SwitchShutter_A_02",      // FireTemple
    "Obj_WaterTemple_SwitchShutter_A_04",     // WaterTemple
    "Obj_ShadowTemple_SwitchShutter_A_01",    // ShadowTemple
    "Obj_SpiritTemple_SwitchShutter_A_04",    // SpiritTemple
};
// Phase 1: Jabu-Jabu's room only (phase 2 adds each proven room).
constexpr std::array<std::uint8_t, 1> kPhaseRooms{2};
} // namespace

const CoopLiveEvents::BossDoor* RowFor(std::uint8_t room) {
    bool on = false;
    for (const std::uint8_t r : kPhaseRooms) on = on || r == room;
    const CoopLiveEvents::BossDoor* row = on ? CoopLiveEvents::BossDoorOf(room) : nullptr;
    // A door that is not the appear setting's own, or one behind a boss lock (N4 not proven for the entry): none.
    if (row == nullptr || !row->door_asks_appear || row->lock != 0 || EventOf(*row).empty()) {
        return nullptr;
    }
    return row;
}

std::string_view EventOf(const CoopLiveEvents::BossDoor& row) {
    return !row.shutter_event.empty() ? row.shutter_event : row.normal_event;
}

std::string_view ActorName(std::uint8_t room) {
    return room < kDoorActors.size() ? kDoorActors[room] : std::string_view{};
}

Vec StandFor(const CoopLiveEvents::BossDoor& row, std::uint8_t number) {
    float fx = row.forward_x, fz = row.forward_z;
    const float len = std::sqrt(fx * fx + fz * fz);
    if (!std::isfinite(len) || len < 0.1f) {
        return {row.x, row.y, row.z};
    }
    fx /= len;
    fz /= len;
    // Sideways: the forward turned a quarter (right of a Link facing the door). 1: middle, 2: +1, 3: -1, 4: +2...
    const int n = number < 1 ? 0 : number - 1;
    const float side = static_cast<float>((n + 1) / 2) * (n % 2 == 1 ? 1.0f : -1.0f) * kSideM;
    return {row.x - fx * kStandM - fz * side, row.y, row.z - fz * kStandM + fx * side};
}

const char* OutcomeName(Outcome outcome) {
    switch (outcome) {
    case Outcome::taken: return "taken";
    case Outcome::refused: return "refused";
    case Outcome::walked_in: return "walked in";
    case Outcome::timed_out: return "timed out";
    case Outcome::no_door: return "door not found";
    case Outcome::not_inside: return "taken, but no boss made after the event";
    case Outcome::left: return "left the area";
    }
    return "?";
}

Entry::Out Entry::Start(const CoopLiveEvents::BossDoor& row, std::uint8_t number, std::uint64_t now_us) {
    Out out;
    if (state_ != State::idle) {
        return out;
    }
    state_ = State::standing;
    at_ = now_us;
    out.stand = StandFor(row, number);
    return out;
}

Entry::Out Entry::End(Outcome outcome, bool fallback) {
    state_ = State::done;
    Out out;
    out.outcome = outcome;
    out.fallback = fallback;
    return out;
}

Entry::Out Entry::Step(const In& in) {
    if (state_ == State::idle || state_ == State::done) {
        return {};
    }
    if (state_ == State::taken) {
        if (in.made == true) {
            state_ = State::done;  // in, with the boss (its line was said at the take)
            return {};
        }
        return in.now_us - at_ >= kInsideUs ? End(Outcome::not_inside, true) : Out{};
    }
    if (in.answer == true) {
        state_ = State::taken;
        at_ = in.now_us;
        Out out;
        out.outcome = Outcome::taken;
        return out;
    }
    if (in.made == true) {
        return End(Outcome::walked_in, false);  // the game made it (he went through the door himself)
    }
    if (!in.here) {
        return End(Outcome::left, false);
    }
    // Only before the first ask: the last look may be from before we stood here (a room not loaded yet), so a door
    // unread or not seen gets kFindUs; once asked, the ask's own answer or timeout decides.
    if (state_ == State::standing && !in.door_found.value_or(false) && in.now_us - at_ >= kFindUs) {
        return End(Outcome::no_door, true);
    }
    Out out;
    if (state_ == State::standing) {
        if (in.door_found == true && in.free && in.now_us - at_ >= kSettleUs) {
            state_ = State::asking;
            asks_ = 1;
            asked_at_ = in.now_us;
            out.ask = true;
        }
        return out;
    }
    // Asking.
    if (in.answer == false) {
        refused_ = true;
        if (asks_ >= kAsks) {
            return End(Outcome::refused, true);
        }
    }
    if (refused_ && in.free && in.now_us - asked_at_ >= kAskEveryUs) {
        refused_ = false;
        ++asks_;
        asked_at_ = in.now_us;
        out.ask = true;
        return out;
    }
    if (!refused_ && in.now_us - asked_at_ >= kAnswerUs) {
        return End(Outcome::timed_out, true);
    }
    return out;
}

} // namespace CoopBossDoor
