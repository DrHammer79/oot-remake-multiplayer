// SPDX-License-Identifier: GPL-3.0-or-later
//
// Enemy forms in co-op (row 342 P3, docs/enemy-forms.md "Co-op"): the other players see the real enemy where a
// player in a form is, moving and attacking with that enemy's own animations. The pure rules; the game's side is
// coop_form_copies_game.h. Tested in tests/lichii/form_copies_test.cpp.
//
// - The form's game (Sender) says its player's form (PLAYER_FORM: on/off, epoch, enemy kind, scene) on each change,
//   every kPlayerFormRepeatMs while on and after a player joins, and every move its driver asked that the game TOOK
//   (FORM_MOVES: the newest kMaxBossChanges, seq per epoch), at each new move and every kMovesRepeatMs.
// - Every other game (Copies) makes its copy of that form, the pack's CoopFormCopy_<X> (the form without its
//   SensorHit: it gives and takes no hit, tools/puppet_pack/enemy_forms.py make_copy_variant), at that player's
//   sampled place, while the latest PLAYER_FORM is on, fresh (kStaleMs), in our own scene and our pack has the copy.
//   The copy asks the sender's moves again through the game's request action verb, each after its own newest once,
//   in order; a copy that starts (it was made, late join, a new epoch) or missed more than the message holds starts
//   from the newest move (OBJECT_SAMPLE component 20's rule). A copy not made within kMakeMs is given up for that
//   epoch (logged): the player's Link copy stays shown.
// - That player's Link copy is hidden only while the copy is LIVE (HideLinkOf): never a player nobody sees.
// - An older game knows neither type (it drops them, docs/protocol.md): it keeps showing the player's Link copy at
//   the form's place (the form's game carries its Link there). A game whose pack has no copy does the same.
// - Forms off (LICHII_COOP_ENEMY_FORMS=0) or no session: nothing sent, nothing made.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "coop/protocol/messages.hpp"

