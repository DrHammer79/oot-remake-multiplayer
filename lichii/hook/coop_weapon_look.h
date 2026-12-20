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

// The keys a piece of 'item' plays for an owned 'element' (start: once as it lights, may be empty; loop: while drawn).
// Empty loop: no look for that pair. Phase Q has the stick's flame only; P2 / P4 add the Coop_Look_* rows (design 4.5).
struct Keys {
    std::string_view start{};
    std::string_view loop{};
};
constexpr Keys KeysFor(Item item, Element element) {
    if (CoopRogueArsenal::FamilyOf(item) == Item::stick && element == Element::flame) {
        return Keys{"Chemical_FireStart", "Chemical_Fire"};
    }
    return {};
}
constexpr std::string_view PieceName(Item item) {
    return CoopRogueArsenal::FamilyOf(item) == Item::stick ? "stick" : "piece";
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

    // The next call for 'item' (owned element 'want', none: no row), or none. Not while a call is pending.
    std::optional<Ask> Next(Item item, Element want, const Piece& p, std::uint64_t now_ms, const Say& say) {
        if (pending_ != Step::idle) return std::nullopt;
        now_ms_ = now_ms;
        const std::string name(PieceName(item));
        if ((on_ || step_ != Step::idle) && p.actor != actor_) {
            if (on_) Line(say, "weapon-look: " + name + " " + Elem() + " off (the piece is gone or made again: its effect went with it)");
            Reset();
        }
        const Keys keys = KeysFor(item, want);
        const bool wanted = !keys.loop.empty() && p.actor != 0 && p.drawn && p.user && !p.real_fire;
        if (step_ == Step::idle) {
            if (on_ && !wanted) {
                why_ = keys.loop.empty() || keys.loop != keys_.loop ? "the row is gone"
                       : p.real_fire                                ? "a real fire caught it"
                       : !p.drawn                                   ? "put away"
                                                                    : "no effect user";
                step_ = Step::kill;
            } else if (!on_ && wanted && p.actor != refused_ && now_ms >= real_until_) {
                actor_ = p.actor;
                keys_ = keys;
                element_ = want;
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

    // The call Next gave was made; 'found' = its result's bit 0 (find / search).
    void Finish(bool found, Item item, const Say& say) {
        const Step done = pending_;
        pending_ = Step::idle;
        const std::string name(PieceName(item));
        switch (done) {
        case Step::find:
            if (found) {
                Line(say, "weapon-look: " + name + " already plays " + std::string(keys_.loop) +
                              " (the game's own fire): ours not started");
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
    std::string Elem() const {
        switch (element_) {
        case Element::frost: return "frost";
        case Element::flame: return "flame";
        case Element::storm: return "storm";
        case Element::none: break;
        }
        return "look";
    }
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
    Element element_ = Element::none;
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

// Our look's room in the caller's block, from 'base': the key's text, the search's asset, two 16-byte handles.
inline constexpr std::uint64_t kText = 0x00;
inline constexpr std::uint64_t kTextMax = 0x20;
inline constexpr std::uint64_t kAsset = 0x20;
inline constexpr std::uint64_t kHandles = 0x28;
inline constexpr std::uint64_t kHandleSize = 0x10;
inline constexpr std::uint64_t kSize = kHandles + 2 * kHandleSize;

// Any thread: the stick's look plays or a step is under way.
bool Busy();
// Wanted at all: an owned element row with a look, or something still to put out.
bool Wanted(CoopWeaponLook::Element stick);
// The calc thread: the next call (our Link 'link', never 0), or none. 'stick': the element our item rows give the stick.
std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::uint64_t base,
                                     CoopWeaponLook::Element stick, std::uint64_t now_ms);
void Finish(std::uint64_t result);
void Dropped();

}  // namespace CoopWeaponLookGame
