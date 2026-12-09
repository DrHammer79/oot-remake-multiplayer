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
// fix-owner5c-u4 round 2 (review-owner5c-u4 item 1): every branch of that function for an actor slot takes the place
// the slot keeps for its target (Player: slot+0x68.., Enemy: slot+0x20..), whatever the affiliation, EXCEPT one: a
// Player slot while our Link's mode word (Link+0xb4c) reads 3 answers our Link's own wait place (Link+0xaf0..0xaf8),
// with the slot's side words (slot+0xac, +0xb8, +0xc4) and a zero third output (c_025.cpp:15189-15231, L_7100467604/
// L_7100467610). Her slots keep another player's PARKED body (the real Player twin 500 m above their place, a donor or
// a plain puppet hidden under the floor, a lift's spare): the game's own slot fill does not read the attention valid
// switch that keeps those bodies out of the lock-on (row 382/433 CopyAim; owner5c P1 log: id 871 = 0x367 switched "no
// target" at 76239, still in her slots to 107134). So she went 500 m away on her own pick, with or without ZL, Player
// or Enemy byte alike. For a slot holding such a parked body the module answers the call itself with that one branch:
// our Link's wait place, so she waits by our Link exactly as the game places her there. Shown bodies are untouched.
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
// Round 2: the function's own "our Link's wait place" branch (c_025.cpp:15056-15080, 15222-15231).
inline constexpr std::uint64_t kGameSystemGot = 0x4c7e178;  // main+: GOT -> the global holding the game system
inline constexpr std::uint64_t kSystemPlayerHolder = 0x1f0; // system: -> the holder of our Player
inline constexpr std::uint64_t kHolderCount = 0x50;         // holder: u32, at least kHolderCountMin or no Player
inline constexpr std::uint32_t kHolderCountMin = 36;
inline constexpr std::uint64_t kHolderInner = 0x58;         // holder: -> inner
inline constexpr std::uint64_t kInnerPlayer = 0x110;        // inner: -> our Link (the Player actor)
inline constexpr std::uint64_t kLinkWaitPlace = 0xaf0;      // Link: 3 floats, Navi's wait place by our Link
inline constexpr std::array<std::uint64_t, 3> kSlotSide{0xac, 0xb8, 0xc4};  // slot: the second output's 3 floats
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

// Round 2: our Link actor as the calc thread last saw it (CoopObjects::OurLinkActor), 0 none. The wrap answers a parked
// slot only when the game's own Player chain names this same actor.
inline std::atomic<std::uint64_t>& TheOurLink() {
    static std::atomic<std::uint64_t> link{0};
    return link;
}

// What a call changed (the caller keeps one per thread).
struct Held {
    std::uint64_t slot = 0;     // the slot whose byte we set to Enemy; 0: none
    std::uint32_t id = kNoId;   // its target's id (for the log)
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

// Phase 1 (after the game's function). Puts Player back only when a slot is held and its byte still reads Enemy (a
// value anyone else wrote meanwhile is theirs); always forgets the held slot. Returns true when it stored.
template <class Read, class Write>
bool Leave(Read&& read, Write&& write, Held& held) {
    const std::uint64_t slot = held.slot;
    held = Held{};
    if (slot == 0) return false;
    std::uint8_t affiliation = 0;
    if (!read(slot + addr::kSlotAffiliation, &affiliation, sizeof affiliation) || affiliation != kEnemy) return false;
    const std::uint8_t player = kPlayer;
    return write(slot + addr::kSlotAffiliation, &player, sizeof player);
}

// Round 2, phase 0: when the slot is an actor slot holding another player's PARKED body (`parked`), answers the call
// as the game's own "our Link's wait place" branch does and returns that body's id (the wrap then skips the function,
// x0 = 1 as it always returns): out_place (x1) = Link+0xaf0..0xaf8, out_side (x2) = slot+0xac/+0xb8/+0xc4, out_zero
// (x3) = 0,0,0; a null output is not written, as the game skips it. Our Link is the game's chain ([[[[main+GOT]+0x1f0]
// +0x58]+0x110], count +0x50 >= 36), and must be `our_link` (the calc thread's Link: the right type, no cast to make).
// Any unread word, a non-finite place, another Link, or a refused write: nothing answered (the game runs as before).
template <class Read, class Write>
std::optional<std::uint32_t> AnswerParked(Read&& read, Write&& write, std::uint64_t main_base, std::uint64_t our_link,
                                          std::uint64_t slot, const Bodies& parked, std::uint64_t out_place,
                                          std::uint64_t out_side, std::uint64_t out_zero) {
    if (slot == 0 || main_base == 0 || our_link == 0 || parked.Empty()) return std::nullopt;
    std::uint8_t kind = 0;
    std::uint32_t id = kNoId;
    if (!read(slot + addr::kSlotKind, &kind, sizeof kind) || kind != kActorSlot ||
        !read(slot + addr::kSlotActorId, &id, sizeof id) || !parked.Has(id)) {
        return std::nullopt;
    }
    std::uint64_t got = 0, system = 0, holder = 0, inner = 0, link = 0;
    std::uint32_t count = 0;
    if (!read(main_base + addr::kGameSystemGot, &got, sizeof got) || got == 0 || !read(got, &system, sizeof system) ||
        system == 0 || !read(system + addr::kSystemPlayerHolder, &holder, sizeof holder) || holder == 0 ||
        !read(holder + addr::kHolderCount, &count, sizeof count) || count < addr::kHolderCountMin ||
        !read(holder + addr::kHolderInner, &inner, sizeof inner) || inner == 0 ||
        !read(inner + addr::kInnerPlayer, &link, sizeof link) || link != our_link) {
        return std::nullopt;
    }
    std::array<float, 3> place{}, side{};
    if (!read(link + addr::kLinkWaitPlace, place.data(), sizeof place)) return std::nullopt;
    for (std::size_t i = 0; i < 3; ++i) {
        if (!read(slot + addr::kSlotSide[i], &side[i], sizeof side[i])) return std::nullopt;
    }
    for (const float v : place) {
        if (!(v == v) || v > 1e9f || v < -1e9f) return std::nullopt;  // not finite
    }
    const std::array<float, 3> zero{};
    if ((out_place != 0 && !write(out_place, place.data(), sizeof place)) ||
        (out_side != 0 && !write(out_side, side.data(), sizeof side)) ||
        (out_zero != 0 && !write(out_zero, zero.data(), sizeof zero))) {
        return std::nullopt;
    }
    return id;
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
