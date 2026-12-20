// SPDX-License-Identifier: GPL-3.0-or-later
//
// design-trial-weapon-looks-0144 (Trial of Courage weapon looks), phase Q: a weapon with an element upgrade wears that
// element on its OWN effect user while it is in the hand (design F1: a held weapon's look is a key on the weapon's own
// ELink user, never on Link's). Phase Q is the Ember Stick: our Link's drawn Deku Stick plays its own Chemical_FireStart
// (the flash as it catches) and Chemical_Fire (flame, heat haze, smoke, embers while swinging), the keys the stick's
// user Item_DekuStick ships (docs/puppet.md "A lit Deku stick"). A picture only: the stick's chemistry is never
// written, so nothing is lit by it and its hits stay the row's own (the struck enemy's Burning look stays P3's).
// Others see it through PLAYER_EQUIP component 17 (`lit`): PlayerReader::read_lit sees Chemical_Fire playing on our
// stick's user and every other screen starts the same key on its copy (coop_puppet_flame.h).
//
// The game's own calls (the same as coop_puppet_flame.h, design F6):
// - before a start: kFindPlaying (user, &handle, "Chemical_Fire"): the stick already burns (a real fire caught at a
//   torch, the chemistry's): ours is not started, never two flames;
// - start: kSearchAsset (accessor, &asset, key), then kEmit (user, &asset, &handle, 0);
// - stop: kKill (&handle) on OUR emit's handle (the handle's serial is checked by the game: a stale one is ignored, and a
//   real fire's own event is never the one killed).
// While ours plays, the stick catching a real fire (CoopBurnLook::RealFire on the stick's chemistry) stops ours.
// Rule: ours plays exactly while (the row's element has keys for the item) AND (our Link holds that piece) AND (it is
// drawn: actor state 4) AND (no real fire). A piece made again or gone took its effect with it (nothing to kill).
// No emulator code in the pure part: coop_weapon_look_game.cpp reads the piece and runs the calls.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "coop_rogue_arsenal.h"

namespace CoopPuppet {
class Guest;
struct Call;
}  // namespace CoopPuppet

