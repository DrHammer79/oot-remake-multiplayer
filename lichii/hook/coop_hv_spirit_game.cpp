// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_hv_spirit_game.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

#include <fmt/format.h>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop/protocol/scene_place.hpp"
#include "coop_boss.h"
#include "coop_boss_scenes.h"  // hv-spirit-all-doors: LoneRooms
#include "coop_caller_orders.h"
#include "coop_dbno_body.h"
#include "coop_dbno_game.h"
#include "coop_enemy_forms.h"  // design-form-buttons-0143: the forms button (OpenerBit)
#include "coop_fairy.h"
#include "coop_form_anchor.h"
#include "coop_form_camera.h"
#include "coop_form_copies.h"
#include "coop_form_copies_game.h"
#include "coop_ground_ray.h"
#include "coop_heroes_villains_game.h"
#include "coop_hv_navi.h"
#include "coop_hv_mode.h"
#include "coop_hv_side.h"
#include "coop_hv_side_game.h"
#include "coop_life_gauge.h"
#include "coop_lift_player.h"
#include "coop_lift_player_game.h"
#include "coop_lift_prompt.h"
#include "coop_objects.h"
#include "coop_puppet.h"
#include "coop_spawn.h"
#include "coop_svc.h"
#include "coop_teleport_game.h"

namespace CoopHvSpiritGame {
namespace {

namespace proto = coop::protocol;
namespace sp = CoopHvSpirit;
namespace cg = CoopLiftPlayer::carried_gravity;
namespace tv = CoopLiftPlayer::thrown_velocity;
namespace body = CoopDbno::Body::addr;

constexpr std::uint32_t kUnseenKey = 0xC0DB0D02u;  // our own key in our Link's emitter (down but not out's is ..01)
constexpr std::uint64_t kBlockVelocity = 0;        // the block: 3 floats, then the key
constexpr std::uint64_t kBlockKey = 12;
constexpr std::uint64_t kBlockRay = 16;  // then the ray of X and B
constexpr std::uint64_t kBlockBytes = kBlockRay + CoopGroundRay::kBytes;
constexpr std::uint64_t kPromptSet = 0x340bdf0;    // main+: bool (action, mode), the HUD's action prompt
constexpr std::uint64_t kPromptClear = 0x444a90;   // main+: (mode), only a prompt set with that mode
constexpr std::uint64_t kPromptMode = 1;           // an event's (0: the Player step's)
constexpr std::uint64_t kEpochBase = 0x40000000;   // our fairy's PLAYER_FORM epochs (the forms' own are small)
constexpr std::uint64_t kDoorGapMs = 1000;         // after a pass through a door: none again this soon
constexpr std::uint64_t kHeldLineMs = 5000;        // held at a boss door: said again after this

void Say(const std::string& text) {
    LOG_INFO(Core, "coop: hv spirit: {}", text);
}

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

struct Shared {
    std::atomic<bool> active{false};
    // fix-hv-link-never-shown-0143: our Link kept hidden (CoopFormAnchor::SpiritHidesLink): flying, or a Villain's
    // possession started or live (Frame's).
    std::atomic<bool> hide{false};
    std::atomic<bool> fly{false};  // the Free move state and gravity 0 (A324: hide and fly are sp::BodyHold's)
    std::atomic<bool> hide_navi{false};  // our own Navi not drawn (sp::HidesOurNavi)
    // Heroes vs Villains on, or a spirit still to undo (Frame's): off, the caller does nothing (Solo and plain co-op).
    std::atomic<bool> on{false};
    // The pad thread's.
    std::atomic<std::uint64_t> buttons{0};
    std::atomic<bool> opener{false};  // the forms button down, in an enemy too (sp::ButtonSeen)
    std::atomic<std::int32_t> stick_x{0}, stick_y{0};
    std::atomic<std::uint32_t> do_action{0};
    std::atomic<bool> do_known{false};
    std::atomic<BossDoorHold> near_hold{BossDoorHold::open};  // of the boss door we stand at (Frame's, AOpensHeldDoor)
    // design-hv-villain-world-0143 V1: the spirit yields (Frame's), the pad thread's A edge at a Climb / Crawl prompt
    // (for Frame), and the objects walk's count of live enemies (L2).
    std::atomic<bool> yield{false};
    std::atomic<bool> yield_pad{false};  // ... and the pad is the game's (sp::PadIsGames)
    std::atomic<bool> a_was{false};
    std::atomic<bool> a_act{false};
    std::atomic<bool> a_kept{false};  // that A was a climb's offered at vines: the game does not see it until let go
    std::atomic<std::int32_t> climb_refused{0};  // the verb of a climb refused since the last Frame (0: none)
    std::atomic<std::uint64_t> climb_offer_ms{0};  // the last refused grab of vines or a ladder (sp::ClimbOffered)
    std::atomic<bool> raise_was{false};  // Y: the pad thread's edge, latched for Frame as A's
    std::atomic<bool> raise_ask{false};
    std::atomic<std::size_t> enemies_live{0};
    // For the X / B hold's line: our Link's controller move state (2 = Free; -1 unread) and the speed calls made.
    std::atomic<std::int32_t> link_state{-1};
    std::atomic<std::uint32_t> speed_calls{0};
    std::atomic<std::uint32_t> steps{0}, ray_hits{0}, slides{0};  // of X and B: steps made, rays that hit, steps aside
    std::atomic<float> hit_fraction{-1.0f};  // the last such hit
    std::array<std::atomic<float>, 3> hit_normal{};
    std::atomic<std::uint32_t> walls{0};  // steps a wall held along the ground (NEXT343), and the last one
    std::array<std::atomic<float>, 3> wall_at{}, wall_normal{};
    // Frame -> caller, and the walk -> caller.
    std::mutex mutex;
    std::uint64_t main = 0;
    std::array<float, 3> velocity{};
    std::optional<std::int32_t> set_life;
    std::vector<std::uint64_t> door_actors;
    // Caller -> Frame.
    std::vector<sp::Door> doors;
    std::vector<std::string> lines;  // -> our chat (TakeLines)
    // build-hv-open-options-b1-0152: the others' BOSS_ROOM, by the boss rooms' own rules (its own lock takes OnEvent's
    // messages; all else is Frame's). Only listens: it is ticked with no scene, so it asks, moves and sends nothing.
    CoopBoss::Sync bosses;
    std::atomic<bool> forget_bosses{false};  // the host loaded a save (as CoopBoss::ForgetFights)
};

Shared& TheShared() {
    static Shared s;
    return s;
}

// Whether the spirit's A reaches the game now: a climb or a crawl, or a held boss door our own A makes the boss at. The
// pad's A and the prompt on the screen (CoopHvSpirit::HidesPrompt) both go by this.
bool AReaches(const Shared& s) {
    const std::uint32_t action = s.do_action.load(std::memory_order_relaxed);
    return s.do_known.load(std::memory_order_acquire) &&
           (sp::AReachesGame(action) || AOpensHeldDoor(s.near_hold.load(std::memory_order_relaxed), action));
}

// Whether A starts a climb the game's picker does not name (vines; sp::OffersClimb).
bool ClimbOffer(const Shared& s) {
    return sp::ClimbOffered(s.climb_offer_ms.load(std::memory_order_relaxed), NowMs());
}

std::optional<std::uint64_t> ReadAt(CoopPuppet::Guest& guest, std::uint64_t at) {
    std::uint64_t v = 0;
    if (at == 0 || !guest.Read(at, &v, sizeof v) || v == 0) return std::nullopt;
    return v;
}

// The calc thread: our Link hidden, unseen, weightless and moved, the life put back, the doors and the do action read.
class Caller {
public:
    Caller() : anchor_([](const std::string& line) { Say(line); }) {}