namespace CoopFormCopies {

namespace proto = coop::protocol;

inline constexpr std::string_view kEnemyPrefix = "Enemy_";
inline constexpr std::string_view kFormPrefix = "CoopForm_";
inline constexpr std::string_view kCopyPrefix = "CoopFormCopy_";

// The copy actor of an enemy kind (Enemy_Stalchild -> CoopFormCopy_Stalchild), as the pack names it
// (enemy_forms.copy_name of CoopForm_<X>); none for a name that is not Enemy_<X>.
std::optional<std::string> CopyActorFor(std::string_view kind);
// The copy actors the installed pack has, from its manifest (coop_puppet.json "forms": tools/puppet_pack/build.py
// lists each form's copy beside it): only the copies of kinds the hook knows (CoopEnemyForms::kForms), so a kind
// reaches the others only once it is listed there and its pack has passed the pack's checks.
std::set<std::string> PackCopiesIn(std::string_view manifest);

// The copy's own AI asks the game keeps running (falling, landing, its hit reactions, death), as for our own form
// (coop_enemy_forms_game.cpp WorldVerb: Land 32, Fall 33, InterruptSmallHit, InterruptDie). Every other own ask of a
// copy is answered as taken and never runs: only the sender's moves move it.
bool WorldVerb(std::int32_t verb);

// The copy pushes nobody and nothing (review-a105-3): every rigid body of its physics lists gets layer mask 0 through
// the game's own layer-mask setter main+0x15b3a0(body, mask), as the game's ExecutePhysicsChangeRigidBodyEnableLayer-
// MaskByLayerHitMaskEntity node does it (its enter, main+0xdccd70, reads the mask at body+0x120 only when body+0x68 is
// 0 and no change is pending: [body+0x60]+0x100 bit 14), walking the lists as OneshotChangeForceNoHitMode main+0x295f0d0
// does ([[actor+0x270]+0x50]+0x20: entities s32 n +0x18, list +0x20; sensors s32 n +0x38, list +0x40; each entry [+8] a
// group of s32 n +0x10, 0x18-byte items at +0x18, the body at item +8). Cited in P1 f876719d1 (our Link's bodies then).
// The copy is never given its masks back (it is deleted, never shown as a body again); with no world contact it is
// put on its player's sampled place every frame (the anchor Link stands on the form's place on the form's game).
struct Body {
    std::uint64_t body = 0;
    std::uint64_t mask = 0;  // body+0x120
    bool settled = false;    // no pending change (the node's own read rule)
};
// The bodies to set to mask 0 now: each with a layer on and settled, each once; an unsettled one waits a frame.
std::vector<std::uint64_t> BodiesToClear(const std::vector<Body>& now);

inline constexpr std::uint64_t kLayerMaskSetter = 0x15b3a0;  // (body, u64 mask)
inline constexpr std::uint64_t kActorComponents = 0x270;
inline constexpr std::uint64_t kComponentPhysics = 0x50;     // [actor+0x270]+0x50
inline constexpr std::uint64_t kPhysicsBodies = 0x20;        // -> the body lists
inline constexpr std::uint64_t kBodyMask = 0x120, kBodyPendingA = 0x68, kBodyPendingB = 0x60, kPendingFlags = 0x100;
inline constexpr std::uint64_t kPendingBit = 1ull << 14;
inline constexpr std::int32_t kMaxBodyList = 64;  // (a sanity bound for the read)

// The bodies of `actor` as the game's OneshotChangeForceNoHitMode walks them (Body). A part unread: skipped.
// `read(address, out, size)` reads guest memory (the form copies' and the director's row-409 stand-in's Guest::Read).
template <class Read>
std::vector<Body> ReadBodies(Read&& read, std::uint64_t actor) {
    std::vector<Body> out;
    std::uint64_t table = 0, physics = 0, lists = 0;
    if (actor == 0 || !read(actor + kActorComponents, &table, sizeof table) || table == 0 ||
        !read(table + kComponentPhysics, &physics, sizeof physics) || physics == 0 ||
        !read(physics + kPhysicsBodies, &lists, sizeof lists) || lists == 0) {
        return out;
    }
    constexpr std::array<std::pair<std::uint64_t, std::uint64_t>, 2> kLists{{{0x18, 0x20}, {0x38, 0x40}}};
    for (const auto& [count_at, list_at] : kLists) {
        std::int32_t n = 0;
        std::uint64_t list = 0;
        if (!read(lists + count_at, &n, sizeof n) || n <= 0 || n > kMaxBodyList ||
            !read(lists + list_at, &list, sizeof list) || list == 0) {
            continue;
        }
        for (std::int32_t i = 0; i < n; ++i) {
            std::uint64_t entry = 0, group = 0, items = 0;
            std::int32_t m = 0;
            if (!read(list + 8 * static_cast<std::uint64_t>(i), &entry, sizeof entry) || entry == 0 ||
                !read(entry + 8, &group, sizeof group) || group == 0 ||
                !read(group + 0x10, &m, sizeof m) || m <= 0 || m > kMaxBodyList ||
                !read(group + 0x18, &items, sizeof items) || items == 0) {
                continue;
            }
            for (std::int32_t j = 0; j < m; ++j) {
                Body b;
                std::uint64_t a = 0, pending = 0, flags = 0;
                if (!read(items + 0x18 * static_cast<std::uint64_t>(j) + 8, &b.body, sizeof b.body) ||
                    b.body == 0 || !read(b.body + kBodyMask, &b.mask, sizeof b.mask) ||
                    !read(b.body + kBodyPendingA, &a, sizeof a) ||
                    !read(b.body + kBodyPendingB, &pending, sizeof pending)) {
                    continue;
                }
                b.settled = a == 0 && (pending == 0 || (read(pending + kPendingFlags, &flags, sizeof flags) &&
                                                        (flags & kPendingBit) == 0));
                out.push_back(b);
            }
        }
    }
    return out;
}

// KILL_CREDIT received: the counter to credit when it is for us (`self`, our player number; 0 not known: none) and
// `counter_of` names one for the dead enemy (CoopEnemyFormsUnlock::CounterFor: a variant folds to the kind it counts).
std::optional<std::uint32_t> CreditFor(const proto::KillCredit& m, std::uint8_t self,
                                       const std::function<std::optional<std::uint32_t>(std::string_view)>& counter_of);

// The form's game: what to send.
class Sender {
public:
    static constexpr std::uint64_t kMovesRepeatMs = 200;
    struct Ours {
        bool on = false;
        std::uint32_t epoch = 0;  // our form Session's epoch (0: none yet)
        std::string kind;         // the enemy (ef::kForms[i].enemy)
        std::string scene;
    };
    struct Out {
        std::optional<proto::PlayerForm> form;
        std::optional<proto::FormMoves> moves;
    };
    // A move our form's game took (the request action verb's answer kActionTaken) in `epoch`.
    void Taken(std::uint32_t epoch, const proto::BossAction& action);
    // Once a frame in a session. `resend`: a player joined (they hear our form now).
    Out Tick(const Ours& ours, bool resend, std::uint64_t now_ms);
    void Reset();

private:
    std::optional<proto::PlayerForm> sent_;  // the last PLAYER_FORM sent
    std::uint64_t sent_ms_ = 0;
    std::uint32_t moves_epoch_ = 0;
    proto::FormMoves moves_;
    std::uint32_t moves_sent_seq_ = 0;
    std::uint64_t moves_sent_ms_ = 0;
};

// Every other game: the others' forms.
class Copies {
public:
    static constexpr std::uint64_t kStaleMs = 12000;  // no PLAYER_FORM this long: off (two repeats lost, and some)
    static constexpr std::uint64_t kMakeMs = 4000;    // a wanted copy not live this long: given up for its epoch
    void Form(const proto::PlayerForm& m, std::uint64_t now_ms);
    void Moves(const proto::FormMoves& m);
    void Forget(std::uint8_t player);  // PLAYER_LEFT
    void Clear();

