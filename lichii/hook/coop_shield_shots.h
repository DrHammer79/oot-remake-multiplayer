// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// twinrova-beam-both: a beam a player's Mirror Shield sends back is seen in every game (docs/dungeons-boss.md, "Mirror
// Shield beams"). The game shoots it from the shield's own Shooter, by the shield's AI (ExecuteMirrorShieldReflect, and
// ExecuteMirrorShieldMaxAbsorbShoot for the charged blast). The shield another player's copy wears never does.
//
// So the shields go by the bosses' way (coop_boss_shooter_table.h), with a table of their own: our Link's shield is the
// owner, its prepare, shoot and sleep calls ride our samples (PLAYER_SAMPLE components 14 and 15), and every other game
// makes them on the shield our copy wears there. While a beam is out its aim goes along and is given to the game's own
// Shooter::SetTarget each frame.
//
// A beam that ends by itself makes no sleep call, so its player's game lists one when it sees the record free. A list that
// is gone or starts again (the shield was taken off or changed) ends the shown beam with the game's sleep.
//
// The shown beam hits nothing: its body goes on the game's NoHit layer before it is shot. The real one, in its player's
// game, hits the sister there, and that hit reaches her owner as any other (DAMAGE), counted once.

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "coop/protocol/messages/player.hpp"
#include "coop_boss_shooter_table.h"
#include "coop_caller_orders.h"

namespace CoopShieldShots {

namespace addr {
inline constexpr std::uint64_t kSetTarget = 0x2eb3c70;   // main+: (shooter, u32* key, s32 index, vec3*); a bad index faults
inline constexpr std::uint64_t kSetLayer = 0x8d52f0;     // main+: (controller set, body name, layer), as CoopPvpNative::kSetLayer
inline constexpr std::uint64_t kPartsControllerSet = 0x3b8;  // [[shot + 0x270] + 0x3b8]
inline constexpr std::uint64_t kRecordAim = 0xac;        // a shooter record's target, vec3
inline constexpr std::uint64_t kRecordAimed = 0xd9;      // u8, bit 0x20: it has one
inline constexpr std::uint8_t kAimedBit = 0x20;
}  // namespace addr

inline constexpr std::uint32_t kLayerNoHit = 18;         // PhiveConfig LayerSensorCollection[18]
inline constexpr std::uint32_t kBodyBullet = 14;         // the body name of a beam ("Bullet"; 0 is a weapon's)
inline constexpr std::uint64_t kLayerLandMs = 70;        // an asked layer holds from the next physics step
inline constexpr std::uint64_t kLayerWaitMs = 500;       // no layer by then: the beam is not shown at all
inline constexpr std::uint64_t kBodyGapMs = 1000;        // a copy hidden or swapped, or our Link not known, this long: the list stays
inline constexpr std::uint64_t kFrameMs = 100;           // the most one frame counts towards kBodyGapMs (a hitch is one frame)
inline constexpr std::uint32_t kSaidAsks = 60;           // sleeps asked of one shown beam before the log says it stays

struct Wearer {
    std::uint8_t number = 0;
    std::uint64_t actor = 0;  // the Link another player's copy is here
};

struct Counts {
    std::uint64_t sent = 0;    // our shield's beams
    std::uint64_t shown = 0;   // others' beams shot here
    std::uint64_t hidden = 0;  // others' beams not shot: their body could not be put on NoHit
    std::uint64_t aimed = 0;   // SetTarget calls
};

class Shields {
public:
    static constexpr int kCallerOrder = CoopCallerOrders::kShieldShooter;

    void SetOn(bool on);
    bool On() const { return table_.On(); }
    void SetBodies(bool on) { table_.SetBodies(on); }

    // The Shooter wrap (as CoopBossShooter::Table's).
    CoopBossShooter::Answer OnCall(const CoopBossShooter::Reader& read, CoopBossShooter::Kind kind, std::uint64_t x0,
                                   std::uint64_t x1, std::uint64_t x2, bool module_call, CoopBossShooter::Seen* seen,
                                   const CoopBossShooter::Writer& write, std::uint64_t main_base) {
        if (kind == CoopBossShooter::Kind::shoot && !module_call) {  // twinrova-everyone: a split-screen seat's shot
            bool seat = false;
            {
                std::lock_guard lock(mutex_);
                seat = seat_shooters_.contains(x0);
            }
            if (seat) Shot();
        }
        return table_.OnCall(read, kind, x0, x1, x2, module_call, seen, write, main_base);
    }
    void OnDone(const CoopBossShooter::Seen& seen, std::uint64_t x0, std::uint64_t now_ms);