    std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result) {
        if (after_call) {
            result_ = result;
            if (pending_ == Pending::malloc) {
                block_ = result;
            } else if (pending_ == Pending::anchor) {
                anchor_.Answer(result);
            } else if (pending_ == Pending::own && done_) {
                std::exchange(done_, nullptr)(guest);
            }
            pending_ = Pending::none;
        } else {
            if (Idle()) return std::nullopt;  // (mode off, nothing of ours left in the game: no reads, no calls)
            Begin(guest);
        }
        if (main_ == 0) return std::nullopt;
        if (active_ && block_ == 0 && !malloc_asked_) {
            malloc_asked_ = true;
            CoopPuppet::Call c;
            c.function = main_ + tv::kMalloc;
            c.x[0] = kBlockBytes;
            pending_ = Pending::malloc;
            return c;
        }
        if (!built_) {
            built_ = true;
            Build(guest);
        }
        if (auto c = anchor_.Next(guest)) {
            pending_ = Pending::anchor;
            return c;
        }
        if (!calls_.empty()) {
            const CoopPuppet::Call c = calls_.front().call;
            done_ = std::move(calls_.front().done);
            calls_.pop_front();
            pending_ = Pending::own;
            return c;
        }
        return std::nullopt;
    }

private:
    enum class Pending : std::uint8_t { none, malloc, anchor, own };
    // A call of ours and what is done once the game has answered it: a call the frame had no room for changes nothing,
    // so the next frame asks it again.
    struct Queued {
        CoopPuppet::Call call;
        std::function<void(CoopPuppet::Guest&)> done;
    };

    bool Idle() {
        Shared& s = TheShared();
        // (review-fix-hv-spirit-415-0141: the Free move state we set stays ours until it is given back to the ground,
        // as a state unread on the spirit's last frame would otherwise leave him in Free with the caller idle)
        if (s.on.load(std::memory_order_acquire) || active_ || anchor_.Hidden() || anchor_.FreeOurs() ||
            gravity_link_ != 0 || unseen_emitter_ != 0 || navi_hide_.Held() || prompt_ours_) {
            return false;
        }
        std::lock_guard lock(s.mutex);
        return !s.set_life;
    }

    void Begin(CoopPuppet::Guest& guest) {
        Shared& s = TheShared();
        std::uint64_t main = 0;
        std::vector<std::uint64_t> door_actors;
        {
            std::lock_guard lock(s.mutex);
            main = s.main;
            velocity_ = s.velocity;
            set_life_ = std::exchange(s.set_life, std::nullopt);
            door_actors = s.door_actors;
        }
        if (main != main_) {
            block_ = 0;  // (the old game's heap)
            ray_known_.reset();
            gravity_link_ = 0;
            unseen_emitter_ = 0;
            navi_ = 0;
            navi_hide_ = {};
            prompt_ours_ = false;
        }
        main_ = main;
        active_ = main != 0 && s.active.load(std::memory_order_acquire);
        yield_ = active_ && s.yield.load(std::memory_order_acquire);
        hide_ = main != 0 && s.hide.load(std::memory_order_acquire);
        fly_ = main != 0 && s.fly.load(std::memory_order_acquire);
        hover_ = sp::HoverStep(hover_, fly_, active_, yield_);
        if (!active_) CoopLiftPrompt::SetSpiritHides(false);  // (no spirit: the game's prompt)
        link_ = main != 0 ? CoopObjects::OurLiveLinkActor(guest).value_or(0) : 0;
        door_actors_ = std::move(door_actors);
        pending_ = Pending::none;
        malloc_asked_ = false;
        built_ = false;
        calls_.clear();
        done_ = nullptr;
        // fix-hv-spirit-415-0141 (issue 415: X and B never changed the height): his controller in the game's Free move
        // state as under a form; in the ground state the game kept him on the floor and the speed we set lost its up.
        // design-hv-villain-world-0143 V1: not during a climb or crawl of his own: the anchor gives the
        // ground state back and the game's own moves hold; Link stays hidden. An event or a menu changes nothing (A324).
        // fix-hv-link-never-shown-0143: a Villain's possession keeps him hidden (no Show while the form is made), with
        // no flight (the Free move state only while the spirit flies; the form's anchor asks its own once live).
        anchor_.BeginHidden(guest, main_, link_, hide_ && link_ != 0, fly_);
    }

    void Build(CoopPuppet::Guest& guest) {
        Shared& s = TheShared();
        if (link_ != 0) {
            const auto action = CoopDbno::Body::ReadDoAction(guest, link_);
            s.do_action.store(action.value_or(0), std::memory_order_relaxed);
            s.do_known.store(action.has_value(), std::memory_order_release);
        }
        CoopLiftPrompt::SetSpiritHides(sp::HidesPrompt(active_, yield_, AReaches(s)));
        Doors(guest);
        Life(guest);
        Gravity(guest);
        Velocity(guest);
        Height(guest);
        ClimbPrompt();
        Unseen(guest);
        Navi(guest);
    }

    void Navi(CoopPuppet::Guest& guest) {
        const bool want = TheShared().hide_navi.load(std::memory_order_acquire);
        if (!want && !navi_hide_.Held()) return;
        if (navi_ != 0 && !CoopFairy::ActorNamed(guest, navi_, "Npc_Navi")) navi_ = 0;  // (a load made a new one)
        if (const std::uint64_t now = NowMs(); navi_ == 0 && want && now >= navi_search_ms_) {
            navi_search_ms_ = now + CoopFairy::Wings::kSearchMs;
            navi_ = CoopFairy::FindActor(guest, main_, "Npc_Navi");
        }
        const auto did = navi_hide_.Frame(guest, navi_, want);
        if (did != CoopHvNavi::Hide::Did::nothing) {
            Say(did == CoopHvNavi::Hide::Did::hidden ? "our Navi hidden" : "our Navi shown again");
        }
    }

    void Doors(CoopPuppet::Guest& guest) {
        std::vector<sp::Door> doors;
        if (active_) {
            for (const std::uint64_t actor : door_actors_) {
                std::array<float, 3> at{};
                std::array<float, 9> rows{};
                if (guest.Read(actor + CoopPuppet::addr::kActorPosition, at.data(), sizeof at) &&
                    guest.Read(actor + CoopPuppet::addr::kActorRotation, rows.data(), sizeof rows)) {
                    if (auto door = DoorOf(at, rows)) doors.push_back(*door);
                }
            }
        }
        Shared& s = TheShared();
        std::lock_guard lock(s.mutex);
        s.doors = std::move(doors);
    }

    void Life(CoopPuppet::Guest& guest) {
        if (!set_life_) return;
        const std::uint64_t component = CoopDbno::OurLifeComponent();
        const auto entry = ReadAt(guest, component != 0 ? component + CoopDbno::kLifeValueEntry : 0);
        const std::int32_t life = *set_life_;
        if (entry && guest.Write(*entry + 8, &life, sizeof life)) {
            CoopLifeGauge::TheRefresher().Want(NowMs());
            Say("life put back to " + std::to_string(life));
        }
    }

