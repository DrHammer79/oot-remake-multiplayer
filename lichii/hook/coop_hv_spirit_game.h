// SPDX-License-Identifier: GPL-3.0-or-later
// Heroes vs Villains step 3 (docs/heroes-villains.md "The spirit"): a Villain in no enemy is a spirit, in the game.
// The rules are CoopHvSpirit's (coop_hv_spirit.h); this file hands them the game, the pad and the session:
// - our Link hidden and no-hit (the form anchor's Hide, CoopFormAnchor::Anchor::BeginHidden) and unseen by enemies
//   (the game's perception switch, as down but not out's unseen, with a key of our own);
// - the pad: the sticks, ZL and the pause buttons go to the game; X rises, B sinks, the forms button hops; A only
//   when the game's A would crawl or climb (SpiritPad), or open a held boss door (AOpensHeldDoor);
// - flight: our Link's gravity scale 0 and his speed CoopHvSpirit::Velocity each frame, gravity 1 again after;
// - Spirit::Step each frame (hops through CoopTeleport::Beside, our Link's hearts held while a Villain);
// - doors (Obj_Door*, Obj_SwitchShutter*, the boss doors' actors: DoorCandidate) passed through with
//   CoopBoss::MoveLink; a boss door only once a Hero is past it (BOSS_ROOM, OnEvent), and a spirit alone in a boss
//   room goes back to a Hero;
// - a fairy on every game: PLAYER_FORM kind "Obj_Fairy" (CoopFormCopies::kSpiritKind), and our own one.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coop/protocol/messages/base.hpp"
#include "coop_boss.h"
#include "coop_boss_beaten.h"
#include "coop_boss_door.h"
#include "coop_enemy_forms_game.h"
#include "coop_hv_spirit.h"
#include "coop_lift_player.h"
#include "coop_live_events.h"

namespace Core {
class System;
}
namespace coop::host {
class Session;
}
namespace coop::net {
struct Event;
}

