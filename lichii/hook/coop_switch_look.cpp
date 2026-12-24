// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_switch_look.h"

#include <array>
#include <cstring>

#include "coop/protocol/codec.hpp"
#include "coop_fairy.h"
#include "coop_logic_set.h"
#include "coop_pivot.h"

namespace CoopSwitchLook {

namespace {
constexpr std::size_t kMaxNotes = 64;       // waiting for the walk at most
constexpr std::size_t kPlaySize = 0x30;     // the play request (as coop_rogue_chest_lid.cpp), its text after it
constexpr std::size_t kTextSize = 0x10;

struct Name {
    std::string_view actor;
    Kind kind;
};
constexpr Name kNames[] = {
    {"Obj_StepSwitch_A_01", Kind::latch_plate},
    {"Obj_StepSwitch_A_04", Kind::latch_plate},
    {"Obj_StepSwitch_A_05", Kind::latch_plate},
    {"Obj_DiveSwitch_A_01", Kind::latch_plate},
    {"Obj_StepSwitch_A_02", Kind::timed_plate},
    {"Obj_InsideJabu_Jabu_StepSwitch_A_03", Kind::weight_plate},
    {"Obj_EyeSwitch_A_02", Kind::eye},
    {"Obj_EyeSwitch_A_03", Kind::eye},
    {"Obj_EyeSwitch_GlassTruth_A_02", Kind::eye},
    {"Obj_EyeSwitch_A_05", Kind::timed_eye},
    {"Obj_HammerSwitch_A_01", Kind::hammer},
    {"Obj_SwitchHit_A_02", Kind::crystal},
    {"Obj_SwitchHit_A_03", Kind::crystal},
    {"Obj_SwitchHit_A_05", Kind::crystal},
    {"Obj_InsideJabu_Jabu_SwitchHit_A_01", Kind::crystal},
    {"Obj_InsideJabu_Jabu_SwitchHit_A_02", Kind::crystal},
    {"Obj_InsideJabu_Jabu_SwitchHit_A_03", Kind::crystal},
};

std::optional<std::uint8_t> OnState(CoopPuppet::Guest& guest, std::uint64_t actor) {
    const auto plug = CoopLogicSet::BoolPlug(guest, actor, coop::protocol::flag_hash("OnState"));
    return plug ? plug->value : std::nullopt;
}
}  // namespace

Kind KindOf(std::string_view actor) {
    for (const Name& n : kNames) {
        if (n.actor == actor) return n.kind;
    }
    return Kind::none;
}

bool Latches(Kind kind) { return kind == Kind::latch_plate || kind == Kind::hammer || kind == Kind::crystal; }

bool ForEvent(Kind kind) { return Latches(kind) || kind == Kind::eye; }

bool Events::Rose(std::uint64_t address, std::string_view event, bool played, bool others_here) {
    const auto [it, first] = states_.try_emplace({address, event});
    State& s = it->second;
    if (!first && played && !s.played && others_here) s.rose = true;
    if (!played) s.rose = false;
    s.played = played;
    s.walk = walk_;
    return s.rose;
}

void Events::End() {
    std::erase_if(states_, [this](const auto& kv) { return kv.second.walk != walk_; });
}

void Looker::Release(State& s, std::uint64_t now_ms) {
    s.held = false;
    s.let_go = true;
    s.step = 0;
    s.since_ms = now_ms;
}

void Looker::Want(const std::vector<Look>& on, const std::vector<Look>& here, std::uint64_t main,
                  std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    plates_.clear();
    for (const Look& l : here) {  // (each of these kinds is one actor name)
        const Kind kind = KindOf(l.name);
        if (kind == Kind::timed_plate || kind == Kind::weight_plate) plates_.emplace_back(kind, l.address);
    }
    main_ = main;
    wanted_ms_ = now_ms;
    for (auto& kv : states_) {
        bool still = false;
        for (const Look& l : on) still = still || (l.address == kv.first && l.name == kv.second.name);
        if (kv.second.held && !still) Release(kv.second, now_ms);
    }
    for (const Look& l : on) {
        const Kind kind = KindOf(l.name);
        if (l.address == 0 || kind == Kind::none) continue;
        State& s = states_[l.address];
        if (s.held && s.name == l.name) {
            s.ours = s.ours || l.ours;
            continue;
        }
        s = State{};
        s.ours = l.ours;
        s.name = l.name;
        s.kind = kind;
        s.held = true;
        s.since_ms = now_ms;
    }
}

std::vector<std::string> Looker::TakeNotes() {
    std::lock_guard lock(mutex_);
    return std::exchange(notes_, {});
}

void Looker::Note(const State& s, const std::string& what) {
    if (notes_.size() < kMaxNotes) notes_.push_back("switch look: " + std::string(s.name) + ": " + what);
}

// One value of the switch's AI set by its board's own setter (as ExecuteBlackboardSetBool / SetS32 call it). Moves on
// to the next step when it has that value already, or is not found for kFindMs.
std::optional<CoopPuppet::Call> Looker::SetBoard(CoopPuppet::Guest& guest, std::uint64_t actor, State& s,
                                                 std::string_view key, bool is_s32, std::uint32_t value,
                                                 std::uint64_t now_ms) {
    const CoopPivot::ReadFn read = [&guest](std::uint64_t a, void* out, std::size_t n) { return guest.Read(a, out, n); };
    const auto found = CoopPivot::FindAiKey(read, actor, key, is_s32);
    std::uint64_t vtable = 0, setter = 0;
    if (!found || !guest.Read(found->board, &vtable, 8) || vtable == 0 ||
        !guest.Read(vtable + (is_s32 ? CoopPivot::ai::kVtS32Set : CoopPivot::ai::kVtBoolSet), &setter, 8) ||
        setter == 0) {
        if (now_ms > s.since_ms + kFindMs) {
            Note(s, "its AI has no " + std::string(key) + " (" +
                        CoopPivot::GraphFiles(CoopPivot::AiGraphsOf(read, actor)) + "): left as it is");
            s.step = SIZE_MAX;
        }
        return std::nullopt;
    }
    ++s.step;
    if (CoopPivot::BoardValue(read, found->board, found->index, is_s32) == static_cast<std::int32_t>(value)) {
        return std::nullopt;
    }
    s.told = true;
    CoopPuppet::Call c;
    c.function = setter;
    c.x[0] = found->board;
    c.x[1] = static_cast<std::uint32_t>(found->index);
    c.x[2] = value;
    return c;
}

// The input BootUp, a plain store: only when no room graph drives it and its address is this plug's own.
void Looker::SetBootUp(CoopPuppet::Guest& guest, std::uint64_t actor, State& s, std::uint8_t value,
                       std::uint64_t now_ms) {
    const std::uint32_t key = coop::protocol::flag_hash("BootUp");
    const auto plug = CoopLogicSet::InputPlug(guest, actor, key);
    const auto all = CoopLogicSet::AllPlugs(guest, actor);
    std::vector<std::uint64_t> others;
    for (const auto& [kind, other] : plates_) {
        if (kind != s.kind || other == actor || !CoopFairy::ActorPresent(guest, other)) continue;
        if (const auto o = CoopLogicSet::InputPlug(guest, other, key)) others.push_back(o->value_word);
    }
    const char* why = !plug || !all ? "not a live plug" : CoopLogicSet::InputNotOwn(*plug, *all, others, main_);
    if (why != nullptr) {
        if (now_ms > s.since_ms + kFindMs) {
            Note(s, std::string("its input BootUp is not set (") + why + "): left as it is");
            s.step = SIZE_MAX;
        }
        return;
    }
    if (plug->value.value_or(0) != value && CoopLogicSet::StoreInput(guest, *plug, value)) s.told = true;
    ++s.step;
}

std::optional<CoopPuppet::Call> Looker::Play(CoopPuppet::Guest& guest, std::uint64_t actor, std::string_view command) {
    std::array<char, kTextSize> text{};
    if (command.size() >= text.size()) return std::nullopt;
    std::memcpy(text.data(), command.data(), command.size());
    const std::uint64_t name = block_ + kPlaySize;
    std::array<std::uint8_t, kPlaySize> request{};
    const float rate = 1.0f, unset = -1.0f;
    std::memcpy(request.data(), &actor, 8);
    std::memcpy(request.data() + 0x08, &name, 8);
    std::memcpy(request.data() + CoopPuppet::addr::kPlayRate, &rate, 4);
    std::memcpy(request.data() + 0x18, &unset, 4);
    std::memcpy(request.data() + 0x1c, &unset, 4);
    if (!guest.Write(name, text.data(), text.size()) || !guest.Write(block_, request.data(), request.size())) {
        return std::nullopt;
    }
    CoopPuppet::Call c;
    c.function = main_ + CoopPuppet::addr::kPlayAs;
    c.x[0] = block_;
    return c;
}

Looker::Result Looker::Look1(CoopPuppet::Guest& guest, std::uint64_t actor, State& s, std::uint64_t now_ms) {
    if (!CoopFairy::ActorPresent(guest, actor) || !CoopFairy::ActorNamed(guest, actor, s.name)) return {{}, true};
    if (s.let_go) {
        switch (s.kind) {
        case Kind::weight_plate:
        case Kind::timed_plate:
            if (s.step == 0) {
                if (!s.told) return {{}, true};
                SetBootUp(guest, actor, s, 0, now_ms);
                return {};
            }
            // Our own player's press keeps its own time: the AI ends it, as in solo.
            if (s.kind != Kind::timed_plate || s.ours) return {{}, true};
            if (s.step == 1) return {SetBoard(guest, actor, s, "ForceOff", false, 1, now_ms), false};
            if (s.step == 2) {  // its Off branch has cleared it by now; a 1 left would end the next press
                if (now_ms < s.since_ms + kSettleMs) return {};
                return {SetBoard(guest, actor, s, "ForceOff", false, 0, now_ms), false};
            }
            return {{}, true};
        case Kind::timed_eye:
            if (!s.told) return {{}, true};
            if (now_ms < s.since_ms + kSettleMs) return {};
            // On by itself now: our player's own shot, its AI opens it when its time is over.
            if (OnState(guest, actor) == std::uint8_t{1}) return {{}, true};
            return {Play(guest, actor, "OffWait"), true};
        default:
            return {{}, true};  // it stays on, as after a local press
        }
    }
    Result out;
    switch (s.kind) {
    case Kind::latch_plate:
        if (s.step == 0) out.call = SetBoard(guest, actor, s, "IsOn", false, 1, now_ms);
        break;
    case Kind::crystal:
        if (s.step == 0) out.call = SetBoard(guest, actor, s, "Active", false, 1, now_ms);
        break;
    case Kind::eye:
        if (s.step == 0) {
            out.call = SetBoard(guest, actor, s, "isActive", false, 1, now_ms);
        } else if (s.step == 1) {
            out.call = SetBoard(guest, actor, s, "isInitActive", false, 1, now_ms);
        }
        break;
    case Kind::hammer:
        if (s.step == 0) {
            const CoopPivot::ReadFn read = [&guest](std::uint64_t a, void* p, std::size_t n) {
                return guest.Read(a, p, n);
            };
            const auto state = CoopPivot::FindAiKey(read, actor, "CurrentState", true);
            if (state && CoopPivot::BoardValue(read, state->board, state->index, true).value_or(0) != 0) {
                s.step = SIZE_MAX;  // pressed here already
                break;
            }
            out.call = SetBoard(guest, actor, s, "IsFirstOn", false, 0, now_ms);
        } else if (s.step == 1) {
            out.call = SetBoard(guest, actor, s, "CurrentState", true, 1, now_ms);
        }
        break;
    case Kind::timed_plate:
    case Kind::weight_plate:
        if (s.step == 0) {
            SetBootUp(guest, actor, s, 1, now_ms);
        } else if (s.step == 1 && s.kind == Kind::timed_plate) {
            out.call = SetBoard(guest, actor, s, "ForceOff", false, 0, now_ms);  // pressed again in a let-go
        }
        break;
    case Kind::timed_eye:
        if (s.step == 0 && block_ != 0) {
            out.call = Play(guest, actor, "OnWait");
            if (out.call) {
                s.told = true;
                ++s.step;
            }
        }
        break;
    case Kind::none:
        out.forget = true;
        break;
    }
    if (s.told && !s.noted) {
        s.noted = true;
        Note(s, "pressed for another player: ours is told too");
    }
    return out;
}

std::optional<CoopPuppet::Call> Looker::Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                             std::uint64_t now_ms) {
    std::lock_guard lock(mutex_);
    if (after_call && std::exchange(asked_malloc_, false)) {
        block_ = result;
        if (result == 0) {
            failed_ = true;
            notes_.emplace_back("switch look: the game's malloc gave nothing; the others' timed eyes stay open");
        }
    }
    if (!after_call) {
        frame_.clear();
        bool eye = false;
        for (auto& kv : states_) {
            if (kv.second.held && now_ms > wanted_ms_ + kWantMs) Release(kv.second, now_ms);
            eye = eye || kv.second.kind == Kind::timed_eye;
            frame_.push_back(kv.first);
        }
        if (main_ == 0) return std::nullopt;
        if (eye && block_ == 0 && !failed_) {  // the malloc is asked at the start of a frame only
            asked_malloc_ = true;
            CoopPuppet::Call c;
            c.function = main_ + CoopPuppet::addr::kMalloc;
            c.x[0] = kPlaySize + kTextSize;
            return c;
        }
    }
    while (!frame_.empty()) {
        const std::uint64_t actor = frame_.front();
        frame_.pop_front();
        const auto it = states_.find(actor);
        if (it == states_.end()) continue;
        const Result r = Look1(guest, actor, it->second, now_ms);
        if (r.forget) states_.erase(it);  // (gone while held: wanted again by the next walk that sees it)
        if (r.call) return r.call;
    }
    return std::nullopt;
}

Looker& TheLooker() {
    static Looker looker;
    return looker;
}

Events& TheEvents() {
    static Events events;
    return events;
}

}  // namespace CoopSwitchLook