    // Our Link's character controller and the function in its vtable `slot`; none: not read or not a callable pair.
    std::optional<std::pair<std::uint64_t, std::uint64_t>> Controller(CoopPuppet::Guest& guest, std::uint64_t slot,
                                                                      bool velocity) const {
        std::uint64_t p = link_;
        for (const std::uint64_t offset : cg::kChain) {
            if (p == 0 || !guest.Read(p + offset, &p, sizeof p)) p = 0;
        }
        std::uint64_t vtable = 0, function = 0;
        if (p == 0 || !guest.Read(p, &vtable, sizeof vtable) || !guest.Read(vtable + slot, &function, sizeof function)) {
            return std::nullopt;
        }
        const bool ok = velocity ? CoopLiftPlayer::VelocityCallOk(main_, vtable, function)
                                 : CoopLiftPlayer::GravityCallOk(main_, vtable, function);
        if (!ok) return std::nullopt;
        return std::pair{p, function};
    }

    void Gravity(CoopPuppet::Guest& guest) {
        if (link_ == 0) {
            return;  // (unread: what was given stays known, as the held gravity does)
        }
        if (gravity_link_ != 0 && gravity_link_ != link_) {
            gravity_link_ = 0;  // (another Link: the game's own 1)
        }
        const bool weightless = fly_;  // (his own climb: the game's gravity 1)
        if (!weightless && gravity_link_ == 0) return;
        const auto controller = Controller(guest, cg::kSlotSetGravityScale, false);
        if (!controller) return;
        CoopPuppet::Call c;
        c.function = controller->second;
        c.x[0] = controller->first;
        c.s0 = weightless ? 0.0f : 1.0f;
        if (weightless) {
            if (gravity_link_ == 0) Say("flight on (gravity 0)");
            gravity_link_ = link_;
            calls_.push_back({c, nullptr});
            return;
        }
        calls_.push_back({c, [this](CoopPuppet::Guest&) {
                              Say("flight off (gravity 1)");
                              gravity_link_ = 0;
                          }});
    }

    void Velocity(CoopPuppet::Guest& guest) {
        // (yielding in flight: still for the first frames, then the speed is the game's)
        if (!sp::WritesSpeed(hover_, fly_) || link_ == 0 || block_ == 0) return;
        TheShared().link_state.store(anchor_.LinkState(guest).value_or(-1), std::memory_order_relaxed);
        const auto controller = Controller(guest, tv::kSlotSetLinearVelocity, true);
        // (X and B: Height; what it found in the way is not walked into)
        const std::array<float, 3> asked{velocity_[0], 0.0f, velocity_[2]};
        const std::array<float, 3> flat = wall_ ? sp::AlongWall(*wall_, asked) : asked;
        if (!controller || !guest.Write(block_ + kBlockVelocity, flat.data(), sizeof flat)) return;
        CoopPuppet::Call c;
        c.function = controller->second;
        c.x[0] = controller->first;
        c.x[1] = block_ + kBlockVelocity;
        calls_.push_back({c, nullptr});
        TheShared().speed_calls.fetch_add(1, std::memory_order_relaxed);
    }

    // A291: X and B, one step a frame (sp::Rise, sp::HeightStep): the game's rays first, then its own setter as far as
    // they are free. x and z stay where his walk has taken him, but for a wall in that way (NEXT343) and one that leans
    // into the ray up or down (NEXT323). No ray, no step.
    void Height(CoopPuppet::Guest& guest) {
        std::array<float, 3> at{};
        const std::uint64_t place = link_ + CoopPuppet::addr::kActorPosition;
        const bool flying = active_ && fly_ && !yield_ && link_ != 0 && block_ != 0 && guest.Read(place, at.data(), sizeof at);
        const float speed = flying ? velocity_[1] : 0.0f;
        const std::uint64_t now_ms = NowMs();
        const auto to = rise_.Step(at[1], speed, now_ms);
        if (speed == 0.0f) reach_.Reset();
        const float reach = speed == 0.0f ? sp::kWalkJumpM : reach_.Step(now_ms);
        if (!to) {
            if (speed == 0.0f) {
                free_.reset();
                wall_.reset();
            } else if (!free_) {
                free_ = at;  // (the press's first frame: his controller alone has brought him here)
            }
            return;
        }
        if (!ray_known_) {
            ray_known_ = CoopGroundRay::Known(guest, main_);
            Say(*ray_known_ ? "X and B: the game's ray cast is known" : "X and B off: the game's ray cast is not the known one");
        }
        if (!*ray_known_) return;
        answering_ = false;
        sp::HeightStep<Caller, CoopPuppet::Guest>::Run(*this, guest, {at, *to, free_, velocity_[0], velocity_[2], reach});
    }

    template <class Io, class Ctx>
    friend class CoopHvSpirit::HeightStep;

    // One ray of the game's against the ground; `then` gets its answer, never called when there is none. The step's
    // first waits its turn, those asked by an answer are next.
    void Cast(CoopPuppet::Guest& guest, const std::array<float, 3>& from, const std::array<float, 3>& to,
              std::function<void(CoopPuppet::Guest&, const sp::RayHit&)> then) {
        const std::uint64_t ray_at = block_ + kBlockRay;
        if (!CoopGroundRay::Write(guest, main_, ray_at, from, to)) return;
        CoopPuppet::Call cast;
        cast.function = main_ + CoopGroundRay::kCast;
        cast.x[0] = ray_at;
        cast.x[1] = 0;
        Queued asked{cast, [this, ray_at, then = std::move(then)](CoopPuppet::Guest& now) {
                         std::uint8_t hit = 0;
                         sp::RayHit h;
                         if (!now.Read(ray_at + CoopGroundRay::kHit, &hit, sizeof hit) ||
                             !now.Read(ray_at + CoopGroundRay::kFraction, &h.fraction, sizeof h.fraction) ||
                             !now.Read(ray_at + CoopGroundRay::kNormal, h.normal.data(), sizeof h.normal)) {
                             return;
                         }
                         h.hit = (hit & 1) != 0;
                         answering_ = true;
                         then(now, h);
                     }};
        if (answering_) {
            calls_.push_front(std::move(asked));
        } else {
            calls_.push_back(std::move(asked));
        }
    }

    void End(CoopPuppet::Guest& now, const sp::HeightEnd& end) {
        Shared& s = TheShared();
        if (end.rise.hit) {
            s.ray_hits.fetch_add(1, std::memory_order_relaxed);
            s.hit_fraction.store(end.rise.fraction, std::memory_order_relaxed);
            for (std::size_t i = 0; i < 3; ++i) s.hit_normal[i].store(end.rise.normal[i], std::memory_order_relaxed);
        }
        if (end.wall) {
            s.walls.fetch_add(1, std::memory_order_relaxed);
            for (std::size_t i = 0; i < 3; ++i) {
                s.wall_at[i].store(end.wall->at[i], std::memory_order_relaxed);
                s.wall_normal[i].store(end.wall->normal[i], std::memory_order_relaxed);
            }
        }
        if (end.aside) s.slides.fetch_add(1, std::memory_order_relaxed);
        free_ = end.at;
        wall_ = end.wall;
        if (!end.put || !now.Write(link_ + CoopPuppet::addr::kActorPosition, end.at.data(), sizeof end.at)) return;
        s.steps.fetch_add(1, std::memory_order_relaxed);
        CoopPuppet::Call put;
        put.function = main_ + CoopPuppet::addr::kSetMatrix;
        put.x[0] = link_;
        put.x[1] = 0;
        calls_.push_front({put, nullptr});
    }

