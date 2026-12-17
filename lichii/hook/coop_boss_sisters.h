// SPDX-License-Identifier: GPL-3.0-or-later
// build-twinrova-sisters-idle-0144 P2 (rca-twinrova-sisters-idle-0144): Twinrova's sisters whose battle manager went
// silent. The manager counts down to its next attack order only while neither sister has her lock flag set (nor an attack
// on). A flag left on, as after an owner change in the middle of her move, stops the orders for good: both only fly, no
// beam comes to reflect, and the fight cannot be won. Table::Publish's P1 clears it at the hand-over. This is the net for
// every other way there: our game decides for both, both fight, and no order came for 25 s: the flags are cleared and
// both choose again, three times at most until the next order. Solo lists no boss: nothing runs.
#pragma once

#include <optional>
#include <string>

#include "coop_boss_native.h"
#include "coop_boss_orders.h"
#include "coop_brain_state.h"

namespace CoopBossSisters {

// Once a frame. `blocked`: an event runs, our Link is down, a Mirror Shield cycle is on, our menu is open, no session.
// Returns the log line when it acted.
inline std::optional<std::string> Step(CoopBossOrders::Table& orders, CoopBossNative::Table& bosses,
                                       CoopBrainState::Table& board, bool blocked) {
    const auto ours = orders.OurSisters();
    const bool fight = ours && bosses.FightRuns(ours->kotake) && bosses.FightRuns(ours->koume);
    const auto silent = orders.ManagerSilent(blocked || !fight);
    if (!silent) {
        return std::nullopt;
    }
    const auto lock = [&board](std::uint64_t actor) {
        const std::optional<bool> on = board.LockRead(actor);
        return std::string(!on ? "?" : *on ? "1" : "0");
    };
    std::string line = "boss: the sisters' manager gave no order for " +
                       std::to_string(CoopBossOrders::Table::kSilentFrames / 60) + " s: lock Kotake=" +
                       lock(silent->kotake) + " Koume=" + lock(silent->koume) + ", both choose again (" +
                       std::to_string(silent->tries) + " of " +
                       std::to_string(CoopBossOrders::Table::kMaxSilentTries) + ")";
    for (const std::uint64_t actor : {silent->kotake, silent->koume}) {
        board.ClearLock(actor);
        bosses.ChooseAgain(actor);  // (a sister another player owns: her flag here only, her AI is theirs)
    }
    return line;
}

}  // namespace CoopBossSisters
