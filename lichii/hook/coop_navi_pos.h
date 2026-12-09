// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-fix-494 option C (row 494 = 481, "Navi doesn't go above player puppets"; patch 0075, hos_coop_navi_pos.h).
// The game's "where does Navi fly for this target slot" (main+0x467340, c_025.cpp:15043) treats a slot whose target's
// affiliation byte (slot+0xdf) reads 3 (Player) as LINK: her wait place beside the shoulder, measured from that body's
// root, and never the Navi manager's place. Another player's body (`_Pvp` copy, native twin, a formed player's unseen
// Link body) carries the Player's AffiliationRef, so she parks beside its face. While the game runs that function for a
// slot that holds ANOTHER player's body, the byte reads 1 (Enemy); it is put back to 3 when the function returns. Her
// own AI then flies to the manager's place (NaviPos + the copy's CenterPosOffset 0.6 = over the head), as on a Foe.
// Our own Link is never touched; nothing of ours moves our Navi.
//
// Threads: AI queries may run off the main thread, so the wrap reads a small fixed-size id snapshot that the
// once-a-frame glue publishes (atomics only), and keeps the slot it changed per thread (the caller's thread_local).
// The two other game readers of the byte (QueryTargetGetTargetAffiliation f_7102aee220, QueryTargetGetTargetInfoActor
// f_7102aee610) read the EXECUTING actor's own slot array ([[[node+8]+8]+0x1f0]+0x270]+0x418 +0x28 + i*0x130, as
// QueryTargetGetTargetInfoForNavi f_7102aefd40 does), so only nodes of Navi's own brain, run in order on her AI
// thread, can read her slots; none runs inside the wrapped call. Plain logic, tested in tests/lichii/navi_pos_test.cpp;
// the glue is coop_hookshot.cpp Wrap (HOS_COOP_WRAP_NAVI_POS) and coop_objects.cpp NaviOverrideFrame (the snapshot).
//
// fix-owner5c-u4 round 3 (review-owner5c-u4-r2 item 1). Her slots keep another player's PARKED body (the real Player
// twin 500 m above their place, a donor or a plain puppet hidden under the floor, a lift's spare): the game's own slot
// fill does not read the attention valid switch that keeps those bodies out of the lock-on (row 382/433 CopyAim; owner5c
// P1 log: id 871 = 0x367 switched "no target" at 76239, still in her slots to 107134), so she went 500 m away on her
// own pick, with or without ZL. The function's Player branch (slot byte 3, c_025.cpp:15100-15142; design-fix-494 P3)
// is "her wait place beside the shoulder (main+0x468560 on the Navi manager) + the SLOT actor's root (slot+0x20..0x28)".
// So for a slot holding a parked body, during the call only, the slot's root reads OUR Link's root (actor+0x31c, the
// calc thread's snapshot) and its byte reads Player: the game itself puts her beside our Link's shoulder, as when she
// targets our Link. Phase 1 puts both back (only values still ours). Round 2's AnswerParked is gone: the branch it
// copied (manager mode 3, L_7100467604) reads the Navi MANAGER's target place (manager+0xaf0), not our Link.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace CoopNaviPos {

// Offsets into a Navi target slot (0x130 bytes; design-fix-494 P3/P4, c_025.cpp:15094-15099, c_049.cpp:21713).
namespace addr {
inline constexpr std::uint64_t kSlotKind = 0x12a;         // u8: 2 = an actor slot
inline constexpr std::uint64_t kSlotAffiliation = 0xdf;   // u8: the target's affiliation (3 Player, 1 Enemy)
inline constexpr std::uint64_t kSlotActorId = 0x18;       // u32: the slot's ActorLink (slot+8) id (link+0x10)
// Round 3: the slot actor's root the Player branch adds her wait place to (c_025.cpp:15128-15133; design-fix-494 P3).
inline constexpr std::uint64_t kSlotRoot = 0x20;          // 3 x f32
inline constexpr std::uint64_t kActorPosition = 0x31c;    // actor: 3 x f32, its root (CoopPuppet::addr::kActorPosition)
}  // namespace addr