    // NEXT343: the Climb prompt at vines, while a grab of them was just refused (sp::ClimbOffered). Mode 1 is an event's:
    // it stays until it is cleared as mode 1, and the Player step's own set and clear (mode 0) leave it alone.
    void ClimbPrompt() {
        const bool want = active_ && fly_ && !yield_ && ClimbOffer(TheShared());
        if (want == prompt_ours_) return;
        CoopPuppet::Call c;
        if (want) {
            c.function = main_ + kPromptSet;
            c.x[0] = CoopEnemyForms::action::kClimb;
            c.x[1] = kPromptMode;
        } else {
            c.function = main_ + kPromptClear;
            c.x[0] = kPromptMode;
        }
        calls_.push_back({c, [this, want](CoopPuppet::Guest&) {
                              prompt_ours_ = want && (result_ & 1) != 0;  // (0: no HUD now, asked again)
                              if (!want || prompt_ours_) Say(want ? "climb prompt on" : "climb prompt off");
                          }});
    }

    // The game's perception switch on our Link's emitter, as CoopDbno::Body's unseen, with our own key.
    void Unseen(CoopPuppet::Guest& guest) {
        std::uint64_t emitter = 0;
        if (link_ != 0) {
            const auto table = ReadAt(guest, link_ + body::kActorComponents);
            emitter = table ? ReadAt(guest, *table + body::kComponentEmitter).value_or(0) : 0;
        }
        if (unseen_emitter_ != 0 && unseen_emitter_ != emitter) {
            unseen_emitter_ = 0;  // (another Link or none: its emitter went with it)
        }
        const bool want = active_ && emitter != 0;
        if (want == (unseen_emitter_ != 0) || block_ == 0) return;
        const std::uint32_t key = kUnseenKey;
        if (!guest.Write(block_ + kBlockKey, &key, sizeof key)) return;
        CoopPuppet::Call c;
        c.function = main_ + body::kEmitterSwitch;
        c.x[0] = emitter + body::kEmitterKeys;
        c.x[1] = block_ + kBlockKey;
        c.x[2] = want ? 0 : 1;  // IsEnable
        calls_.push_back({c, [this, want, emitter](CoopPuppet::Guest&) {
                              unseen_emitter_ = want ? emitter : 0;
                              Say(want ? "unseen by enemies" : "seen again");
                          }});
    }

    CoopFormAnchor::Anchor anchor_;
    std::deque<Queued> calls_;
    std::function<void(CoopPuppet::Guest&)> done_;  // of the call the game runs now
    Pending pending_ = Pending::none;
    std::uint64_t main_ = 0, link_ = 0, block_ = 0;
    std::uint64_t gravity_link_ = 0;    // the Link given gravity 0 (0: none)
    std::uint64_t unseen_emitter_ = 0;  // the emitter our key is in (0: none)
    bool active_ = false, yield_ = false, malloc_asked_ = false, built_ = false;
    bool hide_ = false;  // (fix-hv-link-never-shown-0143: Shared::hide this frame)
    bool fly_ = false;   // (Shared::fly this frame)
    int hover_ = 0;      // frames held up without flying himself (sp::HoverStep)
    std::array<float, 3> velocity_{};
    sp::Rise rise_;
    sp::WalkReach reach_;
    std::optional<std::array<float, 3>> free_;  // where the last step of X or B left him
    std::optional<sp::Wall> wall_;              // ... and what held him along the ground there
    bool answering_ = false;                    // a ray's answer is being taken (Cast)
    bool prompt_ours_ = false;                  // the Climb prompt on the screen is ours
    std::uint64_t result_ = 0;                  // of the call the game ran last
    CoopHvNavi::Hide navi_hide_;
    std::uint64_t navi_ = 0, navi_search_ms_ = 0;  // our Npc_Navi as last found, the next look for her
    std::optional<bool> ray_known_;  // this game's ray cast is the one we know (unset: not looked yet)
    std::optional<std::int32_t> set_life_;
    std::vector<std::uint64_t> door_actors_;
};

void Register() {
    static const bool done = [] {
        CoopSvc::AddCaller(CoopCallerOrders::kHvSpirit, [](CoopPuppet::Guest& guest, bool after_call,
                                                            std::uint64_t result, std::uint64_t /*now_ms*/) {
            static Caller caller;
            return caller.Next(guest, after_call, result);
        });
        return true;
    }();
    (void)done;
}

// The present thread's.
struct Game {
    sp::Spirit spirit;
    bool was_active = false;
    bool was_formed = false;
    bool hop_asked = false;
    std::uint64_t epoch = 0;
    sp::Spell spell;
    std::uint64_t door_at_ms = 0;
    std::optional<std::uint64_t> held_line_ms;  // the last "boss door: held" line
    bool boss_alone = false;                    // alone with a boss of a fight broken off (said once)
    LoneRoom lone;                              // hv-spirit-all-doors
    HeroStays stays;
    PutOut put_out;
    bool lone_said = false;
    int vertical = 0;              // fix-hv-spirit-415-0141: X held (1), B held (-1), neither (0)
    std::uint64_t hold_ms = 0;     // ... since
    std::uint32_t hold_calls = 0;  // Shared::speed_calls then
    std::uint32_t hold_steps = 0, hold_hits = 0, hold_slides = 0, hold_walls = 0;  // Shared::steps ... walls then
    std::optional<float> hold_y;   // ... our Link's height then
    // fix-hv-barrier (lane NEXT2-110: the spirit held at every height by something unseen): the stick or X/B asks to
    // move and our Link makes little of that way (sp::Stuck): said once with what the lane needs.
    sp::Stuck stuck;
    // design-hv-villain-world-0143 V1: the yield, the buttons line's last time, and L2 (a side change's line).
    sp::Yield yield;
    sp::YieldWhy yield_why = sp::YieldWhy::none;
    std::uint64_t climb_said_ms = 0;
    sp::BodyHold body;  // A324
    sp::GroundNeed ground;            // ... and the events that wait for him to stand
    std::uint64_t request_cursor = 0;  // the game's event requests read so far
    bool ground_said = false;
    bool body_waits = false;
    std::optional<std::uint64_t> buttons_line_ms;
    std::optional<std::uint64_t> hop_line_ms;  // the last refused hop said (sp::HopLine)
    std::optional<proto::HvSide> side;
    bool side_due = false;
    std::uint64_t side_at_ms = 0;
    std::size_t count_before = 0, enemies_before = 0;
    std::optional<sp::SideMove> side_move;
};

Game& TheGame() {
    static Game g;
    return g;
}

}  // namespace

bool NoLifeOfOurOwn() {
    return CoopHvMode::InForce().on && CoopHvSideGame::MySide() == proto::HvSide::villain;
}

bool NoHeartsShown() {
    if (!NoLifeOfOurOwn()) return false;
    const auto enemy = CoopEnemyFormsGame::OurFormLifePair();
    return !enemy || enemy->life <= 0;
}

bool Active() noexcept {
    return TheShared().active.load(std::memory_order_acquire);
}

