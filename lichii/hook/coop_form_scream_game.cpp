// SPDX-License-Identifier: GPL-3.0-or-later
//
// Our ReDead / Gibdo form's scream on the real enemies of our game (coop_form_scream_game.h).
#include "coop_form_scream_game.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <tuple>
#include <utility>

#include "common/logging.h"
#include "coop/protocol/messages.hpp"
#include "coop_boss_native.h"
#include "coop_enemy_forms_game.h"
#include "coop_form_copies.h"
#include "coop_form_copies_game.h"

namespace CoopFormScream {
namespace {

namespace bn = CoopBossNative;
namespace fc = CoopFormCopies;

constexpr std::uint64_t kActorName = 0x260;  // -> the actor's name (coop_objects.cpp kActorName)

enum class Pending : std::uint8_t { none, malloc, ask };

struct Target {
    Foe foe;
    std::int32_t verb = kInterruptParalyze;
    int busy = 0;
};

struct State {
    std::mutex mutex;
    std::vector<Foe> foes;
    std::uint64_t foes_at = 0;
    bool foes_seen = false;
    // the scream waiting for its sensor frame
    std::optional<std::uint64_t> due;
    std::array<float, 3> at{};
    std::optional<std::array<float, 9>> rows;
    std::string enemy;
    std::uint32_t screams = 0;
    std::deque<Target> queue;
    std::uint64_t block = 0;  // our request's guest memory (one malloc)
    Pending pending = Pending::none;
    std::uint32_t lines = 0;  // answer lines said (bounded)
};

State& S() {
    static State s;
    return s;
}

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

std::string Hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%#llx", static_cast<unsigned long long>(v));
    return b;
}

const char* VerbName(std::int32_t v) {
    return v == kInterruptParalyze ? "InterruptParalyze" : "InterruptSleepParalysis";
}

// (the lock is held) The front target's ask, or nothing (dropped) when its actor is no longer the one the walk saw.
std::optional<CoopPuppet::Call> Ask(State& s, CoopPuppet::Guest& guest, std::uint64_t main_base) {
    while (!s.queue.empty()) {
        const Target& t = s.queue.front();
        std::uint64_t name_at = 0, name_word = 0, table = 0, bsa = 0;
        const bool same = guest.Read(t.foe.actor + kActorName, &name_at, sizeof name_at) && name_at == t.foe.name_at &&
                          name_at != 0 && guest.Read(name_at, &name_word, sizeof name_word) &&
                          name_word == t.foe.name_word;
        if (!same || !guest.Read(t.foe.actor + bn::addr::kActorComponents, &table, sizeof table) || table == 0 ||
            !guest.Read(table + bn::addr::kComponentBsa, &bsa, sizeof bsa) || bsa == 0) {
            LOG_INFO(Core, "coop: form scream: enemy {} {}: not asked", Hex(t.foe.actor),
                     same ? "has no action component" : "is gone (its address holds another actor now)");
            s.queue.pop_front();
            continue;
        }
        if (CoopEnemyFormsGame::IsForm(bsa) || CoopFormCopiesGame::IsCopy(bsa)) {
            // A player's form (ours, or another player's copy here): never stunned by our scream.
            s.queue.pop_front();
            continue;
        }
        coop::protocol::BossAction action;
        action.slot = CoopEnemyFormsGame::kFormSlot;
        action.verb = t.verb;
        action.changed = true;
        const bn::Request r = bn::RequestFromAction(action, CoopEnemyFormsGame::kNoNode);
        if (!guest.Write(s.block, r.data(), r.size())) {
            return std::nullopt;
        }
        CoopPuppet::Call c;
        c.function = main_base + bn::addr::kRequestActionVerb;
        c.x[0] = bsa;
        c.x[1] = s.block;
        c.x[2] = 1;
        s.pending = Pending::ask;
        return c;
    }
    return std::nullopt;
}

}  // namespace

void NoteEnemies(std::vector<Foe> foes) {
    const std::uint64_t now_ms = SteadyMs();
    State& s = S();
    std::lock_guard lock(s.mutex);
    s.foes = std::move(foes);
    s.foes_at = now_ms;
    s.foes_seen = true;
}

void OurScream(std::string_view enemy, const std::array<float, 3>& at, const std::optional<std::array<float, 9>>& rows) {
    const std::uint64_t now_ms = SteadyMs();
    State& s = S();
    std::lock_guard lock(s.mutex);
    s.due = now_ms + kArmDelayMs;
    s.at = at;
    s.rows = rows;
    s.enemy = std::string(enemy);
}

