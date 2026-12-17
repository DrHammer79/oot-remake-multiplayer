// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_burn_look_game.h"

#include <atomic>
#include <chrono>

#include "common/logging.h"
#include "coop_burn_look.h"
#include "coop_caller_orders.h"
#include "coop_cond_proofs.h"
#include "coop_fairy.h"
#include "coop_puppet.h"
#include "coop_status.h"
#include "coop_svc.h"

namespace CoopBurnLookGame {

namespace {

namespace bl = CoopBurnLook;

std::atomic<std::uint64_t> g_main{0};
std::atomic<std::uint64_t> g_full_lines{0};

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

void Say(const std::string& line) {
    LOG_INFO(Core, "coop: {}", line);
}

void Use(std::uint64_t main) {
    if (main != 0) g_main.store(main, std::memory_order_release);
    static const bool registered = [] {
        CoopSvc::AddCaller(CoopCallerOrders::kBurnLook, [](CoopPuppet::Guest& guest, bool after_call,
                                                           std::uint64_t result, std::uint64_t /*now_ms*/) {
            bl::Facts facts;
            facts.present = [&guest](std::uint64_t a) { return CoopFairy::ActorPresent(guest, a); };
            facts.burning = [&guest](std::uint64_t a) -> std::optional<bool> {
                const auto c = CoopStatus::Read(guest, a);
                if (!c) return std::nullopt;
                return (c->active >> CoopCondProofs::kBurning & 1u) != 0;
            };
            return bl::TheLook().Next(guest, after_call, result, SteadyMs(), g_main.load(std::memory_order_acquire),
                                      facts, Say);
        });
        return true;
    }();
    (void)registered;
}

void Listed(bl::Look::Listed l, const std::string& name, bl::Side side) {
    if (l == bl::Look::Listed::full) {
        const std::uint64_t n = g_full_lines.fetch_add(1, std::memory_order_acq_rel) + 1;
        if (n <= 20 || n % 20 == 0) {
            Say("burn look: " + name + " side=" + std::string(bl::SideName(side)) + ": " +
                std::to_string(bl::Look::kMaxBodies) + " bodies burn already: no flame (" + std::to_string(n) +
                " so far)");
        }
    }
}

}  // namespace

void Owner(std::uint64_t actor, std::string name, std::uint64_t main) {
    if (actor == 0) return;
    Use(main);
    const std::string said = name;
    Listed(bl::TheLook().List(actor, bl::Side::owner, std::move(name), SteadyMs()), said, bl::Side::owner);
}

}  // namespace CoopBurnLookGame
