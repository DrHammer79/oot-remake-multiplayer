// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a rally boss's fight has the multiplayer changes: the table (header). Pure.
#include "coop_boss_fights.h"

#include <algorithm>

namespace CoopBossFights {

std::vector<std::string> Fights::Walk(std::span<const Body> here) {
    std::lock_guard lock(mutex_);
    std::vector<std::string> over;
    std::erase_if(fights_, [here, &over](const auto& fight) {
        const bool gone = std::none_of(here.begin(), here.end(), [&fight](const Body& b) {
            return b.boss == fight.first && b.actor == fight.second.actor;
        });
        if (gone && fight.second.begun) {
            over.push_back(fight.first);
        }
        return gone;
    });
    for (const Body& b : here) {
        Fight& fight = fights_.try_emplace(std::string(b.boss), Fight{b.actor}).first->second;
        fight.begun = fight.begun || b.begun;
    }
    return over;
}

bool Fights::Begun(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = fights_.find(boss);
    return it != fights_.end() && it->second.begun;
}

void Fights::Told(std::string_view boss, bool on) {
    std::lock_guard lock(mutex_);
    if (const auto it = fights_.find(boss); it != fights_.end() && it->second.begun) {
        it->second.on = on;
    }
}

bool Fights::On(std::string_view boss) const {
    std::lock_guard lock(mutex_);
    const auto it = fights_.find(boss);
    return it != fights_.end() && it->second.on;
}

std::vector<std::string> Fights::Forget() {
    std::lock_guard lock(mutex_);
    std::vector<std::string> over;
    for (const auto& [boss, fight] : fights_) {
        if (fight.begun) {
            over.push_back(boss);
        }
    }
    fights_.clear();
    return over;
}

Fights& TheFights() {
    static Fights fights;
    return fights;
}

}  // namespace CoopBossFights
