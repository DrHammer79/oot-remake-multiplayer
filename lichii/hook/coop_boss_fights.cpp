// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a rally boss's fight has the multiplayer changes: the table (header). Pure.
#include "coop_boss_fights.h"

#include <algorithm>

namespace CoopBossFights {

std::vector<std::string> Fights::Walk(std::span<const Body> here) {
    std::lock_guard lock(mutex_);
    std::vector<std::pair<std::string, std::uint64_t>> gone_begun;
    std::erase_if(fights_, [here, &gone_begun](const auto& fight) {
        const bool gone = std::none_of(here.begin(), here.end(), [&fight](const Body& b) {
            return b.boss == fight.first && b.actor == fight.second.actor;
        });
        if (gone && fight.second.begun) {
            gone_begun.emplace_back(fight.first, fight.second.group);
        }
        return gone;
    });
    for (const Body& b : here) {
        Fight& fight = fights_.try_emplace(std::string(b.boss), Fight{b.actor}).first->second;
        fight.begun = fight.begun || b.begun;
        fight.group = b.group;
    }
    std::vector<std::string> over;
    for (auto& [boss, group] : gone_begun) {
        const bool goes_on = group != 0 && std::any_of(fights_.begin(), fights_.end(), [group = group](const auto& f) {
            return f.second.begun && f.second.group == group;
        });
        if (!goes_on) {
            over.push_back(std::move(boss));
        }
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
