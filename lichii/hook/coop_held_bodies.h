// SPDX-License-Identifier: GPL-3.0-or-later
//
// A289 (a carrier stopped in front of a door): a lifted player's bodies touch nothing while a Lifter holds them.
//
// The game lets Link carry Ruto through a door: her LiftableType is one of those QueryPlayerIsKeepLiftableDoorMove
// keeps, and her AI swaps her body for a small 'Lifting' shape (0.85 m) while she is bound, so child Link's hands and
// she pass under the 2.5 m opening of a dungeon door. A lifted player has her Liftable, not her AI: Link's whole
// standing body (1.17 m child, 1.68 m adult) stayed on over the carrier's hands, which could meet the lintel (not
// proven: in a game the carrier still stopped with the bodies off; coop_carry_door.h has the rest). Her small shape
// does not fit either on an adult carrier (hands at about 1.7 m: 2.55 m), a carry the game never has. So the entity
// bodies of a held player leave every layer, by the game's own layer-mask setter (CoopFormAnchor::addr::
// kLayerMaskSetter: what its node ...ChangeRigidBodyEnableLayerMaskByLayerHitMaskEntity calls for as long as it runs,
// the body's own mask back when it leaves). The Lifter carries the body, not the ground. The sensors stay: hits, areas
// and doors see the player as before.
//
// One rule for every lifted player here: our own Link in another's hands, a copy in ours, a copy in a third player's.
// Pure (tests/lichii/held_bodies_test.cpp); the glue is HeldBodiesCaller (coop_objects.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "coop_form_anchor.h"
#include "coop_hv_possess.h"

namespace CoopHeldBodies {

using Body = CoopFormAnchor::EntityOff::Body;
using Set = CoopFormAnchor::EntityOff::Set;

inline constexpr std::uint64_t kEveryLayer = ~std::uint64_t{0};

// A player's body here this frame: read present (the caller's check), with its entity bodies.
struct Seen {
    std::uint64_t actor = 0;
    std::uint32_t id = 0;  // the actor's own id (CoopLiftPlayer::held::kActorId): an address is used again, an id is not
    bool held = false;     // a Lifter holds it now (the game's own word)
    std::vector<Body> bodies;
};

class Keeper {
public:
    static constexpr std::size_t kMax = 32;
    // `bits`: the layers taken off.
    explicit Keeper(std::uint64_t bits = kEveryLayer) : bits_(bits) {}
    // This actor has an entry: its bodies are to be read, and are no other keeper's to take.
    bool Keeps(std::uint64_t actor) const {
        for (const Entry& e : entries_) {
            if (e.actor == actor) return true;
        }
        return false;
    }
    // This body's own mask is kept here: it is to be read until it is given back.
    bool KeepsBody(std::uint64_t actor, std::uint64_t body) const {
        for (const Entry& e : entries_) {
            if (e.actor == actor) return e.bodies.Keeps(body);
        }
        return false;
    }
    std::vector<std::uint64_t> Actors() const {
        std::vector<std::uint64_t> out;
        for (const Entry& e : entries_) out.push_back(e.actor);
        return out;
    }

    // Once a frame: builds the setter calls to make. An actor not seen this frame (a load, a read that failed) is left
    // as it is and gets its masks back when seen again; its address with another id is another actor: forgotten.
    // Masks go back only once every body reads settled: until our own change is applied the body still shows its old
    // mask, EntityOff::Back would take that for the game's own, and the change would then land for good.
    std::size_t Begin(const std::vector<Seen>& now) {
        for (const Seen& s : now) {
            if (s.actor == 0) continue;
            auto it = entries_.begin();
            while (it != entries_.end() && it->actor != s.actor) ++it;
            if (it != entries_.end() && it->id != s.id) {
                entries_.erase(it);
                it = entries_.end();
            }
            if (it == entries_.end()) {
                if (!s.held) continue;
                if (entries_.size() >= kMax) entries_.erase(entries_.begin());
                entries_.push_back(Entry{s.actor, s.id, false, false, CoopHvPossess::CarriedBodies{bits_}});
                it = entries_.end() - 1;
            }
            if (!s.held && it->bodies.Kept() && !Settled(s.bodies)) continue;
            it->bodies.Begin(s.held, s.bodies);
            it->held = s.held;
            it->seen = true;
        }
        std::size_t calls = 0;
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (it->seen && !it->held && !it->bodies.Kept() && !it->bodies.Next()) {
                it = entries_.erase(it);  // nothing off, nothing owed
                continue;
            }
            if (it->seen && it->bodies.Next()) ++calls;
            ++it;
        }
        return calls;
    }
    // The call to make next, none when this frame's are made. It stays next until Done.
    std::optional<Set> Next() const {
        for (const Entry& e : entries_) {
            if (!e.seen) continue;
            if (const auto set = e.bodies.Next()) return set;
        }
        return std::nullopt;
    }
    void Done() {
        for (Entry& e : entries_) {
            if (e.seen && e.bodies.Next()) {
                e.bodies.Done();
                return;
            }
        }
    }
    // The frame is over (cut short by the call cap or not): an unmade 'off' is asked again from the next read, an
    // unmade 'back' goes on.
    void FrameCut() {
        for (Entry& e : entries_) {
            e.bodies.FrameCut();
            e.seen = false;
        }
    }
    std::size_t Size() const { return entries_.size(); }
    void Reset() { entries_.clear(); }

private:
    struct Entry {
        std::uint64_t actor = 0;
        std::uint32_t id = 0;
        bool seen = false;
        bool held = false;
        CoopHvPossess::CarriedBodies bodies{kEveryLayer};
    };
    static bool Settled(const std::vector<Body>& bodies) {
        if (bodies.empty()) return false;  // (not read)
        for (const Body& b : bodies) {
            if (!b.settled) return false;
        }
        return true;
    }
    std::uint64_t bits_;
    std::vector<Entry> entries_;
};

}  // namespace CoopHeldBodies