    struct Want {
        std::uint8_t player = 0;
        std::uint32_t epoch = 0;
        std::string actor;  // CoopFormCopy_<X>
        bool operator==(const Want&) const = default;
    };
    // Once a frame: the copies to have now. `scene` our scene (none: no copy), `pack` the installed pack's form and
    // copy actors (coop_puppet.json "forms"). `gave_up` gets the players given up this call (for a log line).
    std::vector<Want> Plan(const std::optional<std::string>& scene, const std::set<std::string>& pack,
                           std::uint64_t now_ms, std::vector<Want>* gave_up = nullptr);
    // The game's side: whether `player`'s copy of `epoch` is on our actor list now.
    void Live(std::uint8_t player, std::uint32_t epoch, bool live);
    // The players whose Link copy is hidden now: their form's copy is wanted and live.
    std::set<std::uint8_t> HideLinkOf() const;

    struct Next {
        std::vector<proto::FormMove> moves;  // to ask in this order
        bool restart = false;                // started from the newest move (fresh copy, or missed some)
    };
    // The moves `player`'s copy of `epoch` asks after `done` (the seq of its newest asked move, 0 none).
    Next After(std::uint8_t player, std::uint32_t epoch, std::uint32_t done) const;

private:
    struct Player {
        std::optional<proto::PlayerForm> form;
        std::uint64_t heard_ms = 0;
        std::optional<proto::FormMoves> moves;  // the newest of the newest epoch heard
        bool wanted = false;
        std::uint64_t wanted_ms = 0;  // since when (this epoch, this scene)
        std::uint32_t given_up = 0;   // the epoch given up (0 none)
        bool live = false;
    };
    std::map<std::uint8_t, Player> players_;
};

}  // namespace CoopFormCopies