    // Our samples: what our Mirror Shield shot. Nothing: none worn, or nobody else is seen here.
    std::optional<coop::protocol::ShieldShots> Ours(std::uint64_t now_ms) const;
    std::optional<coop::protocol::BossShooterBodies> OurBodies(std::uint64_t now_ms) const;
    // Another player's newest sample (network thread).
    void Receive(std::uint8_t number, const std::optional<coop::protocol::ShieldShots>& shots,
                 const std::optional<coop::protocol::BossShooterBodies>& bodies);

    // Calc thread (a CoopCallers caller). `link`: our Link (0: none). `others`: the copies in this game.
    std::optional<CoopPuppet::Call> Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                         std::uint64_t main_base, std::uint64_t now_ms, std::uint64_t link,
                                         std::span<const Wearer> others);

    void Reset();
    // twinrova-everyone: our split-screen seats' Links (calc thread), and the count of this game's shots.
    void Seats(CoopPuppet::Guest& guest, std::span<const std::uint64_t> links);
    std::uint8_t ShotCount() const { return shot_count_.load(); }
    Counts GetCounts() const;
    std::vector<std::string> TakeNotes();

private:
    using BeamKey = std::tuple<std::uint64_t, std::uint32_t, std::int32_t>;  // shooter, key, our record
    struct Beam {
        std::uint8_t number = 0;
        std::uint64_t since_ms = 0;    // its shoot waits for the layer since then
        std::uint64_t asked_ms = 0;    // its shoot was last asked for (each frame, while it waits)
        std::uint64_t layered_ms = 0;  // when the layer was first asked (0: not yet)
        bool out = false;
        bool ending = false;           // its player's list is gone or new, or its end came: put to sleep here
        std::uint32_t asks = 0;        // sleeps asked since then
    };
    struct Extra {
        BeamKey beam;
        std::uint64_t set = 0;                       // a layer call
        std::optional<std::array<float, 3>> aim;     // else a SetTarget; neither: a sleep
    };
    enum class Last : std::uint8_t { none, malloc, layer, aim, sleep, table };

    void Begin(CoopPuppet::Guest& guest, std::uint64_t main_base, std::uint64_t now_ms, std::uint64_t link,
               std::span<const Wearer> others);
    std::optional<CoopPuppet::Call> NextExtra(CoopPuppet::Guest& guest, std::uint64_t main_base);
    std::optional<CoopPuppet::Call> NextShot(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                             std::uint64_t main_base, std::uint64_t now_ms);
    // The others' shields of this frame into shields_ and `members`; returns those left alive with something of ours.
    std::vector<std::uint64_t> List(CoopPuppet::Guest& guest, std::span<const Wearer> others,
                                    std::vector<CoopBossShooter::Member>& members);
    void Note(std::string text);

    CoopBossShooter::Table table_;  // (its own lock; taken inside ours, never the other way)
    mutable std::mutex mutex_;
    void Shot();
    std::set<std::uint64_t> seat_shooters_;
    std::atomic<std::uint8_t> shot_count_{0};
    std::uint64_t own_shield_ = 0;
    std::map<std::uint32_t, std::int32_t> prepared_;             // ours: a key's newest prepared record
    std::optional<std::pair<std::uint32_t, std::int32_t>> out_;  // ours: the beam that is out
    std::optional<std::array<float, 3>> own_aim_;
    std::map<std::uint64_t, std::uint8_t> shields_;                                // the others' shields: whose
    std::array<std::optional<std::array<float, 3>>, coop::protocol::kMaxPlayers + 1> aims_{};
    std::array<std::optional<std::uint32_t>, coop::protocol::kMaxPlayers + 1> seqs_{};  // the others' newest list
    std::array<bool, coop::protocol::kMaxPlayers + 1> over_{};  // its beams end in the next frame
    std::array<bool, coop::protocol::kMaxPlayers + 1> gone_{};  // and nothing of the old list is made
    std::array<std::uint64_t, coop::protocol::kMaxPlayers + 1> worn_ms_{};  // the listed shield was last on a shown body
    std::set<std::uint64_t> left_;     // shields no longer listed with a beam of ours still to end
    std::uint64_t others_ms_ = 0;      // a copy was last seen here (0: never)
    std::uint64_t link_ms_ = 0;        // our Link was last known
    // The three above count on clock_ms_: our frames' time, kFrameMs at most each.
    std::uint64_t clock_ms_ = 1;
    std::uint64_t frame_ms_ = 0;       // the last frame's now_ms
    std::uint32_t own_changes_ = 0;    // (notes)
    std::uint32_t ends_said_ = 0;
    std::map<BeamKey, Beam> beams_;
    std::deque<Extra> extras_;
    BeamKey asked_{};
    std::optional<BeamKey> shooting_;
    Last last_ = Last::none;
    std::uint64_t main_base_ = 0;
    std::uint64_t block_ = 0;  // SetTarget's key and place
    bool no_block_ = false;
    Counts counts_{};
    std::vector<std::string> notes_;
};
Shields& TheShields();

}  // namespace CoopShieldShots
