// SPDX-License-Identifier: GPL-3.0-or-later
//
// Heroes vs Villains (docs/heroes-villains.md "The spirit: a fairy" and "The spirit's movement"), the pure part: when
// the spirit goes to a Hero, the hop button, the hearts held for a Villain, its flight, its way through doors and what
// its A reaches. No game: the glue (MVP step 3, not built) feeds each frame in, ends the form on `release`, moves our
// Link with CoopTeleport::Beside(hop_to) and writes `set_life` back. The fairy is drawn where our hidden Link is: his
// own controller flies, so the game's walls and floors hold the spirit as they do Link.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "coop_dbno.h"
#include "coop_lift_player.h"

namespace CoopHvSpirit {

inline constexpr std::uint64_t kLeaveHitMs = 3000;  // no leave this soon after a hit (the server's rule too)
inline constexpr std::uint64_t kHoldMs = 500;    // the leaving press still held this long: also hop to a Hero
inline constexpr std::uint64_t kRetryMs = 2000;  // a move refused or failed (the Hero is busy): again after this
// A322: a hop whose scene change the game never took: no hop at all for this long. What the game still holds of it (an
// event asked late, its load) comes first; a hop asked into that stays black.
inline constexpr std::uint64_t kGaveUpMs = 5000;
inline constexpr float kBesideM = 8.0f;          // this near a Hero in our scene, a spirit is beside one already
inline constexpr float kFlyMps = 7.0f;           // flight along the ground
inline constexpr float kRiseMps = 4.0f;          // flight up or down
inline constexpr float kStickDead = 0.15f;
// A door is flown through from this near its middle plane, this far to each side and this high over its foot.
inline constexpr float kDoorReachM = 1.2f;
inline constexpr float kDoorHalfM = 2.0f;
inline constexpr float kDoorHighM = 4.0f;
inline constexpr float kDoorOutM = 1.8f;         // put this far past the plane (over kDoorReachM: no pass back)

// The spirit is on for a Villain who is not in an enemy and not in a carry of players: carried (or our input still
// off from one), or our Link holding another player. As an enemy form refuses to start while carried
// (coop_enemy_forms_game.cpp), the spirit waits until the carry ends; once on, no lift starts (FormedForLift).
inline bool SpiritOn(bool villain, bool formed, bool carried, bool carrying) {
    return villain && !formed && !carried && !carrying;
}

// A402: whether our game starts no story scene now (a Villain changes no story flag): a Villain in a session who is
// not in an enemy (there Link's area sensor takes no hit, so a story area does not see him).
inline bool Storyless(bool villain, bool in_session, bool formed) { return villain && in_session && !formed; }

// The forms button as Spirit::Step reads it (Input::button): seen in an enemy too, or the press that leaves the enemy,
// still down when the spirit comes on, looks like a new press and also hops (fix-hv-stuck-form).
inline bool ButtonSeen(bool villain, bool formed, bool active, bool yielding, bool held) {
    return held && ((villain && formed) || (active && !yielding));
}

// The spirit's fairy for the other games (CoopFormCopiesGame::SetOurs, sent as PLAYER_FORM): on while the spirit is
// on; off once, on the frame the spirit ends, unless an enemy form took over (the forms' frame says ours then). With
// Enemy forms off the forms' frame does not run, so nothing else turns the fairy off: without the off the others
// keep our Link hidden behind a fairy that is gone (fix-hv-reshow).
enum class FairyOurs { leave, on, off };
inline FairyOurs FairyOursStep(bool active, bool was_active, bool formed) {
    if (active) return FairyOurs::on;
    if (was_active && !formed) return FairyOurs::off;
    return FairyOurs::leave;
}

struct Input {
    std::uint64_t now_ms = 0;
    bool villain = false;    // our side, with the mode on
    bool formed = false;     // in an enemy
    bool free = false;       // can be moved now: our Link in the game, no event, menu, load or trip under way
    bool button = false;     // the forms button (CoopEnemyForms::OpenerNow: a stick pressed in), as held
    bool thrown_out = false; // one frame: the enemy we were in died
    bool void_out = false;   // one frame: our Link fell out of the world
    bool boss_room_alone = false;  // our Link is in a boss room with a living boss and no Hero
    std::optional<std::int32_t> life;  // our Link's
    std::optional<std::int32_t> life_max;  // ... and the most he can have (0 or none: not known)
    bool life_owed = false;  // down but not out still has his life (CoopDbno::OurLifeOwed): not one to hold
    std::optional<std::uint64_t> hit_at_ms;  // when the enemy we are in last took a hit
    // How the last move asked went, once known (CoopTeleport::TakeRespawnMove).
    std::optional<bool> moved;
    bool gave_up = false;  // one frame: that move's scene change was given up (CoopTeleport::TakeGaveUp)
    std::uint32_t hop_wait_ms = 0;     // the host's "Wait between hops" (hv_hop_s)
    // The Heroes only (the caller leaves the Villains out).
    std::span<const CoopDbno::Teammate> heroes;
    std::optional<std::string> scene;
    CoopDbno::Vec3 position{};
    std::optional<coop::protocol::Age> age;
};

// Why a spirit's own press hopped nowhere.
enum class HopRefused : std::uint8_t { none, wait, no_hero };

struct Output {
    bool release = false;       // leave the enemy now
    std::uint8_t hop_to = 0;    // move our Link beside this player now (0: nobody)
    std::uint32_t wait_ms = 0;  // the button was pressed during a wait (hop, or leaving after a hit): how long is left
    HopRefused refused = HopRefused::none;  // a spirit's press that moves nobody: said in the chat (HopLine)
    std::optional<std::int32_t> set_life;  // put our Link's life back to this
};

class Spirit {
public:
    Output Step(const Input& in);
    // The Hero we last went to (0: none).
    std::uint8_t At() const { return at_; }

private:
    bool was_villain_ = false;
    bool was_button_ = false;
    bool to_nearest_ = false;   // owed: a move to the nearest Hero (we start beside one)
    bool asked_auto_ = false;   // the move under way is such a one
    std::optional<std::uint64_t> hold_since_;  // the press that left the enemy is still down
    std::uint64_t retry_at_ = 0;
    bool last_auto_ = false;        // the last hop was owed, not a press
    std::uint64_t pause_until_ = 0;  // kGaveUpMs after a hop given up: neither a press nor an owed move
    std::optional<std::uint64_t> hopped_at_;   // the last hop: the wait runs from it
    // design-hv-villain-world-0143 V1 (Q3, row 941 "enemies in the room respawn"): the move owed is the side pick's
    // own. A Hero in our scene then: nobody moves (a move into another dungeon room loads it and drops ours, whose
    // enemies the game makes again). A throw-out, a fall, a held press or a boss room owe a real move all the same.
    bool pick_ = false;
    // Our Link's life when we became a Villain. A Villain has no life of his own (his life is the enemy's he is in), so
    // any change of it is put back, in an enemy or not, after a loaded save too, and once more on being a Hero again.
    std::optional<std::int32_t> held_life_;
    std::uint8_t at_ = 0;
};

// design-hv-villain-world-0143 V1 (rows 941 942): the spirit YIELDS while the game owns our Link: in an event or a
// menu (a text box, a shop, a pickup's text: closed with the game's own A / B) and during one of Link's own acts
// started by A at a Climb or Crawl prompt (a ladder, a vine, a crawlspace). Yielding, the whole pad goes to the game,
// no speed of ours is written, the fairy rides along. In an act his controller is not in the Free move state and his
// gravity is 1, Link hidden and no-hit; an event or a menu leaves all that as it was (BodyHold).
// An act lasts until his main verb has been one of the ground's (CoopBoss::MovableVerb) for kActGroundFrames frames
// after leaving it, or kActNeverMs when it never left the ground (the climb did not start).
// The game also starts a climb by itself, when Link moves into vines, a ladder or a ledge: refused in flight (ClimbAsk).
// One that is on all the same (made a spirit while on a ladder) is an act too, so its own buttons work. Let go in the
// air, the act is over at once: hidden and with weight he would fall through the floor.
inline constexpr int kActGroundFrames = 10;
inline constexpr std::uint64_t kActNeverMs = 1000;
// After a load (another scene, or the scene unread for kArrivalBlankMs and back) the spirit yields too, until the event
// the game plays on arrival is over: free, then the event, then free again; kArrivalMs free with no event ends it. He
// hovers meanwhile (WantsFlight). The pad stays the spirit's (PadIsGames), so A still opens and takes nothing.
inline constexpr std::uint64_t kArrivalMs = 4000;
inline constexpr std::uint64_t kArrivalBlankMs = 250;
enum class YieldWhy : std::uint8_t { none, event_or_menu, act, arrival };
// Yielding, the whole pad goes to the game (not on arrival).
constexpr bool PadIsGames(YieldWhy why) {
    return why == YieldWhy::event_or_menu || why == YieldWhy::act;
}
// Whether a spirit has no weight (the Free move state and gravity 0) while no event or menu has him. Hidden he is no-hit,
// and no-hit with gravity on he falls through the floor, so only his own climb or crawl has gravity. On arrival he had it
// too, and the arrival's event then kept him so (BodyHold): he fell until it was over (lane NEXT2-275).
constexpr bool WantsFlight(bool active, YieldWhy why) {
    return active && why != YieldWhy::act;
}
// NEXT2-275: flying into vines, he grabbed them, and neither X nor B freed him: the climb held his place. What becomes of
// the game's ask for main-slot verb `asked` on a spirit's Link (the action-verb wrap): in flight a climb (vines, a
// ladder, a ledge) becomes the game's Wait, or is answered as taken when he waits already, as for a carried Link
// (CoopLiftPlayer::HeldVerb). `refuses`: in flight, no event, menu or act of his own, no A just pressed at a prompt.
CoopLiftPlayer::HeldAsk ClimbAsk(bool refuses, std::int32_t asked, std::int32_t main_now);
// NEXT343: at vines the game's picker names no action: Link climbs them by walking in. So a refused grab of vines or a
// ladder is the offer itself: for kClimbOfferMs after it the Climb prompt is shown and A starts the climb. A ledge's
// grab is none (he flies over it).
inline constexpr std::uint64_t kClimbOfferMs = 500;
constexpr bool OffersClimb(std::int32_t verb) { return verb == 70 || verb == 71; }  // Climb (vines), ClimbLadder
constexpr bool ClimbOffered(std::uint64_t refused_ms, std::uint64_t now_ms) {
    return refused_ms != 0 && now_ms < refused_ms + kClimbOfferMs;
}
std::string_view YieldName(YieldWhy why);
struct YieldInput {
    std::uint64_t now_ms = 0;
    bool spirit = false;    // a spirit this frame (SpiritOn)
    bool free = false;      // no event, no menu (the frame's own `free`)
    bool a_act = false;     // A pressed (an edge) while the game's A would climb or crawl (AReachesGame)
    bool movable = true;    // our Link's main verb is one of the ground's (CoopBoss::MovableVerb; unread: true)
    bool climbing = false;  // the main verb is a climb's (CoopEnemyForms::LinkAt::climb)
    bool in_air = false;    // ... or one of the air's (LinkAt::air)
    bool void_out = false;  // one frame: our Link fell out of the world
    std::string_view scene;  // the scene we are in, also when no spirit; empty: unread (a load)
};
class Yield {
public:
    YieldWhy Step(const YieldInput& in);
    bool InAct() const { return act_; }
    // Loads landed so far (counted as the new scene is first read): each took our fairy's actor with it.
    std::uint32_t Arrivals() const { return arrivals_; }

private:
    bool act_ = false;
    bool left_ground_ = false;
    bool climbed_ = false;
    int ground_frames_ = 0;
    std::uint64_t act_from_ms_ = 0;
    // The arrival is followed whether or not we are a spirit: one can start between the load and its event.
    void StepArrival(const YieldInput& in);
    enum class Arrival : std::uint8_t { none, loading, landed, event };
    Arrival arrival_ = Arrival::none;
    std::string scene_;
    std::uint32_t arrivals_ = 0;
    std::optional<std::uint64_t> blank_from_ms_;
    std::uint64_t landed_ms_ = 0;
};

// A324 (lane NEXT2-257: made a Villain with a text box open, he fell through the floor until it closed): what the
// spirit does to our Link's own body (hidden and no-hit; flight = the Free move state and gravity 0) never changes
// while an event or a menu has him. He stays what he was as it opened: a Hero made a Villain stands there as the game
// has him, a flying spirit hovers, one on a ladder or in a crawlspace keeps it, one who is a Hero again is given back
// once it is over. Hidden and not on such a climb he is always in flight, where nothing pulls him down: also when the
// possession or the climb ends under the event, or a load brings a new Link.
// One kind of event is the exception: one that waits until our Link stands on the ground (GroundNeed below). He hangs in
// the air with no weight, so it would never go on.
struct BodyWant {
    bool hide = false;
    bool fly = false;
    bool operator==(const BodyWant&) const = default;
};
class BodyHold {
public:
    // Once a frame. `event`: an event or a menu. `formed`: an enemy form of ours started or live (its own anchor has
    // Link). `arrivals`: Yield::Arrivals. `want`: this frame's state were there no event. `ground`: the event waits for
    // him to stand (GroundNeed): he is the game's whole while it runs, seen too. No-hit with gravity on he falls through
    // the floor, and the anchor hides him and makes him no-hit as one. `climbs`: he is on a ladder or in a crawlspace.
    BodyWant Step(bool event, bool formed, std::uint32_t arrivals, BodyWant want, bool ground = false,
                  bool climbs = false) {
        if (!event) {
            now_ = want;
            stood_ = false;
        } else if (formed) {
            now_.fly = false;
        } else if (ground) {
            stood_ = stood_ || now_.hide;
            now_ = {};
        } else if (stood_) {
            // Its load came with an event still on: the new Link, if he is still to be hidden, flies.
            now_ = {want.hide, want.hide};
            stood_ = false;
        } else if (now_.hide && (!climbs || arrivals != arrivals_)) {
            now_.fly = true;
        }
        arrivals_ = arrivals;
        return now_;
    }
    // Something of ours is still on him.
    bool Held() const { return now_.hide || now_.fly; }

private:
    BodyWant now_;
    bool stood_ = false;  // `ground` took our hiding off him in this event
    std::uint32_t arrivals_ = 0;
};

// The game's events that go on only once our Link stands on the ground (read in its event flows). A map change's
// (Dm_SY_BancChangeGo and its variants) asks his state again and again with no time-out: a spirit high up hung in it
// for good (NEXT309). The others wait the same way, or up to 600 frames, at a grotto's way in, the Shadow Temple's boss
// room after its boss, Navi's words on leaving a dungeon and a switch in Jabu-Jabu.
enum class GroundEvent : std::uint8_t { no, map_change, other };
inline constexpr GroundEvent GroundEventOf(std::string_view name) {
    if (name.find("BancChangeGo") != std::string_view::npos) return GroundEvent::map_change;
    for (const std::string_view n : {"HidingHole_Entry_01", "BossRoomIn_AfterBossWin", "Navi_LeaveDungeon",
                                     "InsideJabuJabuBellyRoom14StepSwitch_Under"}) {
        if (name.ends_with(n)) return GroundEvent::other;
    }
    return GroundEvent::no;
}
// Whether the event that has our Link is one of them: from the frame the game took its request until it is over (a map
// change's: until the load, after which a new Link flies again).
class GroundNeed {
public:
    // The request can be read some frames before its event is seen to run, so a few free frames do not end it.
    static constexpr int kFreeFrames = 10;
    void Asked(std::string_view name) {
        if (const GroundEvent e = GroundEventOf(name); e != GroundEvent::no) {
            now_ = e;
            free_ = 0;
        }
    }
    // Once a frame, before this frame's Asked.
    void Step(bool event, std::uint32_t arrivals) {
        free_ = event ? 0 : std::min(free_ + 1, kFreeFrames);
        if (free_ == kFreeFrames || (now_ == GroundEvent::map_change && arrivals != arrivals_)) now_ = GroundEvent::no;
        arrivals_ = arrivals;
    }
    bool On() const { return now_ != GroundEvent::no; }

private:
    GroundEvent now_ = GroundEvent::no;
    int free_ = 0;
    std::uint32_t arrivals_ = 0;
};
// Our own Navi is not drawn beside our fairy (the "Fairy" look): two fairies showed. Her picture only
// (coop_hv_navi.h). In the "Navi" look she is the spirit, and in an enemy she flies with the form.
inline constexpr bool HidesOurNavi(bool spirit_on, bool navi_look) { return spirit_on && !navi_look; }

// Frames a spirit's speed is held at 0 as he starts to yield in flight, so the last push does not carry him on; then
// the speed is the game's (an event may walk him).
inline constexpr int kHoverFrames = 10;
// One frame of that count (0: the spirit flies, or nothing of ours holds him up). By the flight, not by the yield: a
// Villain made a Hero under an event is no spirit any more, and his flight is held until it is over (BodyHold).
inline constexpr int HoverStep(int hover, bool fly, bool active, bool yield) {
    return !fly || (active && !yield) ? 0 : std::min(hover + 1, kHoverFrames + 1);
}
// Whether his speed is ours to write this frame.
inline constexpr bool WritesSpeed(int hover, bool fly) { return fly && hover <= kHoverFrames; }

// The spell of our fairy (its PLAYER_FORM epoch and its body's key). A new one for each spirit, and for a spirit after
// each load (A314): the load deletes the fairy's actor, and a body's key is made once (CoopSpawn::Director), so under
// the old one no screen had a fairy again until the next possession.
class Spell {
public:
    // Once a frame; the spell in force (0: none yet).
    std::uint32_t Step(bool spirit, std::uint32_t arrivals) {
        if (spirit && (!was_ || arrivals != arrivals_)) ++spell_;
        was_ = spirit;
        arrivals_ = arrivals;
        return spell_;
    }

private:
    bool was_ = false;
    std::uint32_t arrivals_ = 0;
    std::uint32_t spell_ = 0;
};

// The chat line a player gets on becoming a spirit (Q5: no automatic rise on stairs or ledges, X rises).
// Two lines: each one banner page.
inline constexpr std::string_view kButtonsLine = "Spirit: stick flies, X up, B down, left stick press hops to a Hero";
inline constexpr std::string_view kClimbLine = "Spirit: A goes up a ladder or through a crawlspace";
// After it, with Malice spawns on (design-hv-open-options-0152 M2).
inline constexpr std::string_view kRaiseLine = "Spirit: Y beside an enemy raises one more of it (Malice)";
inline constexpr std::uint64_t kButtonsLineGapMs = 30000;  // (not again this soon: every possession's end is one)

// The chat line of a refused press (fix-hv-spirit-hop-silent-0152); empty: none. At most one in kHopLineGapMs.
std::string HopLine(const Output& out);
inline constexpr std::uint64_t kHopLineGapMs = 1000;

// design-hv-villain-world-0143 L2 (row 941: what a side change did), said once kSideLineMs after it.
inline constexpr std::uint64_t kSideLineMs = 2000;
struct SideMove {
    std::uint8_t player = 0;
    float distance_m = 0.0f;
    bool same_scene = false;
};
std::string SideLine(bool villain, const std::optional<SideMove>& moved, std::size_t count_before,
                     std::size_t count_after, std::size_t enemies_before, std::size_t enemies_after);

// The speed the stick (x right, y forward, each -1..1), X (`up`) and B (`down`) ask for, in m/s. `forward_x`,
// `forward_z`: the camera's way along the ground, length 1.
CoopDbno::Vec3 Velocity(float stick_x, float stick_y, float forward_x, float forward_z, bool up, bool down);

// A291: X and B, by place. The character controller gives our Link no height, whatever speed or up input it is given (lanes
// NEXT2-105, NEXT250, NEXT283: X held, height 0.000). So each game frame X or B is held his height goes one step on from
// where he IS, through the game's own setter (kit hv-281: X rose 3.80 m in 1.3 s, and he stayed there). That setter knows
// no floor or ceiling (the same kit went through both), so the game's own ray (coop_ground_ray.h) is cast first and the
// step ends at what it hits. No height is kept; with X and B let go nothing is written.
inline constexpr std::uint64_t kRiseStepMaxMs = 50;  // a longer frame (a hitch, a load) moves no more than this
class Rise {
public:
    // Each game frame: his height now and the speed asked (m/s, up +). The height to put him at, or nothing.
    std::optional<float> Step(float y, float speed, std::uint64_t now_ms);

private:
    std::optional<std::uint64_t> last_ms_;  // the last frame of this press
};
// The ray for a step from height `y` to `to`: from the middle of his body to past his head, or past his feet, there.
inline constexpr float kRayMiddleM = 0.5f;  // over his feet
inline constexpr float kRayHeadM = 1.8f;    // the grown Link's height; the young one stops a little lower
inline constexpr float kRayGapM = 0.05f;    // left between him and what was hit
struct RiseRay {
    float from = 0.0f, to = 0.0f;  // heights
};
RiseRay RayOf(float y, float to);
// The height the step ends at: `to`, or short of the hit at `fraction` of the ray. Nothing: no room, he stays.
std::optional<float> RiseTo(float y, float to, bool hit, float fraction);
// NEXT323: a wall that leans over him (or out under him) is in the way of the same ray, and taken for a ceiling it left
// him with no X and no B beside it. A step held by a hit steeper than kSteepNormalY goes aside instead, away from the
// wall and no further than the next step needs; the height is still only ever what a ray found free.
inline constexpr float kSteepNormalY = 0.7f;  // a floor or a roof is flatter than 45 degrees: he stays at it
inline constexpr float kSlideMinM = 0.02f, kSlideMaxM = 0.2f;  // a frame
inline constexpr float kSlideBodyM = 0.3f;    // kept from what is beside him on the way
struct Slide {
    float x = 0.0f, z = 0.0f;
};
// How far aside for the step from `y` to `to`, for a hit at `fraction` with the surface's `normal`. Nothing: a floor or
// a roof, or no answer.
std::optional<Slide> SlideOf(float y, float to, float fraction, const CoopDbno::Vec3& normal);
// Where the ray for a slide ends, from the middle of his body.
Slide SlideReach(const Slide& s);
// The slide along what that ray hit instead of into it. Nothing: no way left.
std::optional<Slide> SlideAlong(const Slide& s, const CoopDbno::Vec3& normal);

// NEXT343: X with the stick into a wall went through it, a little each frame. His controller holds the stick's way only
// until our setter puts him where he is that frame, pressed into the wall or not. So before each step up or down one
// ray goes along the ground from the place the last step found free (`free`) to where the walk has brought him and
// kSlideBodyM on along the stick. What it hits holds him that far off, on the side he came from.
inline constexpr float kWalkJumpM = 1.0f;  // further than a frame's walk: he was moved (a door, a hop), no wall between
// A frame longer than 1 m of flight takes (0.14 s) walks him further than that, through a wall too: then the walk may be
// as long as the last two frames of the press were (his controller moves him before or after our step), and no more than
// kWalkHitchMaxMs of them. Frames of the usual length leave it at kWalkJumpM, so a door's or a hop's move is still one.
inline constexpr std::uint64_t kWalkHitchMaxMs = 1000;
class WalkReach {
public:
    // Each frame of X or B: how far his walk may have brought him since the last one, in m.
    float Step(std::uint64_t now_ms);
    void Reset() { *this = {}; }  // let go

private:
    std::optional<std::uint64_t> last_ms_;
    std::uint64_t before_ms_ = 0;  // the length of the frame before
};
struct RayHit {
    bool hit = false;
    float fraction = -1.0f;
    CoopDbno::Vec3 normal{};
};
struct Wall {
    CoopDbno::Vec3 at{};         // the hit
    CoopDbno::Vec3 normal{};     // as the ray gave it
    float out_x = 0.0f, out_z = 0.0f;  // along the ground, length 1, to the side he came from (0, 0: none)
};
struct HeightAsk {
    CoopDbno::Vec3 at{};                 // his feet now
    float to = 0.0f;                     // the height asked
    std::optional<CoopDbno::Vec3> free;  // where the last step of this press left him
    float stick_x = 0.0f, stick_z = 0.0f;  // the speed asked along the ground
    float reach = kWalkJumpM;              // WalkReach: further from `free` than this, he was moved
};
struct HeightEnd {
    CoopDbno::Vec3 at{};       // where he is put, and the next step's `free`
    bool put = false;          // not where he is: to be written
    bool aside = false;        // he went aside from a leaning wall
    std::optional<Wall> wall;  // what holds him along the ground
    RayHit rise;               // the ray up or down
};
// The ray's start and end along the ground (the middle of his body); nothing: neither moved nor asked to.
struct WalkRay {
    CoopDbno::Vec3 from{}, to{};
};
std::optional<WalkRay> WalkRayOf(const HeightAsk& ask);
Wall WallOf(const WalkRay& ray, const RayHit& hit);
// Where that wall leaves him: kSlideBodyM off it, along it as far as he walked.
CoopDbno::Vec3 HeldOff(const Wall& wall, const CoopDbno::Vec3& at);
// The stick's speed without its part into the wall.
CoopDbno::Vec3 AlongWall(const Wall& wall, const CoopDbno::Vec3& speed);

// One step of X or B. `io.Cast(ctx, from, to, then)` asks one ray and calls then(ctx, RayHit) with its answer (never
// when there is none: nothing moves), `io.End(ctx, HeightEnd)` is told the end. In the game each answer comes a call later.
template <class Io, class Ctx>
class HeightStep {
public:
    static void Run(Io& io, Ctx& ctx, const HeightAsk& ask) {
        const auto ray = WalkRayOf(ask);
        if (!ray) return Up(io, ctx, ask, ask.at, {});
        io.Cast(ctx, ray->from, ray->to, [&io, ask, ray = *ray](Ctx& now, const RayHit& h) {
            if (!h.hit) return Up(io, now, ask, ask.at, {});
            const Wall wall = WallOf(ray, h);
            const CoopDbno::Vec3 off = HeldOff(wall, ask.at);
            // The way there from the free place (a corner's other wall): held there too, he stays at the free place.
            const Slide way{off[0] - ray.from[0], off[2] - ray.from[2]};
            const CoopDbno::Vec3 back{ray.from[0], ask.at[1], ray.from[2]};
            if (way.x * way.x + way.z * way.z < 1e-6f) return Up(io, now, ask, back, wall);
            const Slide reach = SlideReach(way);
            io.Cast(now, ray.from, {ray.from[0] + reach.x, ray.from[1], ray.from[2] + reach.z},
                    [&io, ask, wall, off, back](Ctx& then, const RayHit& other) {
                        Up(io, then, ask, other.hit ? back : off, wall);
                    });
        });
    }

private:
    static void Up(Io& io, Ctx& ctx, const HeightAsk& ask, const CoopDbno::Vec3& at, const std::optional<Wall>& wall) {
        const RiseRay ray = RayOf(at[1], ask.to);
        const CoopDbno::Vec3 from{at[0], ray.from, at[2]};
        io.Cast(ctx, from, {at[0], ray.to, at[2]}, [&io, ask, at, from, wall](Ctx& now, const RayHit& h) {
            HeightEnd end;
            end.at = at;
            end.wall = wall;
            end.rise = h;
            const auto y = RiseTo(at[1], ask.to, h.hit, h.fraction);
            if (y) end.at[1] = *y;
            end.put = end.at != ask.at;
            const auto slide = h.hit && y != ask.to ? SlideOf(at[1], ask.to, h.fraction, h.normal) : std::nullopt;
            if (!slide) return io.End(now, end);
            Aside(io, now, from, end, *slide, true);
        });
    }
    // The way aside first, from the middle of his body: what is there turns the slide along it once (a corner), and a
    // second hit ends it. `end` is what is told without it.
    static void Aside(Io& io, Ctx& ctx, const CoopDbno::Vec3& from, const HeightEnd& end, const Slide& slide, bool turn) {
        const Slide reach = SlideReach(slide);
        io.Cast(ctx, from, {from[0] + reach.x, from[1], from[2] + reach.z},
                [&io, from, end, slide, turn](Ctx& now, const RayHit& h) {
                    if (!h.hit) {
                        HeightEnd moved = end;
                        moved.at[0] += slide.x;
                        moved.at[2] += slide.z;
                        moved.put = moved.aside = true;
                        return io.End(now, moved);
                    }
                    const auto along = turn ? SlideAlong(slide, h.normal) : std::nullopt;
                    if (!along) return io.End(now, end);
                    Aside(io, now, from, end, *along, false);
                });
    }
};

// What a frame does with our own fairy (the PLAYER_FORM said and the copy on our game). A spirit whose place is not
// known this frame (a load) keeps both as they are: only leaving the spirit clears them.
enum class FairyStep : std::uint8_t { keep, show, clear };
inline FairyStep FairyStepOf(bool active, bool has_position, bool was_active) {
    if (active) return has_position ? FairyStep::show : FairyStep::keep;
    return was_active ? FairyStep::clear : FairyStep::keep;
}

struct Door {
    CoopDbno::Vec3 foot{};              // the middle of the doorway, at its floor
    float face_x = 0.0f, face_z = 1.0f; // through the doorway, along the ground, length 1
    bool boss = false;                  // a boss door, or a boss room beyond
};

// Where a spirit flying into `door` comes out, or nothing. `at`: our Link; `asked`: the speed the pad asks for (the
// closed door has stopped the real one). The door itself is never touched. A boss door lets it through only while a
// Hero is in that boss room.
std::optional<CoopDbno::Vec3> PassDoor(const Door& door, const CoopDbno::Vec3& at, const CoopDbno::Vec3& asked,
                                       bool hero_in_boss_room);

// Whether a spirit's A reaches the game, by what the game says A would do (CoopEnemyForms::action): a climb or a
// crawl only. Doors are flown through, never opened; never a talk, a chest, a lift or an event's door, and never a
// roll (no prompt), so a spirit uses no key and breaks nothing.
bool AReachesGame(std::uint32_t do_action);

// Whether the game's action prompt is hidden on a spirit's screen (A295: 'Pick Up' beside another player, 'Open' at a
// door). Our hidden Link's picker still finds what is near him, but the spirit's A does not reach the game: the prompt
// is shown only where A does (`a_reaches`), and while the spirit yields (the game's own event, menu or climb).
constexpr bool HidesPrompt(bool active, bool yielding, bool a_reaches) { return active && !yielding && !a_reaches; }

// fix-hv-barrier2 (lane NEXT2-114: held at the z -85 wall with no "stuck at" line). Held is judged by the way made along
// the ask, not by standing still: pushed into a wall, our Link slides along it (x -3 to 4 there), so his place never
// stayed within 0.1 m and the old test never said anything. A window of kStuckMs that made less than kStuckShare of
// the asked way is said once, until a window makes its way again or the ask turns.
inline constexpr std::uint64_t kStuckMs = 1500;
inline constexpr float kStuckShare = 0.25f;
inline constexpr float kStuckTurn = 0.9f;  // the ask's way changed more than this (cosine): a new window
class Stuck {
public:
    // Each frame while a spirit: our Link's place and the speed asked (m/s: the stick along the ground, X or B as y).
    // The window's length in ms, the first time a window is held; nothing otherwise.
    std::optional<std::uint64_t> Step(std::uint64_t now_ms, const CoopDbno::Vec3& at, const CoopDbno::Vec3& asked);
    // No ask, not a spirit: the next ask starts a new window.
    void Reset() { from_.reset(), said_ = false; }

private:
    std::optional<CoopDbno::Vec3> from_;
    CoopDbno::Vec3 way_{};  // the ask's way, length 1
    float speed_ = 0.0f;
    std::uint64_t since_ms_ = 0;
    bool said_ = false;
};

}  // namespace CoopHvSpirit