namespace CoopWeaponLook {

using Element = CoopRogueArsenal::Element;
using Item = CoopRogueArsenal::Item;

namespace addr {
inline constexpr std::uint64_t kFindPlaying = 0x37416c0;  // (user, &handle, key) -> bool (coop_puppet_flame.h)
inline constexpr std::uint64_t kKill = 0x7cc120;          // (&handle)
inline constexpr std::uint64_t kSearchAsset = 0x43db00;   // (accessor, &asset, key) -> bool
inline constexpr std::uint64_t kEmit = 0x440630;          // (user, &asset, &handle, 0)
}  // namespace addr

// The keys a piece of 'item' plays (start: once as it lights, may be empty; loop: while drawn). Empty loop: no look.
struct Keys {
    std::string_view start{};
    std::string_view loop{};
};

// Phase 2 (design-trial-weapon-looks-noelem-0144 A2): a piece plays a SET of up to three keys, one a LANE: its element
// (one per item, F9), Coop_Look_Edge (it has a SCALE row: hits harder) and Coop_Look_Powder (a MAKE row: sets
// something off). The set travels as 4 look bits a piece (the wire's 4 bits a slot, addendum A2): bits 0-1 the
// element (Element's own numbers: 0 none, 1 frost, 2 flame, 3 storm), bit 2 Edge, bit 3 Powder. One look per kind:
// a second Edge row on a piece changes nothing more.
enum class Lane : std::uint8_t { element, edge, powder };
inline constexpr std::uint8_t kElementBits = 0x3, kEdgeBit = 0x4, kPowderBit = 0x8;
constexpr std::uint8_t BitsOf(Element e) { return static_cast<std::uint8_t>(e) & kElementBits; }
constexpr Element ElementOfBits(std::uint8_t bits) { return static_cast<Element>(bits & kElementBits); }
// An item row's look bits by its own on-hit block (addendum G1: an element only on a COND row; every other item row
// is a SCALE row -> Edge or a MAKE row -> Powder). Not an item row: none.
constexpr std::uint8_t BitsOf(const CoopRogueArsenal::Row& row) {
    if (row.kind != CoopRogueArsenal::Kind::item) return 0;
    if (row.element != Element::none) return BitsOf(row.element);
    switch (row.on_hit.block) {
    case CoopRogueArsenal::HitBlock::scale: return kEdgeBit;
    case CoopRogueArsenal::HitBlock::make: return kPowderBit;
    case CoopRogueArsenal::HitBlock::cond:
    case CoopRogueArsenal::HitBlock::none: break;
    }
    return 0;
}
// Two rows' bits on one piece: the flags add up; the element is the first one's (one element an item: F9).
constexpr std::uint8_t Merge(std::uint8_t a, std::uint8_t b) {
    const std::uint8_t element = (a & kElementBits) != 0 ? (a & kElementBits) : (b & kElementBits);
    return static_cast<std::uint8_t>(element | ((a | b) & (kEdgeBit | kPowderBit)));
}
// The look bits our rows give each piece family (from CoopRogueItemsGame::LookBits per exact item).
struct Wants {
    std::uint8_t stick = 0;
    std::uint8_t sword = 0;   // Item::sword rows: every sword
    std::uint8_t kokiri = 0;  // named swords (Covers): only that sword's own hits, so only that sword wears them
    std::uint8_t master = 0;
    std::uint8_t great = 0;   // the Biggoron's Sword and the Giant's Knife (a broken knife is only "sword")
};
// The bits the drawn sword 'weapon' (CoopPvpNative weapon id, kHeld* numbers) wears.
constexpr std::uint8_t SwordBits(const Wants& w, std::uint32_t weapon) {
    using namespace CoopRogueArsenal;
    const std::uint8_t named = weapon == kHeldKokiri                               ? w.kokiri
                               : weapon == kHeldMaster                             ? w.master
                               : weapon == kHeldBiggoron || weapon == kHeldGiant ? w.great
                                                                                   : 0;
    return Merge(w.sword, named);
}
// The bits any sword could wear (Wanted: a sword row of any kind owned).
constexpr std::uint8_t AnySwordBits(const Wants& w) { return Merge(Merge(w.sword, w.kokiri), Merge(w.master, w.great)); }

// The key 'item''s piece plays on 'lane' for look bits 'bits'. Phase Q: the stick's own flame. Phase 2: the five swords
// wear the pack's Coop_Look_* keys (P1 adds them to each sword's own ELink user; a pack without them: refused once).
// P4 adds the other held pieces (design 4.5, addendum A3).
constexpr Keys KeysFor(Item item, Lane lane, std::uint8_t bits) {
    const Item family = CoopRogueArsenal::FamilyOf(item);
    switch (lane) {
    case Lane::element:
        if (family == Item::stick && ElementOfBits(bits) == Element::flame) {
            return Keys{"Chemical_FireStart", "Chemical_Fire"};
        }
        if (family == Item::sword) {
            switch (ElementOfBits(bits)) {
            case Element::frost: return Keys{{}, "Coop_Look_Frost"};
            case Element::flame: return Keys{{}, "Coop_Look_Flame"};
            case Element::storm: return Keys{{}, "Coop_Look_Storm"};
            case Element::none: break;
            }
        }
        return {};
    case Lane::edge: return family == Item::sword && (bits & kEdgeBit) != 0 ? Keys{{}, "Coop_Look_Edge"} : Keys{};
    case Lane::powder: return family == Item::sword && (bits & kPowderBit) != 0 ? Keys{{}, "Coop_Look_Powder"} : Keys{};
    }
    return {};
}
constexpr Keys KeysFor(Item item, Element element) { return KeysFor(item, Lane::element, BitsOf(element)); }
constexpr std::string_view PieceName(Item item) {
    switch (CoopRogueArsenal::FamilyOf(item)) {
    case Item::stick: return "stick";
    case Item::sword: return "sword";
    default: return "piece";
    }
}
constexpr std::string_view LaneName(Lane lane, std::uint8_t bits) {
    switch (lane) {
    case Lane::element:
        switch (ElementOfBits(bits)) {
        case Element::frost: return "frost";
        case Element::flame: return "flame";
        case Element::storm: return "storm";
        case Element::none: break;
        }
        return "look";
    case Lane::edge: return "edge";
    case Lane::powder: return "powder";
    }
    return "look";
}

// What the game side read of our Link's piece of the item (the calc thread).
struct Piece {
    std::uint64_t actor = 0;  // 0: our Link holds none
    bool drawn = false;       // in the hand (actor state 4), not put away
    bool user = false;        // it has an ELink user with a resource accessor (else asked again next frame)
    bool real_fire = false;   // the chemistry's own flame plays on it
};

enum class Op : std::uint8_t { none, find, search, emit, kill };
inline constexpr int kStartHandle = 0, kLoopHandle = 1;
struct Ask {
    Op op = Op::none;
    std::string_view key{};  // find / search: the key
    int handle = kLoopHandle;  // find / emit / kill: which of the two handles
    std::uint64_t actor = 0;   // the piece whose user the call goes to
};

using Say = std::function<void(const std::string&)>;

class Look {
public:
    static constexpr std::uint64_t kRealWaitMs = 1000;  // the piece already burned: asked again this much later
    static constexpr unsigned kMaxLines = 64;          // lines a session