inline constexpr std::uint8_t kActorSlot = 2;
inline constexpr std::uint8_t kPlayer = 3;
inline constexpr std::uint8_t kEnemy = 1;
inline constexpr std::uint32_t kNoId = 0xffffffffu;

// The other players' body ids, published once a frame, read by the wrap on any thread. Fixed size: 4 players x up to
// 4 bodies each fit with room. Seqlock-free: each id is its own atomic and `count` is stored last (release), so a
// reader sees at worst a mix of two frames' ids, never a torn id; an id that left one frame ago only means one more
// call with the byte as Enemy on a body that is going away.
class Bodies {
public:
    static constexpr std::size_t kMax = 24;

    void Publish(const std::vector<std::uint32_t>& ids, std::uint32_t own_link_id) {
        std::size_t n = 0;
        for (const std::uint32_t id : ids) {
            if (id == kNoId || id == own_link_id || n >= kMax) continue;
            ids_[n++].store(id, std::memory_order_relaxed);
        }
        own_.store(own_link_id, std::memory_order_relaxed);
        count_.store(n, std::memory_order_release);
    }
    void Clear() { count_.store(0, std::memory_order_release); }
    bool Empty() const { return count_.load(std::memory_order_acquire) == 0; }
    // True for another player's body; never for our own Link's id or none.
    bool Has(std::uint32_t id) const {
        const std::size_t n = count_.load(std::memory_order_acquire);
        if (n == 0 || id == kNoId || id == own_.load(std::memory_order_relaxed)) return false;
        for (std::size_t i = 0; i < n && i < kMax; ++i) {
            if (ids_[i].load(std::memory_order_relaxed) == id) return true;
        }
        return false;
    }

private:
    std::array<std::atomic<std::uint32_t>, kMax> ids_{};
    std::atomic<std::uint32_t> own_{kNoId};
    std::atomic<std::size_t> count_{0};
};

// Round 3: our Link's root as the calc thread last read it (OurLinkActor + kActorPosition), read by the wrap on any
// thread. Each float is its own atomic and `valid` is stored last (release): at worst a mix of two frames' places.
class LinkPlace {
public:
    void Publish(const std::array<float, 3>& at) {
        for (std::size_t i = 0; i < 3; ++i) at_[i].store(at[i], std::memory_order_relaxed);
        valid_.store(true, std::memory_order_release);
    }
    void Clear() { valid_.store(false, std::memory_order_release); }
    std::optional<std::array<float, 3>> Get() const {
        if (!valid_.load(std::memory_order_acquire)) return std::nullopt;
        std::array<float, 3> at{};
        for (std::size_t i = 0; i < 3; ++i) at[i] = at_[i].load(std::memory_order_relaxed);
        return at;
    }

private:
    std::array<std::atomic<float>, 3> at_{};
    std::atomic<bool> valid_{false};
};

inline LinkPlace& TheLinkPlace() {
    static LinkPlace place;
    return place;
}

inline bool Finite(const std::array<float, 3>& v) {
    for (const float f : v) {
        if (!(f == f) || f > 1e9f || f < -1e9f) return false;
    }
    return true;
}

// What a call changed (the caller keeps one per thread).
struct Held {
    std::uint64_t slot = 0;     // the slot we changed; 0: none
    std::uint32_t id = kNoId;   // its target's id (for the log)
    bool parked = false;        // round 3: a parked body's slot (root and byte), else the Enemy byte only
    std::uint8_t byte_was = 0;  // parked: the byte before the call
    std::array<float, 3> root_was{};  // parked: slot+0x20.. before the call
    std::array<float, 3> root_put{};  // parked: what we stored there (our Link's root)
};

