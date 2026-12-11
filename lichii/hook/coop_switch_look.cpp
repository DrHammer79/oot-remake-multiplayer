// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_switch_look.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "coop/protocol/codec.hpp"
#include "coop_logic_set.h"

namespace CoopSwitchLook {

namespace {
std::uint32_t Key(std::string_view name) { return coop::protocol::flag_hash(name) ^ 7u; }

std::array<int, 3> Place(const std::array<float, 3>& at) {
    return {static_cast<int>(std::lround(at[0] * 10.0f)), static_cast<int>(std::lround(at[1] * 10.0f)),
            static_cast<int>(std::lround(at[2] * 10.0f))};
}

bool Near(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return dx * dx + dy * dy + dz * dz <= 0.25f * 0.25f;
}

std::string Where(const std::array<float, 3>& at) {
    char text[64];
    std::snprintf(text, sizeof text, "%.1f %.1f %.1f", static_cast<double>(at[0]), static_cast<double>(at[1]),
                  static_cast<double>(at[2]));
    return text;
}
}  // namespace

Plugs ReadPlugs(const std::vector<CoopLogicProbe::Plug>& plugs) {
    const auto find = [&plugs](std::string_view name, std::uint8_t type) -> const CoopLogicProbe::Plug* {
        const std::uint32_t key = Key(name);
        const auto it = std::find_if(plugs.begin(), plugs.end(),
                                     [key, type](const CoopLogicProbe::Plug& p) { return p.key == key && p.type == type; });
        return it == plugs.end() ? nullptr : &*it;
    };
    const auto value = [](const CoopLogicProbe::Plug* p) -> std::optional<bool> {
        if (p == nullptr || !p->value) return std::nullopt;
        return (*p->value & 1) != 0;
    };
    Plugs out;
    out.stay_down = find(kFirstOn, CoopLogicSet::kInputType) != nullptr || find(kFirstOn, CoopLogicProbe::kBool) != nullptr;
    if (const auto* first_in = find(kFirstOn, CoopLogicSet::kInputType)) {
        out.boot = value(first_in);  // ActorLogicStepSwitchSteppingOn
    } else if (find(kFirstOn, CoopLogicProbe::kBool) != nullptr) {
        out.boot = value(find(kBootUp, CoopLogicSet::kInputType));  // ActorLogicBootUpActorIsFirstOn
    }
    out.on = value(find(kOnState, CoopLogicProbe::kBool));
    if (const auto* r = find(kRespawn, CoopLogicSet::kInputType)) out.respawn = *r;
    return out;
}

std::vector<std::uint64_t> Looker::Tick(const std::vector<Sight>& seen, std::uint64_t now_ms,
                                        std::vector<std::string>& notes) {
    std::vector<std::uint64_t> out;
    std::map<std::array<int, 3>, bool> here;
    for (const Sight& s : seen) here[Place(s.at)] = true;
    for (auto& [place, st] : places_) {
        if (!here.count(place)) st.since_ms = 0;  // unseen (its respawn, its room away): settles again; tried is kept
    }
    for (const Sight& s : seen) {
        const auto place = Place(s.at);
        State& st = places_[place];
        if (!s.stay_down) continue;
        const auto bit = [](const std::optional<bool>& b) { return b ? (*b ? "1" : "0") : "?"; };
        if (!st.said && (s.held || s.boot == true)) {
            st.said = true;
            notes.push_back(std::string("switch look: stay-down step switch at ") + Where(s.at) + ": saved input " +
                            bit(s.boot) + ", OnState " + bit(s.on) + ", RespawnTrigger " +
                            (s.can_pulse ? "settable" : "not settable") + (s.held ? ", another player on it" : ""));
        }
        // Another player stood on it and stepped off: their press (the stander held our OnState meanwhile).
        // Not when our plate was already down before the hold began (our own press, or the room brought it in pressed):
        // its OnState from the last tick nobody else stood on it, read before the stander set it.
        if (s.held) {
            if (!st.holding) st.down_before = st.free_on == true;
            st.holding = true;
            st.was_held = true;
            st.off_ms = 0;
        } else {
            st.holding = false;
            st.free_on = s.on;
            if (st.was_held && st.off_ms == 0) st.off_ms = now_ms == 0 ? 1 : now_ms;
        }
        const bool stepped_off = st.was_held && !st.down_before && st.off_ms != 0 && now_ms - st.off_ms >= kSettleMs;
        // Or its saved input is on and our own AI has not pressed it. Our own Link on it: our own press.
        const bool saved = s.boot == true && s.on == false && !s.held;
        if (!saved) {
            st.since_ms = 0;
        } else if (st.since_ms == 0) {
            st.since_ms = now_ms == 0 ? 1 : now_ms;
        }
        const bool settled = saved && now_ms - st.since_ms >= kSettleMs;
        if (!st.tried && !s.ours && (stepped_off || settled)) {
            st.tried = true;
            if (s.can_pulse) {
                out.push_back(s.address);
                notes.push_back("switch look: our step switch at " + Where(s.at) +
                                (stepped_off ? " was pressed by another player" : " has its saved press on but is not down here") +
                                ": RespawnTrigger pulsed, it comes in pressed as at a room load");
            } else {
                notes.push_back("switch look: our step switch at " + Where(s.at) +
                                " has its saved press on but is not down here; no RespawnTrigger we may set: left up "
                                "until the room loads again");
            }
        }
    }
    return out;
}

void Presser::Want(std::vector<CoopSwitchLook::Want> wants, std::uint64_t main, const std::string& scene) {
    std::lock_guard lock(mutex_);
    if (scene != scene_) {
        scene_ = scene;
        looker_.Clear();
        pending_.clear();
    }
    wants_ = std::move(wants);
    main_ = main;
}

std::vector<std::string> Presser::TakeNotes() {
    std::lock_guard lock(mutex_);
    std::vector<std::string> out;
    out.swap(notes_);
    return out;
}

void Presser::Clear() {
    std::lock_guard lock(mutex_);
    wants_.clear();
    looker_.Clear();
    pending_.clear();
}

std::optional<CoopPuppet::Call> Presser::Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t now_ms) {
    if (after_call) return std::nullopt;
    std::lock_guard lock(mutex_);
    if (main_ == 0) return std::nullopt;
    // A pulse is one frame: its 0 goes back at the next step, on whichever actor now stands at that place.
    for (auto it = pending_.begin(); it != pending_.end();) {
        bool done = now_ms >= it->until_ms;
        for (const auto& w : wants_) {
            if (done || !Near(w.at, it->at)) continue;
            const auto plugs = CoopLogicSet::AllPlugs(guest, w.address);
            if (!plugs) continue;
            const auto read = ReadPlugs(*plugs);
            if (read.respawn && read.respawn->value == std::uint8_t{1}) {
                CoopLogicSet::StoreInput(guest, *read.respawn, 0);
            }
            done = true;
        }
        it = done ? pending_.erase(it) : it + 1;
    }
    if (now_ms < next_ms_) return std::nullopt;
    next_ms_ = now_ms + kStepMs;

    std::vector<Sight> seen;
    std::vector<std::vector<CoopLogicProbe::Plug>> all;
    std::vector<Plugs> read;
    for (const auto& w : wants_) {
        auto plugs = CoopLogicSet::AllPlugs(guest, w.address);
        if (!plugs) continue;
        const Plugs p = ReadPlugs(*plugs);
        if (!p.stay_down) continue;  // a held, Ruto or forced-off switch
        Sight s;
        s.address = w.address;
        s.at = w.at;
        s.stay_down = true;
        s.boot = p.boot;
        s.on = p.on;
        s.can_pulse = p.respawn && CoopLogicSet::CanSetInput(*p.respawn);
        s.held = w.held;
        s.ours = w.ours;
        seen.push_back(s);
        all.push_back(std::move(*plugs));
        read.push_back(p);
    }
    std::vector<std::string> notes;
    for (const std::uint64_t address : looker_.Tick(seen, now_ms, notes)) {
        const auto i = static_cast<std::size_t>(
            std::find_if(seen.begin(), seen.end(), [address](const Sight& s) { return s.address == address; }) -
            seen.begin());
        if (i >= seen.size()) continue;
        // The address must be this plug's own (review Round 8 of the eye switch): not a shared default.
        std::vector<std::uint64_t> others;
        for (std::size_t j = 0; j < read.size(); ++j) {
            if (j != i && read[j].respawn) others.push_back(read[j].respawn->value_word);
        }
        const char* why = CoopLogicSet::InputNotOwn(*read[i].respawn, all[i], others, main_);
        if (why != nullptr) {
            notes.push_back("switch look: RespawnTrigger at " + Where(seen[i].at) + " not set: " + why);
            continue;
        }
        if (CoopLogicSet::StoreInput(guest, *read[i].respawn, 1)) {
            pending_.push_back({seen[i].at, now_ms + kPulseMs});
        } else {
            notes.push_back("switch look: RespawnTrigger at " + Where(seen[i].at) + ": the store failed");
        }
    }
    notes_.insert(notes_.end(), notes.begin(), notes.end());
    return std::nullopt;
}

Presser& ThePresser() {
    static Presser presser;
    return presser;
}

}  // namespace CoopSwitchLook