    // The next call for 'item''s 'lane' (look bits 'bits' our rows give the piece; 0: no row), or none. Not while a call
    // is pending. One Look plays one key: a piece's set is one Look a lane (phase 2).
    std::optional<Ask> Next(Item item, Lane lane, std::uint8_t bits, const Piece& p, std::uint64_t now_ms,
                            const Say& say) {
        if (pending_ != Step::idle) return std::nullopt;
        now_ms_ = now_ms;
        const std::string name(PieceName(item));
        if ((on_ || step_ != Step::idle) && p.actor != actor_) {
            if (on_) Line(say, "weapon-look: " + name + " " + Elem() + " off (the piece is gone or made again: its effect went with it)");
            Reset();
        }
        const Keys keys = KeysFor(item, lane, bits);
        const bool wanted = !keys.loop.empty() && p.actor != 0 && p.drawn && p.user && !p.real_fire;
        if (step_ == Step::idle) {
            if (on_ && (!wanted || keys.loop != keys_.loop)) {  // (another key wanted: this one out first)
                why_ = keys.loop.empty()                            ? "the row is gone"
                       : keys.loop != keys_.loop                    ? "the row changed"
                       : p.real_fire                                ? "a real fire caught it"
                       : !p.drawn                                   ? "put away"
                                                                    : "no effect user";
                step_ = Step::kill;
            } else if (!on_ && wanted && p.actor != refused_ && now_ms >= real_until_) {
                actor_ = p.actor;
                keys_ = keys;
                label_ = LaneName(lane, bits);
                step_ = Step::find;
            } else {
                return std::nullopt;
            }
        } else if (step_ != Step::kill && !wanted) {
            Reset();  // a start under way, no longer wanted: nothing of ours plays yet (a flash may)
            return std::nullopt;
        }
        Ask a;
        switch (step_) {
        case Step::find: a = Ask{Op::find, keys_.loop, kLoopHandle, actor_}; break;
        case Step::start_search: a = Ask{Op::search, keys_.start, kStartHandle, actor_}; break;
        case Step::start_emit: a = Ask{Op::emit, keys_.start, kStartHandle, actor_}; break;
        case Step::loop_search: a = Ask{Op::search, keys_.loop, kLoopHandle, actor_}; break;
        case Step::loop_emit: a = Ask{Op::emit, keys_.loop, kLoopHandle, actor_}; break;
        case Step::kill: a = Ask{Op::kill, keys_.loop, kLoopHandle, actor_}; break;
        case Step::idle: return std::nullopt;
        }
        pending_ = step_;
        step_ = Step::idle;
        return a;
    }

    // Phase Q's form: the element lane of 'item' for an owned element 'want'.
    std::optional<Ask> Next(Item item, Element want, const Piece& p, std::uint64_t now_ms, const Say& say) {
        return Next(item, Lane::element, BitsOf(want), p, now_ms, say);
    }