// Phase 0 (before the game's function, x0 = the slot). Stores Enemy into the affiliation byte when: nothing is held
// on this thread, the slot is non-null, its kind reads 2, its byte reads 3 and its id is another player's body. Any
// unreadable read or refused write -> nothing. Returns true when it stored (then `held` names the slot).
// `read(address, out, size)` / `write(address, in, size)` -> false when refused.
template <class Read, class Write>
bool Enter(Read&& read, Write&& write, std::uint64_t slot, const Bodies& bodies, Held& held) {
    if (held.slot != 0 || slot == 0 || bodies.Empty()) return false;
    std::uint8_t kind = 0, affiliation = 0;
    std::uint32_t id = kNoId;
    if (!read(slot + addr::kSlotKind, &kind, sizeof kind) || kind != kActorSlot ||
        !read(slot + addr::kSlotAffiliation, &affiliation, sizeof affiliation) || affiliation != kPlayer ||
        !read(slot + addr::kSlotActorId, &id, sizeof id) || !bodies.Has(id)) {
        return false;
    }
    const std::uint8_t enemy = kEnemy;
    if (!write(slot + addr::kSlotAffiliation, &enemy, sizeof enemy)) return false;
    held.slot = slot;
    held.id = id;
    return true;
}

// Round 3, phase 0: when the slot is an actor slot holding another player's PARKED body (`parked`) and our Link's
// root is known (`link_root`, finite), stores our Link's root into slot+0x20.. and Player into the byte (when it was
// not already), so the game's Player branch answers "beside our Link's shoulder". Nothing held on this thread first.
// A refused write puts back what was stored. Returns true when it stored (then `held` names the slot, parked).
template <class Read, class Write>
bool EnterParked(Read&& read, Write&& write, std::uint64_t slot, const Bodies& parked,
                 const std::optional<std::array<float, 3>>& link_root, Held& held) {
    if (held.slot != 0 || slot == 0 || parked.Empty() || !link_root || !Finite(*link_root)) return false;
    std::uint8_t kind = 0, affiliation = 0;
    std::uint32_t id = kNoId;
    std::array<float, 3> root{};
    if (!read(slot + addr::kSlotKind, &kind, sizeof kind) || kind != kActorSlot ||
        !read(slot + addr::kSlotActorId, &id, sizeof id) || !parked.Has(id) ||
        !read(slot + addr::kSlotAffiliation, &affiliation, sizeof affiliation) ||
        !read(slot + addr::kSlotRoot, root.data(), sizeof root)) {
        return false;
    }
    if (!write(slot + addr::kSlotRoot, link_root->data(), sizeof root)) return false;
    if (affiliation != kPlayer) {
        const std::uint8_t player = kPlayer;
        if (!write(slot + addr::kSlotAffiliation, &player, sizeof player)) {
            write(slot + addr::kSlotRoot, root.data(), sizeof root);
            return false;
        }
    }
    held = Held{};
    held.slot = slot;
    held.id = id;
    held.parked = true;
    held.byte_was = affiliation;
    held.root_was = root;
    held.root_put = *link_root;
    return true;
}

// Phase 1 (after the game's function). Enemy switch: puts Player back only when its byte still reads Enemy. Parked
// (round 3): puts the slot's root back only when it still reads our Link's root, and the byte only when it still reads
// the Player we stored. A value anyone else wrote meanwhile is theirs. Always forgets the held slot. True when it stored.
template <class Read, class Write>
bool Leave(Read&& read, Write&& write, Held& held) {
    const Held was = held;
    held = Held{};
    if (was.slot == 0) return false;
    std::uint8_t affiliation = 0;
    if (was.parked) {
        bool stored = false;
        std::array<float, 3> root{};
        if (read(was.slot + addr::kSlotRoot, root.data(), sizeof root) && root == was.root_put) {
            stored = write(was.slot + addr::kSlotRoot, was.root_was.data(), sizeof root);
        }
        if (was.byte_was != kPlayer && read(was.slot + addr::kSlotAffiliation, &affiliation, sizeof affiliation) &&
            affiliation == kPlayer) {
            stored = write(was.slot + addr::kSlotAffiliation, &was.byte_was, sizeof was.byte_was) || stored;
        }
        return stored;
    }
    if (!read(was.slot + addr::kSlotAffiliation, &affiliation, sizeof affiliation) || affiliation != kEnemy) return false;
    const std::uint8_t player = kPlayer;
    return write(was.slot + addr::kSlotAffiliation, &player, sizeof player);
}