std::vector<Foe> Reached(const std::array<float, 3>& at, const std::optional<std::array<float, 9>>& rows,
                         const std::vector<Foe>& foes) {
    std::vector<std::pair<float, Foe>> in;
    for (const Foe& f : foes) {
        if (f.actor == 0 || f.actor == CoopEnemyFormsGame::OurFormActor() || CoopFormCopiesGame::FoeCopyOf(f.actor) ||
            fc::ScreamReaches(at, rows, f.at) != fc::ScreamReach::in) {
            continue;
        }
        const float dx = f.at[0] - at[0], dz = f.at[2] - at[2];
        in.emplace_back(dx * dx + dz * dz, f);
    }
    std::stable_sort(in.begin(), in.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Foe> out;
    for (const auto& p : in) {
        if (out.size() == kMaxTargets) {
            break;
        }
        out.push_back(p.second);
    }
    return out;
}

std::optional<CoopPuppet::Call> Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                     std::uint64_t /*now_ms*/, std::uint64_t main_base) {
    State& s = S();
    std::lock_guard lock(s.mutex);
    const std::uint64_t now_ms = SteadyMs();
    if (!after_call) {
        s.pending = Pending::none;
        if (s.due && now_ms >= *s.due) {
            s.due.reset();
            ++s.screams;
            const bool fresh = s.foes_seen && now_ms >= s.foes_at && now_ms - s.foes_at <= kFreshMs;
            const auto reached = fresh ? Reached(s.at, s.rows, s.foes) : std::vector<Foe>{};
            if (s.screams <= 12 || s.screams % 20 == 0) {
                LOG_INFO(Core, "coop: form scream {}: our {}'s scream reaches {} real enemies (of {} living{}): {}",
                         s.screams, s.enemy, reached.size(), fresh ? s.foes.size() : 0,
                         fresh ? "" : ", the walk's list is not fresh",
                         reached.empty() ? "none asked" : "their own paralysis asked");
            }
            s.queue.clear();
            const std::uint64_t ours = CoopEnemyFormsGame::OurFormActor();
            for (const Foe& f : reached) {
                // (our own form stands at the scream's centre; the others' forms are their players, not enemies)
                if (f.actor != ours && !CoopFormCopiesGame::FoeCopyOf(f.actor)) {
                    s.queue.push_back(Target{f});
                }
            }
        }
        if (s.queue.empty() || main_base == 0) {
            return std::nullopt;
        }
        if (s.block == 0) {
            CoopPuppet::Call c;
            c.function = main_base + bn::addr::kMalloc;
            c.x[0] = std::tuple_size_v<bn::Request>;
            s.pending = Pending::malloc;
            return c;
        }
        return Ask(s, guest, main_base);
    }
    const Pending was = std::exchange(s.pending, Pending::none);
    if (was == Pending::malloc) {
        s.block = result;
        return s.block != 0 ? Ask(s, guest, main_base) : std::nullopt;
    }
    if (was != Pending::ask || s.queue.empty()) {
        return std::nullopt;
    }
    Target& t = s.queue.front();
    const bool say = s.lines < 40;
    if (result == bn::addr::kActionTaken) {
        if (say) {
            ++s.lines;
            LOG_INFO(Core, "coop: form scream: enemy {} took {} (its own stun)", Hex(t.foe.actor), VerbName(t.verb));
        }
        s.queue.pop_front();
    } else if (result == bn::addr::kActionSlotBusy) {
        if (++t.busy >= kMaxBusy) {
            if (say) {
                ++s.lines;
                LOG_INFO(Core, "coop: form scream: enemy {}: its slot stayed busy {} frames: not stunned",
                         Hex(t.foe.actor), kMaxBusy);
            }
            s.queue.pop_front();
        } else {
            return std::nullopt;  // (asked again next frame)
        }
    } else if (t.verb == kInterruptParalyze) {
        if (say) {
            ++s.lines;
            LOG_INFO(Core, "coop: form scream: enemy {} refused InterruptParalyze ({}): InterruptSleepParalysis asked",
                     Hex(t.foe.actor), result);
        }
        t.verb = kInterruptSleepParalysis;
    } else {
        if (say) {
            ++s.lines;
            LOG_INFO(Core, "coop: form scream: enemy {} refused both paralyses ({}): not stunned", Hex(t.foe.actor),
                     result);
        }
        s.queue.pop_front();
    }
    return Ask(s, guest, main_base);
}

}  // namespace CoopFormScream