namespace CoopHvSpiritGame {

namespace pad = CoopEnemyFormsGame::pad;

// X or B held: the game's own speed writes for our spirit Link's work are skipped (HOS_COOP_WRAP_STEER_MOVE), as for a
// thrown Link; our own speed goes by the controller's setter, not by that function.
inline CoopLiftPlayer::thrown_fly::Mover& TheLiftMover() {
    static CoopLiftPlayer::thrown_fly::Mover mover;
    return mover;
}

// What a spirit's pad gives the game: the stick directions, the camera stick (and its press), ZL and the pause
// buttons; A only when `a_reaches` (CoopHvSpirit::AReachesGame). X, B (rise, sink), the forms button (hop), Y, R,
// the items and the shield are never the game's. design-form-buttons-0143: the forms button is `opener_bit`
// (CoopEnemyForms::OpenerBit): with the right stick chosen, its press is the hop's, not the camera's.
inline constexpr std::uint64_t kSpiritPassed =
    pad::plus | pad::minus | pad::zl | pad::stick_r | pad::stick_l_dirs | pad::stick_r_dirs;
inline std::uint64_t SpiritPad(std::uint64_t buttons, bool a_reaches, std::uint64_t opener_bit = pad::stick_l) {
    return buttons & ((kSpiritPassed & ~opener_bit) | (a_reaches ? pad::a : 0));
}

// design-hv-villain-world-0143 V1: what the pad gives the game, the spirit yielding or not. Yielding (an event, a
// menu, Link's own climb or crawl): the whole pad but the forms button (`opener_bit`, design-form-buttons-0143: the
// forms' and the hop's, never the game's), so text boxes close and the climb is steered. Not yielding: SpiritPad.
inline std::uint64_t YieldPad(std::uint64_t buttons, bool yielding, bool a_reaches,
                              std::uint64_t opener_bit = pad::stick_l) {
    return yielding ? (buttons & ~opener_bit) : SpiritPad(buttons, a_reaches, opener_bit);
}

// The pad's asks: X up, B down, the forms button (`opener_bit`, design-form-buttons-0143) a hop, Y a raise (Malice).
struct Asks {
    bool up = false;
    bool down = false;
    bool hop = false;
    bool raise = false;
};
inline Asks AsksOf(std::uint64_t buttons, std::uint64_t opener_bit = pad::stick_l) {
    return {(buttons & pad::x) != 0, (buttons & pad::b) != 0, (buttons & opener_bit) != 0,
            (buttons & pad::y) != 0};
}

// An actor of the objects walk a spirit may pass through (docs/heroes-villains.md U12: the candidates). The boss
// doors' actors and many others are named after their dungeon or town (Obj_FireTemple_SwitchShutter_A_02,
// Obj_Kakariko_Door_A_01): a door's name part is followed by one letter there, a door's piece is not (Door_Hinge_A).
inline bool DoorCandidate(std::string_view name) {
    if (name.starts_with("Obj_Door") || name.starts_with("Obj_SwitchShutter")) return true;
    if (!name.starts_with("Obj_")) return false;
    for (const std::string_view part : {std::string_view("_Door_"), std::string_view("_SwitchShutter_")}) {
        const std::size_t at = name.find(part);
        if (at == std::string_view::npos) continue;
        const std::string_view rest = name.substr(at + part.size());
        if (rest.size() >= 2 && rest[0] >= 'A' && rest[0] <= 'Z' && rest[1] == '_') return true;
    }
    return false;
}

// The boss room behind the door standing at `foot` in `scene`, or null: no boss door. By its place
// (CoopLiveEvents::BossDoors): no boss door has "Boss" in its actor's name, and the same actors are plain doors
// elsewhere. A shutter on its way up is still that door.
inline constexpr float kBossDoorNearM = 1.5f;
inline constexpr float kBossDoorRiseM = 6.0f;
inline const CoopBoss::Room* BossRoomBehind(std::string_view scene, const CoopDbno::Vec3& foot) {
    const CoopBoss::Room* room = CoopBoss::RoomOfScene(scene);
    const CoopLiveEvents::BossDoor* door = room != nullptr ? CoopLiveEvents::BossDoorOf(room->index) : nullptr;
    if (door == nullptr) return nullptr;
    const float dx = foot[0] - door->x, dy = foot[1] - door->y, dz = foot[2] - door->z;
    return dx * dx + dz * dz <= kBossDoorNearM * kBossDoorNearM && std::abs(dy) <= kBossDoorRiseM ? room : nullptr;
}

// Whether `p` is on the room's side of its boss door's plane (the side the room's centre is on).
inline bool RoomSide(const CoopBoss::Room& room, const CoopDbno::Vec3& p) {
    const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(room.index);
    if (door == nullptr) return true;
    const auto depth = [&](float x, float z) { return (x - door->x) * door->forward_x + (z - door->z) * door->forward_z; };
    return depth(p[0], p[2]) * depth(room.centre_x, room.centre_z) > 0.0f;
}
// Whether `p` is in the boss room, past its door. The room's circle alone also takes in the way to the door
// (CoopBoss::Inside), where a spirit waits for the Heroes.
inline bool InBossRoom(const CoopBoss::Room& room, const CoopDbno::Vec3& p) {
    return CoopBoss::Inside(room, CoopBoss::Vec{p[0], p[1], p[2]}) && RoomSide(room, p);
}
// Whether a Hero at `p` is in there: as his own game tells it (CoopBoss::StillInside), also in a corner outside the
// circle (Morpha's square walkway), so a spirit is not moved to him again and again once the boss is beaten.
inline bool HeroInBossRoom(const CoopBoss::Room& room, const CoopDbno::Vec3& p) {
    return CoopBoss::StillInside(room, CoopBoss::Vec{p[0], p[1], p[2]}) && RoomSide(room, p);
}

// Whether a boss door lets the spirit at `at` through, or what holds it (hv-spirit-all-doors: a spirit enters every
// door). Out of the room, and in with no Hero past the door: always (LoneRoom keeps the fight from starting). Held is
// only the way in at a door whose own event makes the boss (Jabu-Jabu's), once a Hero is past it and before our game
// has made him (`made`, as CoopBoss::MayMoveIn): the fight would be on around an empty room. The boss door entry
// (coop_boss_door.h) brought us in there; it is off by default (boss-door-2), so the spirit opens that door itself
// (AOpensHeldDoor).
enum class BossDoorHold : std::uint8_t { open, boss_not_made };
inline bool DoorMakesBoss(const CoopBoss::Room& room) {
    const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(room.index);
    return door != nullptr && door->door_asks_appear;
}
inline BossDoorHold HoldAtBossDoor(const CoopBoss::Room& room, const CoopDbno::Vec3& at, bool hero_past,
                                   std::optional<bool> made) {
    if (RoomSide(room, at) || !hero_past) return BossDoorHold::open;
    return DoorMakesBoss(room) && !CoopBoss::MayMoveIn(room, made) ? BossDoorHold::boss_not_made : BossDoorHold::open;
}

// hv-spirit-all-doors: a Villain in a boss's scene with no Hero past the boss door is alone: his game asks no intro of
// that boss (CoopBossScenes::LoneRooms) and says nothing of that room (CoopBoss::Local::lone_villain), so the Heroes'
// fight begins whole. Once a Hero is past the door while he is there he shares the fight until he is out of the room
// (a Hero's win or death is no new start for him).
struct LoneRoom {
    const CoopBoss::Room* room = nullptr;
    bool shared = false;
    // `here`: the scene's boss room (null: none); `in_room`: our Link past its door.
    bool Step(bool villain, const CoopBoss::Room* here, bool in_room, bool hero_past) {
        if (here != room || !villain) shared = false;
        room = here;
        if (!villain || here == nullptr) return false;
        shared = hero_past || (shared && in_room);
        return !shared;
    }
};
// ... and a Hero whose fight began with no intro never says he is past the door (CoopBoss::Sync: in_room only, as from
// in front of it): his place past it for longer than Sync::kNoIntroUs says so. Not at once: our game's ask would then
// start the intro before his.
struct HeroStays {
    const CoopBoss::Room* room = nullptr;
    std::optional<std::uint64_t> since;
    bool Step(const CoopBoss::Room* here, bool hero_placed_in, std::uint64_t now_ms) {
        if (here != room || !hero_placed_in) since.reset();
        room = here;
        if (here == nullptr || !hero_placed_in) return false;
        if (!since) since = now_ms;
        return (now_ms - *since) * 1000 > CoopBoss::Sync::kNoIntroUs + 2'000'000;
    }
};
// Ganondorf has no boss room in the table: a Villain in his scene is alone until another game has started his fight
// (CoopBossScenes::HallFight). The bit is his row's in LoneRooms.
inline constexpr std::uint32_t kGanondorfRow = 8;
inline std::uint32_t LoneHall(bool villain, std::string_view scene, bool fight_on) {
    const auto hall = CoopBossBeaten::DeathScene(kGanondorfRow);
    return villain && !fight_on && hall && scene == *hall ? 1u << kGanondorfRow : 0u;
}

// ... and a boss alive in there with no Hero is one of a fight broken off (or, event-appear, made at once by a save that
// has seen him): the spirit goes back to a Hero, so his game lets that body go and the next fight starts anew. Gohma is
// placed: before her fight (at full life, in her ceiling wait, or neither read) she is no such boss.
inline bool FightLeftOver(const CoopBoss::Room& room, std::optional<bool> alive, bool gone, std::optional<bool> hurt,
                          std::optional<bool> pre_battle) {
    if (alive != true || gone) return false;
    if (!CoopBoss::AppearBodies(room).empty()) return true;
    return hurt == true || pre_battle == false;
}

// ... and at Jabu-Jabu's: the spirit was in the room before the Heroes. Their door's event makes Barinade in their games
// only, so ours has none: he is put out in front of the door, where his own A makes him (AOpensHeldDoor). Only after
// kPutOutMs of it, and never once our game had the boss in this fight (dead or unread is not "never made").
inline constexpr std::uint64_t kPutOutMs = 2000;
struct PutOut {
    bool had = false;
    std::optional<std::uint64_t> since;
    bool Step(const CoopBoss::Room* room, bool in_room, bool hero_past, std::optional<bool> made, bool free,
              std::uint64_t now_ms) {
        if (room == nullptr || !DoorMakesBoss(*room) || !hero_past) {
            had = false;
            since.reset();
            return false;
        }
        had = had || made == true;
        if (had || !in_room || !free) {
            since.reset();
            return false;
        }
        if (!since) since = now_ms;
        return now_ms - *since >= kPutOutMs;
    }
};
// (The bodies to ask FightLeftOver and the like about: the ones the room's event makes; Gohma's own.)
inline std::span<const std::string_view> FightBodies(const CoopBoss::Room& room) {
    const auto appear = CoopBoss::AppearBodies(room);
    return appear.empty() ? CoopBoss::Bodies(room) : appear;
}
// The place in front of `room`'s boss door, outside.
inline CoopDbno::Vec3 BeforeBossDoor(const CoopBoss::Room& room) {
    const CoopLiveEvents::BossDoor* door = CoopLiveEvents::BossDoorOf(room.index);
    if (door == nullptr) return {};
    const float toward = (room.centre_x - door->x) * door->forward_x + (room.centre_z - door->z) * door->forward_z;
    const float out = toward > 0.0f ? -CoopHvSpirit::kDoorOutM : CoopHvSpirit::kDoorOutM;
    return {door->x + out * door->forward_x, door->y + 0.5f, door->z + out * door->forward_z};
}

// hv-spirit-boss-door: the one door a spirit opens by hand. A door held as boss_not_made is asked by nothing else: only
// Link's own A there makes the boss in our game, and a spirit's A was never the game's, so it waited outside for good.
// So at that door (NearDoor) A at the door's prompt is the game's: Link's own act, as a climb (sp::Yield), and the door's
// event leads him in. Any other door is flown through, never opened.
inline bool AOpensHeldDoor(BossDoorHold hold, std::uint32_t do_action) {
    namespace action = CoopEnemyForms::action;
    return hold == BossDoorHold::boss_not_made &&
           (do_action == action::kOpenDoor || do_action == action::kOpenShutter || do_action == action::kOpenForEvent);
}
// Whether `at` is in front of that door, near enough for its prompt (wider than PassDoor's reach: Link is on foot).
inline constexpr float kDoorAskM = 3.0f;
inline bool NearDoor(const CoopHvSpirit::Door& door, const CoopDbno::Vec3& at) {
    const float dx = at[0] - door.foot[0], dy = at[1] - door.foot[1], dz = at[2] - door.foot[2];
    return dx * dx + dz * dz <= kDoorAskM * kDoorAskM && dy >= -1.0f && dy <= CoopHvSpirit::kDoorHighM;
}
inline constexpr std::string_view kHeldDoorLine = "Only A opens this boss door: sink to the floor (B), then press A";

// A door from its actor's place (+0x31c) and rotation rows (+0x328): through it is the actor's forward (the third
// column, as CoopFormCopies::YawDegrees reads it), along the ground. None: no forward along the ground.
// Whether it is a boss door is told by its place (BossRoomBehind).
inline std::optional<CoopHvSpirit::Door> DoorOf(const std::array<float, 3>& at, const std::array<float, 9>& rows) {
    const float fx = rows[2], fz = rows[8];
    const float len = std::sqrt(fx * fx + fz * fz);
    if (!std::isfinite(len) || len < 0.1f) {
        return std::nullopt;
    }
    CoopHvSpirit::Door d;
    d.foot = {at[0], at[1], at[2]};
    d.face_x = fx / len;
    d.face_z = fz / len;
    return d;
}

// Any thread: we are a spirit now (the mode on, our side Villain, no form on), as of the last Frame.
bool Active() noexcept;
// A Villain has no life of his own (docs/heroes-villains.md "A Villain has no hearts"): with the mode on and our side
// the Villains', nothing takes our Link's hearts. Any thread.
bool NoLifeOfOurOwn();
// Such a Villain who is in no living enemy: no hearts on any screen (in an enemy: that enemy's life). Any thread.
bool NoHeartsShown();
// The pad thread, before CoopEnemyFormsGame::OnPad (coop_hookshot.cpp): a spirit's buttons (SpiritPad); the asks
// are kept for Frame, and X or B alone gives the game a pushed stick (CoopHvSpirit::Lift). Not a spirit: `buttons` as they are.
std::uint64_t OnPad(std::uint64_t buttons, std::int32_t stick[4]) noexcept;
// The chat lines since the last call (the buttons line on becoming a spirit). Any thread.
std::vector<std::string> TakeLines();
// The objects walk (coop_objects.cpp), each walk: the actors and their names; the door candidates are kept.
void NoteActors(const std::unordered_map<std::uint64_t, std::pair<std::string, std::uint64_t>>& names);
// Network thread, from the session's on_event: the others' BOSS_ROOM, kept while the mode is on.
void OnEvent(const coop::net::Event& event);
// Present thread, each frame, after CoopEnemyFormsGame::Frame (its SetOurs(false) is overridden here while a spirit).
// `free`: the game runs, our Link is in no event or menu. `session` null: not connected.
void Frame(Core::System& system, std::uint64_t main_base, const std::optional<std::string>& scene,
           const std::optional<coop::protocol::Vec3>& position, std::optional<coop::protocol::Age> age, bool free,
           coop::host::Session* session, std::uint64_t server_now_us);

}  // namespace CoopHvSpiritGame