// fix-owner5c-u4 (owner5c symptom 6, "P1's Navi disappeared and never came back"): the snapshot held EVERY other
// player's body (live, parked 500 m under the map, native twins) whenever PvP was on, so her own pick of a near player
// with no ZL (held back by owner5b u6 for the override and NAVI_STATE only) still went Enemy here and she flew over
// that body, and over a PARKED one 500 m down (owner5c P1 log: "navi own: on P2 (id 1292): off body (... 500.29 ...)").
// Only the body of the player her ZL lock holds (CoopNaviState::HeldPlayer, the one NaviTargetNow returns) DRAWN at
// their place (Director::LivePvpAimActor) goes in: never a parked one, never a plain puppet hidden for a hide (round 2,
// review item 2: LivePvpActor can be that one). No held lock: empty, so the Enemy switch does nothing.
struct Candidate {
    std::uint8_t player = 0;
    std::uint32_t id = kNoId;
    bool parked = false;
};
inline std::vector<std::uint32_t> HeldBodyIds(std::uint8_t held, const std::vector<Candidate>& bodies) {
    std::vector<std::uint32_t> ids;
    if (held == 0) return ids;
    for (const Candidate& c : bodies) {
        if (c.player != held || c.parked || c.id == kNoId) continue;
        if (std::find(ids.begin(), ids.end(), c.id) == ids.end()) ids.push_back(c.id);
    }
    return ids;
}
// Round 2: every other player's body that is NOT drawn at their place (`parked` candidates: the parked twin or donor,
// a lift's spare, a plain puppet hidden for a hide), once each; an id also given as shown (parked false) is left out.
inline std::vector<std::uint32_t> ParkedBodyIds(const std::vector<Candidate>& bodies) {
    std::vector<std::uint32_t> ids;
    for (const Candidate& c : bodies) {
        if (!c.parked || c.id == kNoId || c.player == 0) continue;
        const bool shown = std::any_of(bodies.begin(), bodies.end(),
                                       [&c](const Candidate& o) { return !o.parked && o.id == c.id; });
        if (!shown && std::find(ids.begin(), ids.end(), c.id) == ids.end()) ids.push_back(c.id);
    }
    return ids;
}

// One line each time what is published changes: "for P<n> (held)" or "none (no held lock)". Nothing before the first
// held lock (solo, PvP off).
class PublishLog {
public:
    std::optional<std::string> Line(std::uint8_t held, std::size_t count, std::size_t parked = 0) {
        if (held == held_ && count == count_ && parked == parked_) return std::nullopt;
        held_ = held;
        count_ = count;
        parked_ = parked;
        std::string line = held == 0 || count == 0
                               ? std::string("coop: navi pos: bodies published: none (") +
                                     (held == 0 ? "no held lock" : "the held player has no shown body") + ")"
                               : "coop: navi pos: bodies published for P" + std::to_string(held) +
                                     " (held): " + std::to_string(count) + " shown body(ies)";
        return line + "; " + std::to_string(parked) + " parked body(ies): she waits by our Link on them";
    }

private:
    std::uint8_t held_ = 0;
    std::size_t count_ = 0;
    std::size_t parked_ = 0;
};

// The one snapshot the glue publishes and the wrap reads.
inline Bodies& TheBodies() {
    static Bodies bodies;
    return bodies;
}
// Round 2: the other players' parked bodies (ParkedBodyIds), published beside it.
inline Bodies& TheParked() {
    static Bodies bodies;
    return bodies;
}

}  // namespace CoopNaviPos