bool RefusesClimb() noexcept {
    const Shared& s = TheShared();
    return s.active.load(std::memory_order_acquire) && s.fly.load(std::memory_order_acquire) &&
           !s.a_act.load(std::memory_order_acquire) && !s.yield_pad.load(std::memory_order_acquire);
}

void NoteClimbRefused(std::int32_t verb) noexcept {
    if (sp::OffersClimb(verb)) TheShared().climb_offer_ms.store(NowMs(), std::memory_order_relaxed);
    TheShared().climb_refused.store(verb, std::memory_order_relaxed);
}

std::uint64_t OnPad(std::uint64_t buttons, const std::int32_t stick[4]) noexcept {
    Shared& s = TheShared();
    s.opener.store((buttons & CoopEnemyForms::OpenerBit(CoopEnemyForms::OpenerNow())) != 0, std::memory_order_relaxed);
    if (!s.active.load(std::memory_order_acquire) || stick == nullptr) {
        s.buttons.store(0, std::memory_order_relaxed);
        s.a_was.store(false, std::memory_order_relaxed);
        s.a_kept.store(false, std::memory_order_relaxed);
        s.raise_was.store(AsksOf(buttons).raise, std::memory_order_relaxed);  // (a form's Y still held is no ask)
        s.raise_ask.store(false, std::memory_order_relaxed);
        return buttons;
    }
    s.buttons.store(buttons, std::memory_order_relaxed);
    s.stick_x.store(stick[0], std::memory_order_relaxed);
    s.stick_y.store(stick[1], std::memory_order_relaxed);
    const bool y_now = AsksOf(buttons).raise;
    if (y_now && !s.raise_was.exchange(y_now, std::memory_order_relaxed)) {
        s.raise_ask.store(true, std::memory_order_release);
    } else {
        s.raise_was.store(y_now, std::memory_order_relaxed);
    }
    const bool a = AReaches(s);
    // design-hv-villain-world-0143 V1: A pressed at a Climb / Crawl prompt starts one of Link's own acts (Frame's
    // Yield); latched here, as a short press may fall between two frames.
    const bool a_now = (buttons & pad::a) != 0;
    if (!a_now) s.a_kept.store(false, std::memory_order_relaxed);
    if (a_now && !s.a_was.exchange(a_now, std::memory_order_relaxed) && (a || ClimbOffer(s))) {
        // (at vines the walk in starts the climb: this A would do what the picker names, so the game never sees it)
        if (!a) s.a_kept.store(true, std::memory_order_relaxed);
        s.a_act.store(true, std::memory_order_release);
    } else {
        s.a_was.store(a_now, std::memory_order_relaxed);
    }
    if (s.a_kept.load(std::memory_order_relaxed)) buttons &= ~pad::a;
    return YieldPad(buttons, s.yield_pad.load(std::memory_order_acquire), a,
                    CoopEnemyForms::OpenerBit(CoopEnemyForms::OpenerNow()));  // (design-form-buttons-0143)
}

std::vector<std::string> TakeLines() {
    Shared& s = TheShared();
    std::lock_guard lock(s.mutex);
    return std::exchange(s.lines, {});
}

void NoteActors(const std::unordered_map<std::uint64_t, std::pair<std::string, std::uint64_t>>& names) {
    Shared& shared = TheShared();
    if (shared.on.load(std::memory_order_acquire)) {  // (L2's count; the mode off: nothing)
        std::size_t live = 0;
        for (const auto& [actor, known] : names) {
            if (known.first.starts_with("Enemy_")) ++live;
        }
        shared.enemies_live.store(live, std::memory_order_relaxed);
    }
    if (!Active()) return;
    std::vector<std::uint64_t> doors;
    for (const auto& [actor, known] : names) {
        if (DoorCandidate(known.first)) doors.push_back(actor);
    }
    Shared& s = TheShared();
    std::lock_guard lock(s.mutex);
    s.door_actors = std::move(doors);
}

bool OurNaviHidden() { return TheShared().hide_navi.load(std::memory_order_acquire); }

void OnEvent(const coop::net::Event& event) {
    Shared& s = TheShared();
    if (!s.on.load(std::memory_order_acquire)) return;  // (mode off: nothing kept)
    if (event.kind == coop::net::EventKind::flag_reset) {
        s.forget_bosses.store(true, std::memory_order_release);
    } else if (event.kind == coop::net::EventKind::message) {
        s.bosses.Receive(event.message);
    }
}