    // The call Next gave was made; 'found' = its result's bit 0 (find / search).
    void Finish(bool found, Item item, const Say& say) {
        const Step done = pending_;
        pending_ = Step::idle;
        const std::string name(PieceName(item));
        switch (done) {
        case Step::find:
            if (found) {
                Line(say, "weapon-look: " + name + " already plays " + std::string(keys_.loop) +
                              " (the game's own, or one we no longer hold): ours not started");
                real_until_ = now_ms_ + kRealWaitMs;
                actor_ = 0;
            } else {
                step_ = keys_.start.empty() ? Step::loop_search : Step::start_search;
            }
            break;
        case Step::start_search: step_ = found ? Step::start_emit : Step::loop_search; break;
        case Step::start_emit: step_ = Step::loop_search; break;
        case Step::loop_search:
            if (found) {
                step_ = Step::loop_emit;
            } else {
                Line(say, "weapon-look: " + name + " refused: its effect user has no '" + std::string(keys_.loop) +
                              "' (an old pack, or a mod replaced ELink2): no look, nothing else changes");
                refused_ = actor_;
                actor_ = 0;
            }
            break;
        case Step::loop_emit:
            on_ = true;
            Line(say, "weapon-look: " + name + " " + Elem() + " on (" + std::string(keys_.loop) +
                          " on its own effect user; a picture only, nothing lit)");
            break;
        case Step::kill:
            Line(say, "weapon-look: " + name + " " + Elem() + " off (" + why_ + ")");
            Reset();
            break;
        case Step::idle: break;
        }
    }
    // The call Next gave was not made: asked again.
    void Dropped() {
        if (pending_ != Step::idle) step_ = std::exchange(pending_, Step::idle);
    }
    // Something plays or is under way (the caller keeps stepping until it is put out).
    bool Busy() const { return on_ || step_ != Step::idle || pending_ != Step::idle; }
    bool On() const { return on_; }
    std::uint64_t Actor() const { return actor_; }

private:
    enum class Step : std::uint8_t { idle, find, start_search, start_emit, loop_search, loop_emit, kill };
    void Reset() {
        on_ = false;
        step_ = Step::idle;
        actor_ = 0;
    }
    std::string Elem() const { return std::string(label_); }
    void Line(const Say& say, const std::string& line) {
        if (lines_ < kMaxLines && say) {
            ++lines_;
            say(line);
        }
    }
    Step step_ = Step::idle;
    Step pending_ = Step::idle;
    std::uint64_t actor_ = 0;
    Keys keys_{};
    std::string_view label_ = "look";
    bool on_ = false;
    std::uint64_t refused_ = 0;
    std::uint64_t real_until_ = 0;
    std::uint64_t now_ms_ = 0;
    std::string why_;
    unsigned lines_ = 0;
};

}  // namespace CoopWeaponLook

// The game side (coop_weapon_look_game.cpp): our own Link's pieces, inside the Link-side rows' caller
// (coop_rogue_effects_link_game.cpp, its lock held, its block). Idle (no element row owned, nothing playing): no read.
namespace CoopWeaponLookGame {

// The looks the game side runs (phase 2): the stick's element lane (Q) and the drawn sword's three lanes.
inline constexpr std::size_t kLooks = 4;
// Our look's room in the caller's block, from 'base': the key's text, the search's asset, two 16-byte handles a look.
inline constexpr std::uint64_t kText = 0x00;
inline constexpr std::uint64_t kTextMax = 0x20;
inline constexpr std::uint64_t kAsset = 0x20;
inline constexpr std::uint64_t kHandles = 0x28;
inline constexpr std::uint64_t kHandleSize = 0x10;
inline constexpr std::uint64_t kSize = kHandles + 2 * kHandleSize * kLooks;

// Any thread: a look plays or a step is under way.
bool Busy();
// Wanted at all: an owned row with a look on a piece, or something still to put out.
bool Wanted(const CoopWeaponLook::Wants& wants);
// The calc thread: the next call (our Link 'link', never 0), or none. 'wants': the look bits our item rows give.
std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t base,
                                     const CoopWeaponLook::Wants& wants, std::uint64_t now_ms);
void Finish(std::uint64_t result);
void Dropped();

}  // namespace CoopWeaponLookGame
