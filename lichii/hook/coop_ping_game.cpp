// SPDX-License-Identifier: GPL-3.0-or-later
//
// The "Look there" ping in the game (coop_ping_game.h). The target is the game's own Z lock-on (Navi's target, as our
// forms read it); the call is Navi's own "Hey!" (the /here emote's sound); the balloon is the module's name-tag one.

#include "coop_ping_game.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string_view>

#include "common/logging.h"
#include "coop/host/flags.hpp"
#include "coop_emote.h"
#include "coop_emote_body.h"
#include "coop_enemy_forms.h"
#include "coop_fairy.h"
#include "coop_form_anchor.h"
#include "coop_mod_data.h"
#include "coop_navi_state.h"
#include "coop_objects.h"
#include "coop_ping.h"
#include "coop_puppet.h"
#include "core/core.h"
#include "core/memory.h"

namespace CoopPing {
namespace {

constexpr std::uint64_t kPadZl = 1ull << 8;  // (coop_pause_tab.h kPadZL)
constexpr std::string_view kEnemyPrefix = "Enemy_";

class MemoryGuest final : public CoopPuppet::Guest {
public:
    explicit MemoryGuest(Core::Memory::Memory& memory) : memory_(memory) {}
    bool Read(std::uint64_t address, void* out, std::size_t size) override {
        if (address < 0x1000 || !memory_.IsValidVirtualAddressRange(address, size)) {
            return false;
        }
        memory_.ReadBlockUnsafe(address, out, size);
        return true;
    }
    bool Write(std::uint64_t, const void*, std::size_t) override { return false; }

private:
    Core::Memory::Memory& memory_;
};

struct Glue {
    std::mutex pad_mutex;
    PadRule rule;
    std::atomic<bool> allowed{false};
    std::atomic<bool> asked{false};
    // The present thread only.
    Limiter limiter;
    Board board;
    CoopFairy::IdActor target;
    std::uint8_t seq = 0;
    std::uint64_t clear_at = 0;     // our value is cleared then (0: none out)
    std::uint64_t own_actor = 0;    // our target (a shared one or not)
    // Present thread -> calc thread.
    std::mutex out_mutex;
    std::vector<Balloon> out;
};

Glue& TheGlue() {
    static Glue glue;
    return glue;
}

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

bool IsEnemy(CoopPuppet::Guest& guest, std::uint64_t actor) {
    std::uint64_t text = 0;
    char buf[6]{};
    return guest.Read(actor + CoopFairy::addr::kActorName, &text, sizeof text) && guest.Read(text, buf, sizeof buf) &&
           std::string_view(buf, sizeof buf) == kEnemyPrefix;
}

// What we ping: the actor we are Z-locked on, else our own spot.
Ping Point(Glue& g, CoopPuppet::Guest& guest, std::uint64_t main_base, const std::array<float, 3>& link) {
    Ping p;
    p.at = link;
    g.own_actor = 0;
    const auto read = [&guest](std::uint64_t a, void* o, std::size_t n) { return guest.Read(a, o, n); };
    const auto lock = CoopFormAnchor::LiveLock(CoopFairy::OwnLockingOn(),
                                               CoopNaviState::NaviTarget(read, main_base, {}).navi_id);
    if (!lock) {
        return p;
    }
    const std::uint64_t actor = g.target.Find(guest, main_base, *lock, 0, 1).actor;
    std::array<float, 3> at{};
    if (actor == 0 || !guest.Read(actor + CoopPuppet::addr::kActorPosition, at.data(), sizeof at)) {
        return p;
    }
    p.at = at;
    p.on_actor = true;
    p.danger = IsEnemy(guest, actor);
    p.object = CoopObjects::IdOfActor(actor);
    g.own_actor = actor;
    return p;
}

}  // namespace

std::uint64_t OnPad(std::uint64_t buttons, bool blocked) {
    Glue& g = TheGlue();
    const auto opener = CoopEnemyForms::OpenerNow();
    std::lock_guard lock(g.pad_mutex);
    const auto out = g.rule.Step(buttons, kPadZl, CoopEnemyForms::OtherStickBit(opener),
                                 CoopEnemyForms::OpenerBit(opener), g.allowed.load() && !blocked);
    if (out.ping) {
        g.asked.store(true);
    }
    return out.buttons;
}

void Frame(Core::System& system, std::uint64_t main_base, const std::optional<std::string>& scene,
           const std::optional<std::array<float, 3>>& link_position, bool event) {
    Glue& g = TheGlue();
    const std::uint64_t now = SteadyMs();
    const auto players = CoopModData::Players();
    const bool in_play = players.size() >= 2 && main_base != 0 && scene && !scene->empty() && link_position;
    g.allowed.store(in_play && !event);
    const bool asked = g.asked.exchange(false);
    if (g.clear_at != 0 && (now >= g.clear_at || !in_play)) {
        CoopModData::Set(kModId, kKey, {});
        g.clear_at = 0;
    }
    std::vector<Balloon> out;
    if (in_play) {
        const std::uint8_t self = CoopModData::MyNumber();
        const std::uint32_t here = coop::host::flag_hash(*scene);
        MemoryGuest guest(system.ApplicationMemory());
        if (asked && !event && g.limiter.Allow(now)) {
            Ping p = Point(g, guest, main_base, *link_position);
            p.seq = ++g.seq;
            p.scene = here;
            const auto bytes = Encode(p);
            if (CoopModData::Set(kModId, kKey, bytes) == CoopModData::SetResult::done) {
                g.clear_at = now + kShowMs;
                g.board.Own(self, p, now);
                if (const auto* def = CoopEmote::ByName("here")) {
                    CoopEmote::TheBody().Say(0, *def, now);
                }
                LOG_INFO(Core, "coop: ping: sent ({}{}{})", p.on_actor ? "a target" : "our spot",
                         p.danger ? ", an enemy" : "", p.object ? ", shared object" : "");
            }
        }
        std::vector<std::uint8_t> present;
        for (const auto& [number, name] : players) {
            present.push_back(number);
            if (number == self) {
                continue;
            }
            const auto value = CoopModData::Get(number, kModId, kKey);
            if (g.board.Note(number, value ? std::span<const std::uint8_t>(*value) : std::span<const std::uint8_t>{},
                             now)) {
                if (const auto* def = CoopEmote::ByName("here")) {
                    CoopEmote::TheBody().Say(number, *def, now);  // where their Navi is shown
                }
                LOG_INFO(Core, "coop: ping: heard player {}", number);
            }
        }
        for (const auto& s : g.board.Live(now, here, present)) {
            Balloon b;
            b.player = s.player;
            b.seq = s.ping.seq;
            for (const auto& [number, name] : players) {
                if (number == s.player) b.text = Text(name, s.ping.danger);
            }
            b.height = s.ping.on_actor ? kActorHeight : kSpotHeight;
            b.at = s.ping.at;
            b.at[1] += b.height;
            if (s.ping.on_actor) {
                if (s.player == self) {
                    b.actor = g.own_actor;
                } else if (s.ping.object) {
                    b.actor = CoopObjects::ActorOfId(*s.ping.object);
                }
            }
            out.push_back(std::move(b));
        }
    } else {
        g.board.Clear();
    }
    std::lock_guard lock(g.out_mutex);
    g.out = std::move(out);
}

std::vector<Balloon> Balloons() {
    Glue& g = TheGlue();
    std::lock_guard lock(g.out_mutex);
    return g.out;
}

}  // namespace CoopPing