void Frame(Core::System& system, std::uint64_t main_base, const std::optional<std::string>& scene,
           const std::optional<proto::Vec3>& position, std::optional<proto::Age> age, bool free,
           coop::host::Session* session, std::uint64_t server_now_us) {
    Shared& s = TheShared();
    Game& g = TheGame();
    const proto::HvSettings settings = CoopHvMode::InForce();
    if (!settings.on && !g.was_active && !g.hop_asked && !g.body.Held()) {
        // Mode off and no spirit to undo: nothing collected, no caller (Solo and plain co-op pay nothing).
        s.on.store(false, std::memory_order_release);
        s.active.store(false, std::memory_order_release);
        s.hide.store(false, std::memory_order_release);
        s.fly.store(false, std::memory_order_release);
        s.hide_navi.store(false, std::memory_order_release);
        // Not a Villain: the spirit's own state starts again, and the hearts held for one go back to our Link.
        sp::Input hero;
        hero.life = CoopObjects::OurLinkLife();
        if (const auto hearts = CoopObjects::OurLife()) hero.life_max = hearts->max;
        if (const auto back = g.spirit.Step(hero); back.set_life) {
            std::lock_guard lock(s.mutex);
            s.main = main_base;
            s.set_life = back.set_life;
        }
        g.was_formed = false;
        // (the scene is followed all the same: going Villain in it later is no arrival)
        sp::YieldInput idle;
        idle.now_ms = NowMs();
        idle.free = free;
        if (scene) idle.scene = *scene;
        g.yield.Step(idle);
        g.yield_why = sp::YieldWhy::none;
        s.yield.store(false, std::memory_order_release);
        s.yield_pad.store(false, std::memory_order_release);
        g.side.reset();
        g.side_due = false;
        g.lone = {};
        g.stays = {};
        g.put_out = {};
        CoopBossScenes::LoneRooms().store(0, std::memory_order_release);
        CoopLiveEvents::TheSpiritStory().Set(false);
        return;
    }
    const bool was_on = s.on.exchange(true, std::memory_order_acq_rel);
    if (!was_on) {
        CoopLiveEvents::TheGameRequests().Since(g.request_cursor);  // (asked before the mode was on: not ours)
        g.ground = {};
    }
    if (!was_on || session == nullptr ||
        s.forget_bosses.exchange(false, std::memory_order_acq_rel)) {
        s.bosses.Reset();  // (who is in a boss room is said again every 2 s)
    }
    Register();
    const std::uint64_t now = NowMs();
    const bool villain = settings.on && main_base != 0 && CoopHvSideGame::MySide() == proto::HvSide::villain;
    const bool formed = CoopEnemyFormsGame::OurFormStarted() || CoopEnemyFormsGame::OurFormOn();
    const bool active = CoopHvSpirit::SpiritOn(villain, formed,
                                               CoopLiftPlayerGame::Carried() || CoopLiftPlayerGame::OurInputOff(),
                                               CoopLiftPlayerGame::Lifting());
    s.active.store(active, std::memory_order_release);
    s.hide_navi.store(sp::HidesOurNavi(active, settings.navi_look), std::memory_order_release);

    // design-hv-villain-world-0143 V1 (rows 941 942): the spirit yields to the game in an event or a menu and during
    // Link's own climb or crawl (sp::Yield): text boxes close, ladders, vines and crawlspaces work.
    {
        sp::YieldInput yi;
        yi.now_ms = now;
        yi.spirit = active;
        yi.free = free;
        // (cleared once the yield is told, so RefusesClimb never misses the press in between)
        const bool a_act = s.a_act.load(std::memory_order_acquire);
        yi.a_act = a_act && active;
        const auto verb = CoopPuppet::OurLinkMainVerb();
        yi.movable = CoopBoss::MovableVerb(verb);
        yi.climbing = CoopEnemyForms::LinkStateOf(verb) == CoopEnemyForms::LinkAt::climb;
        yi.in_air = CoopEnemyForms::LinkStateOf(verb) == CoopEnemyForms::LinkAt::air;
        if (scene) yi.scene = *scene;
        const sp::YieldWhy why = g.yield.Step(yi);
        if (why != g.yield_why) {
            Say(why != sp::YieldWhy::none
                    ? "yield on (" + std::string(sp::YieldName(why)) + ")"
                    : "yield off (" + std::string(sp::YieldName(g.yield_why)) + " over)");
            g.yield_why = why;
        }
        s.yield.store(why != sp::YieldWhy::none, std::memory_order_release);
        s.yield_pad.store(sp::PadIsGames(why), std::memory_order_release);
        if (a_act) s.a_act.store(false, std::memory_order_release);
        if (const std::int32_t refused = s.climb_refused.exchange(0, std::memory_order_relaxed);
            refused != 0 && now - g.climb_said_ms >= sp::kStuckMs) {
            g.climb_said_ms = now;
            Say("a climb refused in flight (verb " + std::to_string(refused) + ")");
        }
        // A324: his body and his flight change only while no event or menu has him (no game: nothing is held).
        const sp::BodyWant want{CoopFormAnchor::SpiritHidesLink(active, villain, formed),
                                sp::WantsFlight(active, why)};
        const bool in_event = !free && main_base != 0;
        g.ground.Step(in_event, g.yield.Arrivals());
        for (const auto& r : CoopLiveEvents::TheGameRequests().Since(g.request_cursor)) {
            if (r.taken) g.ground.Asked(r.name);
        }
        const sp::BodyWant is = g.body.Step(in_event, formed, g.yield.Arrivals(), want, g.ground.On(),
                                           g.yield.InAct() && !yi.movable);
        if (const bool stands = in_event && active && g.ground.On(); stands != g.ground_said) {
            g.ground_said = stands;
            if (stands) Say("this event waits for our Link to stand: he is shown, with his weight, until it is over");
        }
        s.hide.store(is.hide, std::memory_order_release);
        s.fly.store(is.fly, std::memory_order_release);
        if (const bool waits = is.hide != want.hide; waits != g.body_waits) {
            g.body_waits = waits;
            if (waits) {
                Say(std::string("our Link is ") + (want.hide ? "hidden" : "shown again") +
                    " once the event or menu is over");
            }
        }
    }
    const bool yielding = g.yield_why != sp::YieldWhy::none;
    for (const std::string& name : CoopLiveEvents::TheSpiritStory().TakeRefused()) {
        Say("our game asked the story scene " + name + ": refused, a spirit starts none" +
            (CoopBossScenes::ArrivalStory(name) ? " (an ARRIVAL scene: is the map shown?)" : ""));
    }

    // The Heroes, as down but not out builds its teammates (coop_dbno_game.cpp).
    std::vector<CoopDbno::Teammate> heroes;
    std::uint8_t self = 0;
    if (session != nullptr && villain) {  // (only a Villain's spirit hops to a Hero)
        session->with_client([&](coop::net::Client& c) {
            self = c.player_number();
            return true;
        });
        for (const CoopPuppet::Remote& r : CoopPuppet::Collect(session, server_now_us)) {
            if (r.number == self || CoopHvSideGame::SideOf(r.number) == proto::HvSide::villain) continue;
            CoopDbno::Teammate t;
            t.number = r.number;
            t.state = CoopDbno::StateOfPlayer(r.number);
            t.in_game = r.scene.has_value() && !r.scene->empty() && (r.status & proto::status::loading) == 0;
            t.loading = (r.status & proto::status::loading) != 0;
            t.status = r.status;
            t.scene = r.scene;
            t.position = r.position;
            heroes.push_back(std::move(t));
        }
    }

    // Boss rooms (docs/heroes-villains.md "The spirit's movement" 6): who of the Heroes is past the boss door, and
    // whether our spirit is with a boss of a fight broken off and no Hero. A Hero there by his place counts too: once
    // the boss is beaten the games in its room say no more.
    s.bosses.Tick(CoopBoss::Local{}, server_now_us);
    const auto is_hero = [self](std::uint8_t number) {
        return number != self && CoopHvSideGame::SideOf(number) != proto::HvSide::villain;
    };
    const CoopBoss::Room* const boss_room = scene ? CoopBoss::RoomOfScene(*scene) : nullptr;
    const bool in_boss_room = boss_room != nullptr && position && InBossRoom(*boss_room, *position);
    const bool hero_past = boss_room != nullptr && s.bosses.HeroPastDoor(*boss_room, server_now_us, is_hero);
    if (!villain || (scene && position)) {  // (a load: as it was)
        const bool ours = villain && session != nullptr;
        const bool placed = boss_room != nullptr &&
                            std::any_of(heroes.begin(), heroes.end(), [&](const CoopDbno::Teammate& t) {
                                return t.scene && t.position && proto::same_place(*t.scene, *scene) &&
                                       HeroInBossRoom(*boss_room, *t.position);
                            });
        const bool stays = g.stays.Step(boss_room, placed, now);
        const bool lone = g.lone.Step(ours, boss_room, in_boss_room, hero_past || stays);
        const std::uint32_t hall =
            LoneHall(ours && scene, scene ? std::string_view(*scene) : std::string_view{},
                     CoopBossScenes::HallFight().load(std::memory_order_acquire));
        CoopBossScenes::LoneRooms().store((lone ? 1u << boss_room->index : 0u) | hall, std::memory_order_release);
        // A402: a flying spirit starts no story scene (a Villain changes no story flag). In an enemy's body our
        // areas see no one (Link's area sensor is no-hit), so nothing to refuse there.
        const bool storyless = sp::Storyless(villain, session != nullptr, formed);
        if (storyless && !CoopLiveEvents::TheSpiritStory().On()) {
            Say("story scenes our game asks itself are refused while we are a spirit (a Hero's scene still plays)");
        }
        CoopLiveEvents::TheSpiritStory().Set(storyless);
        const bool say = lone && in_boss_room;
        if (say && !g.lone_said) {
            Say("in the boss room of " + *scene + " before any Hero: our game asks no intro there");
        } else if (!lone && g.lone_said && in_boss_room) {
            Say("a Hero is in the boss room of " + *scene + ": our game follows the fight");
        }
        g.lone_said = say;
    }
    bool boss_alone = false;
    if (const CoopBoss::Room* room = active && scene && position ? CoopBoss::RoomOfScene(*scene) : nullptr;
        room != nullptr && InBossRoom(*room, *position) &&
        FightLeftOver(*room, CoopObjects::LastBossAlive(FightBodies(*room)),
                      CoopObjects::LastBossGone(FightBodies(*room)),
                      CoopObjects::LastBossHurt(FightBodies(*room)),
                      CoopObjects::LastBossPreBattle(FightBodies(*room)))) {
        boss_alone = !s.bosses.AnyIn(*room, server_now_us, is_hero) &&
                     std::none_of(heroes.begin(), heroes.end(), [&](const CoopDbno::Teammate& t) {
                         return t.scene && t.position && proto::same_place(*t.scene, *scene) &&
                                HeroInBossRoom(*room, *t.position);
                     });
    }
    if (boss_alone && !g.boss_alone) Say("alone with a living boss in " + *scene + ": back to a Hero");
    g.boss_alone = boss_alone;

    const Asks asks =
        AsksOf(s.buttons.load(std::memory_order_relaxed), CoopEnemyForms::OpenerBit(CoopEnemyForms::OpenerNow()));
    sp::Input in;
    in.now_ms = now;
    in.villain = villain;
    in.formed = formed;
    in.free = free && position.has_value() && !CoopTeleport::Underway() && !CoopTeleport::DyingNow() &&
              !yielding;
    in.button = sp::ButtonSeen(villain, formed, active, yielding, s.opener.load(std::memory_order_relaxed));
    in.thrown_out = g.was_formed && !formed && CoopEnemyFormsGame::OurFormDied();
    in.boss_room_alone = boss_alone;
    in.life = CoopObjects::OurLinkLife();
    if (const auto hearts = CoopObjects::OurLife()) in.life_max = hearts->max;
    in.life_owed = CoopDbno::OurLifeOwed();  // (a Hero turned while down: his raise lands after his state is up)
    if (g.hop_asked) {
        in.moved = CoopTeleport::TakeRespawnMove(CoopTeleport::Asker::hv_spirit);
        if (in.moved) g.hop_asked = false;
    }
    in.gave_up = CoopTeleport::TakeGaveUp(CoopTeleport::Asker::hv_spirit);
    in.hop_wait_ms = static_cast<std::uint32_t>(settings.hop_s) * 1000u;
    in.heroes = heroes;
    in.scene = scene;
    in.position = position.value_or(proto::Vec3{});
    in.age = age;
    if (s.raise_ask.exchange(false, std::memory_order_acq_rel) && active && in.free) {
        CoopHvGame::AskRaise(false);  // Y: one more of the enemy beside us (the Malice raise)
    }
    const sp::Output out = g.spirit.Step(in);  // (out.release: the possession's own, coop_heroes_villains_game.h)
    g.was_formed = formed;
    if (out.hop_to != 0) {
        std::string name = "player " + std::to_string(out.hop_to);   // (the trip's notices say it: their own name)
        if (session != nullptr) {
            session->with_client([&](coop::net::Client& c) {
                if (const auto* p = c.find_player(out.hop_to); p != nullptr && !p->nickname.empty()) name = p->nickname;
            });
        }
        if (CoopTeleport::Beside(out.hop_to, std::move(name), CoopTeleport::Asker::hv_spirit)) {
            g.hop_asked = true;
            Say("hop to player " + std::to_string(out.hop_to));
            if (g.side_due && !g.side_move) {
                sp::SideMove m;
                m.player = out.hop_to;
                for (const CoopDbno::Teammate& t : heroes) {
                    if (t.number != out.hop_to) continue;
                    m.same_scene = t.scene && scene && proto::same_place(*t.scene, *scene);
                    if (t.position && position) {
                        const float dx = (*t.position)[0] - (*position)[0], dy = (*t.position)[1] - (*position)[1],
                                    dz = (*t.position)[2] - (*position)[2];
                        m.distance_m = std::sqrt(dx * dx + dy * dy + dz * dz);
                    }
                }
                g.side_move = m;
            }
        }
    }
    // A press that hops nowhere says why.
    if (std::string line = sp::HopLine(out);
        !line.empty() && (!g.hop_line_ms || now - *g.hop_line_ms >= sp::kHopLineGapMs)) {
        g.hop_line_ms = now;
        std::lock_guard lock(s.mutex);
        s.lines.push_back(std::move(line));
    }

    // Flight: the stick along the camera's ground, X up, B down (Caller::Height, by small steps of the place;
    // the controller in the Free move state, so nothing puts him back on the floor).
    proto::Vec3 velocity{};
    if (active && !yielding) {  // (yielding: the game's own moves, no speed of ours)
        const float yaw = CoopFormCamera::LatestViewYaw().value_or(0.0f);
        velocity = sp::Velocity(static_cast<float>(s.stick_x.load(std::memory_order_relaxed)) / pad::kStickMax,
                                static_cast<float>(s.stick_y.load(std::memory_order_relaxed)) / pad::kStickMax,
                                std::sin(yaw), std::cos(yaw), asks.up, asks.down);
    }
    std::vector<sp::Door> doors;
    {
        std::lock_guard lock(s.mutex);
        s.main = main_base;
        // (a hop under way: no X, no B)
        s.velocity = {velocity[0], CoopTeleport::Underway() ? 0.0f : velocity[1], velocity[2]};
        if (out.set_life) s.set_life = out.set_life;
        doors = s.doors;
    }

    // In Jabu-Jabu's boss room before the Heroes: out in front of its door (PutOut).
    if (g.put_out.Step(active ? boss_room : nullptr, in_boss_room, hero_past,
                       boss_room != nullptr ? CoopObjects::LastBossMade(CoopBoss::AppearBodies(*boss_room))
                                            : std::nullopt,
                       in.free && !yielding && now - g.door_at_ms >= kDoorGapMs, now)) {
        const proto::Vec3 to = BeforeBossDoor(*boss_room);
        if (CoopBoss::MoveLink(system, main_base, CoopBoss::Vec{to[0], to[1], to[2]})) {
            g.door_at_ms = now;
            g.held_line_ms = now;
            Say("a Hero's fight is on and our game has not made the boss: out in front of the boss door");
            std::lock_guard lock(s.mutex);
            s.lines.emplace_back(kHeldDoorLine);
        }
    }

    // Doors: flying at one, through it.
    BossDoorHold near_hold = BossDoorHold::open;
    if (active && in.free && !yielding && now - g.door_at_ms >= kDoorGapMs) {
        for (sp::Door& d : doors) {
            const CoopBoss::Room* room = scene ? BossRoomBehind(*scene, d.foot) : nullptr;
            d.boss = room != nullptr;
            const BossDoorHold hold =
                room == nullptr ? BossDoorHold::open
                                : HoldAtBossDoor(*room, *position, hero_past,
                                                 CoopObjects::LastBossMade(CoopBoss::AppearBodies(*room)));
            if (hold != BossDoorHold::open && NearDoor(d, *position)) near_hold = hold;
            const auto to = sp::PassDoor(d, *position, velocity, hold == BossDoorHold::open);
            if (!to && hold != BossDoorHold::open && sp::PassDoor(d, *position, velocity, true) &&
                (!g.held_line_ms || now - *g.held_line_ms >= kHeldLineMs)) {
                g.held_line_ms = now;
                Say("boss door: held (our game has not made the boss: the door's own event does)");
                std::lock_guard lock(s.mutex);
                s.lines.emplace_back(kHeldDoorLine);
            }
            if (to && CoopBoss::MoveLink(system, main_base, CoopBoss::Vec{(*to)[0], (*to)[1], (*to)[2]})) {
                g.door_at_ms = now;
                Say(d.boss ? "through a boss door" : "through a door");
                break;
            }
        }
    }

    s.near_hold.store(near_hold, std::memory_order_relaxed);

    // Held while asking to move (fix-hv-barrier, fix-hv-barrier2): one line, with what holds the spirit there.
    const proto::Vec3 asked = velocity;  // (the stick along the ground, X or B as y)
    if (active && position && !yielding) {
        if (const auto held_ms = g.stuck.Step(now, *position, asked)) {
            const auto& p = *position;
            Say(fmt::format("stuck at ({:.2f}, {:.2f}, {:.2f}) for {} ms: asks ({:.1f}, {:.1f}, {:.1f}) m/s, {}, free {}, "
                            "hop under way {}, teleport under way {}",
                            p[0], p[1], p[2], *held_ms, asked[0], asked[1], asked[2],
                            asks.up ? "X held" : asks.down ? "B held" : "no X/B", free ? "yes" : "no",
                            g.hop_asked ? "yes" : "no", CoopTeleport::Underway() ? "yes" : "no"));
        }
    } else {
        g.stuck.Reset();
    }

    // The fairy: ours for the others (PLAYER_FORM) and on our own game.
    const std::uint64_t epoch = kEpochBase + g.spell.Step(active, g.yield.Arrivals());
    if (active && g.was_active && epoch != g.epoch) Say("a new fairy after the load");
    if (active) g.epoch = epoch;
    if (active && !g.was_active) {
        Say("a spirit (our Link hidden, a fairy shown)");
        // Q5: the buttons, in the chat (no automatic rise on stairs: X rises).
        if (!g.buttons_line_ms || now - *g.buttons_line_ms >= sp::kButtonsLineGapMs) {
            g.buttons_line_ms = now;
            std::lock_guard lock(s.mutex);
            s.lines.emplace_back(sp::kButtonsLine);
            s.lines.emplace_back(sp::kClimbLine);
            if (settings.malice) s.lines.emplace_back(sp::kRaiseLine);
        }
    }
    // L2 (row 941 "enemies in the room respawn"): once per side change, kSideLineMs after it, what it did.
    {
        const proto::HvSide side = CoopHvSideGame::MySide();
        const auto heroes_count = [&]() -> std::size_t {
            std::vector<std::uint8_t> players;
            if (session != nullptr) {
                session->with_client([&](coop::net::Client& c) {
                    players = CoopHvSide::Numbers(c.players());
                    return true;
                });
            }
            return CoopHvSideGame::Heroes(players);
        };
        if (!g.side) {
            g.side = side;
        } else if (*g.side != side) {
            g.side = side;
            g.side_due = true;
            g.side_at_ms = now;
            const std::size_t count = heroes_count();
            g.count_before = side == proto::HvSide::villain ? count + 1 : (count > 0 ? count - 1 : 0);
            g.enemies_before = s.enemies_live.load(std::memory_order_relaxed);
            g.side_move.reset();
        }
        if (g.side_due && now - g.side_at_ms >= sp::kSideLineMs) {
            g.side_due = false;
            Say(sp::SideLine(side == proto::HvSide::villain, g.side_move, g.count_before, heroes_count(),
                             g.enemies_before, s.enemies_live.load(std::memory_order_relaxed)));
        }
    }
    // fix-hv-spirit-415-0141 (issue 415 U14 proof, one line a hold): how far X or B moved our Link while held.
    const int vertical = active ? (asks.up ? 1 : 0) - (asks.down ? 1 : 0) : 0;
    if (vertical != g.vertical) {
        const auto triple = [](const std::array<std::atomic<float>, 3>& v) {
            return std::to_string(v[0].load(std::memory_order_relaxed)) + " " +
                   std::to_string(v[1].load(std::memory_order_relaxed)) + " " +
                   std::to_string(v[2].load(std::memory_order_relaxed));
        };
        if (g.vertical != 0 && position && g.hold_y) {
            Say(std::string(g.vertical > 0 ? "X" : "B") + " held " + std::to_string(now - g.hold_ms) +
                " ms: height " + std::to_string((*position)[1] - *g.hold_y) + " m (asked " +
                std::to_string(g.vertical * sp::kRiseMps) + " m/s; move state " +
                std::to_string(s.link_state.load(std::memory_order_relaxed)) + ", " +
                std::to_string(s.speed_calls.load(std::memory_order_relaxed) - g.hold_calls) + " speed calls, " +
                std::to_string(s.steps.load(std::memory_order_relaxed) - g.hold_steps) + " steps, " +
                std::to_string(s.ray_hits.load(std::memory_order_relaxed) - g.hold_hits) + " rays hit, " +
                std::to_string(s.slides.load(std::memory_order_relaxed) - g.hold_slides) + " aside; last hit at " +
                std::to_string(s.hit_fraction.load(std::memory_order_relaxed)) + " of the ray, normal " +
                std::to_string(s.hit_normal[0].load(std::memory_order_relaxed)) + " " +
                std::to_string(s.hit_normal[1].load(std::memory_order_relaxed)) + " " +
                std::to_string(s.hit_normal[2].load(std::memory_order_relaxed)) + "; " +
                std::to_string(s.walls.load(std::memory_order_relaxed) - g.hold_walls) + " held by a wall, last at " +
                triple(s.wall_at) + ", normal " + triple(s.wall_normal) + ")");
        }
        g.vertical = vertical;
        g.hold_ms = now;
        g.hold_calls = s.speed_calls.load(std::memory_order_relaxed);
        g.hold_steps = s.steps.load(std::memory_order_relaxed);
        g.hold_hits = s.ray_hits.load(std::memory_order_relaxed);
        g.hold_slides = s.slides.load(std::memory_order_relaxed);
        g.hold_walls = s.walls.load(std::memory_order_relaxed);
        g.hold_y = position ? std::optional<float>((*position)[1]) : std::nullopt;
    }
    const sp::FairyStep fairy = sp::FairyStepOf(active, position.has_value(), g.was_active);
    if (fairy == sp::FairyStep::show) {
        CoopFormCopiesGame::SetOurs(true, g.epoch, CoopFormCopies::kSpiritKind);
        CoopSpawn::Copy c;
        c.key = CoopSpawn::Director::kFormKeyBit | g.epoch;
        c.actor = std::string(CoopFormCopies::kSpiritActor);
        c.position = *position;
        c.position[1] += CoopFormCopies::LiftFor(c.actor);
        c.real = true;  // (the pack's own actor; place on: the director puts it where we are)
        CoopSpawn::TheDirector().SetForms(main_base, {c});
    } else if (fairy == sp::FairyStep::clear) {
        if (sp::FairyOursStep(active, g.was_active, formed) == sp::FairyOurs::off) {
            CoopFormCopiesGame::SetOurs(false, 0, {});  // back to Link for the others (Enemy forms off: no one else)
        }
        if (!CoopEnemyFormsGame::OurFormStarted()) {
            CoopSpawn::TheDirector().SetForms(main_base, {});  // (a form started has put its own body there)
        }
        Say(formed ? "in an enemy (no longer a spirit)" : "no longer a spirit");
    }
    g.was_active = active;
}

}  // namespace CoopHvSpiritGame
