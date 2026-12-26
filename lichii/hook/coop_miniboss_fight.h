// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mini-boss fights against a group: which enemies here wait less between their attacks, and by how much (the numbers are
// coop_miniboss_scale.h's; docs/boss-multiplayer.md "Mini-bosses against a group").
//
// The game rolls each wait itself, and we scale what it rolled, so an enemy with waits of its own keeps them in
// proportion. Two of its functions (hookshot/src/hos_coop_recovery.h) are the places:
// - the attack permission (main+0xb32960): its request carries AttackIntervalRatio, which the rolled wait is multiplied by;
// - the counter set (main+0xc28000): an enemy's named counters (a jump attack's wait, a pair's turns).
// A fight starts when the enemy first asks to attack: that is when its players are counted, and they stay for the fight.
//
// Threads: ONE writer (the objects walk: Fights::Frame). The wraps run on any game thread and only load, but for the one
// "asked" flag. With no such enemy here (solo, not in a session): one atomic load.
//
// No game code: tested in tests/lichii/miniboss_scale_test.cpp.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

#include "coop_enemy_base.h"
#include "coop_miniboss_scale.h"

namespace CoopMinibossFight {

// Its kind: a seed's custom enemy runs its base's AI, and some enemies have one AI under several names.
inline std::string_view Kind(std::string_view name) {
    name = CoopEnemyBase::Of(name);
    for (const std::string_view kind : {"Enemy_MiddleBoss_GerudoThief", "Enemy_Stalfos"}) {
        if (name == kind || (name.starts_with(kind) &&
                             (name.ends_with("_02") || name.ends_with("_03") || name.ends_with("_04") ||
                              name.ends_with("_AlwaysRespawn") || name.ends_with("_ForChild") || name.ends_with("_Weak")))) {
            return kind;
        }
    }
    return name;
}

// Measured: with two players, two Lizalfos already attack both at once, nearly without a break. Shorter waits would leave
// no time to hit back, so only one fighting on its own waits less. (Dinolfos: the same AI, not measured.)
// Gerudo thieves: up to three of them hold an attack slot at once, and two attack about every 30 frames (a small sample).
inline bool AttackAtOnce(std::string_view name) {
    name = Kind(name);
    return name == "Enemy_MiddleBoss_Lizalfos" || name == "Enemy_Lizalfos" || name == "Enemy_Dinolfos" ||
           name == "Enemy_MiddleBoss_GerudoThief";
}

// The enemies whose waits are the game's own numbers, not a part of an animation.
inline bool Scaled(std::string_view name) {
    name = Kind(name);
    return name == "Enemy_MiddleBoss_Lizalfos" || name == "Enemy_Lizalfos" || name == "Enemy_Dinolfos" ||
           name == "Enemy_Stalfos" || name == "Enemy_Wolfos_White" || name == "Enemy_MiddleBoss_GerudoThief" ||
           name == "Enemy_DeadHand";
}

// Iron Knuckles and Nabooru: only their walk gets faster (coop_miniboss_scale.h KnuckleSpeedPercent). Their waits, swings
// and openings stay the game's.
inline bool Knuckle(std::string_view name) {
    name = CoopEnemyBase::Of(name);
    return name == "Enemy_IronKnuckle_White" || name == "Enemy_IronKnuckle_Black" || name == "Enemy_IronKnuckle_Silver" ||
           name == "Enemy_MiddleBoss_IronKnuckle_Nabooru";
}

// Their counters that are a wait before the next attack or the partner's turn. Not here: WaitAfterRepelledFrame, the
// time to hit back after a parry.
inline bool ScaledCounter(std::string_view key) {
    return key == "JumpAttackInterval" || key == "Lizalfos_AllowCoopMeleeTime" || key == "Lizalfos_CoopAllyStandbyTime" ||
           key == "Dinolfos_CoopAttackCooldown" || key == "Dinolfos_CoopAllyStandbyTime" ||
           key == "Stalfos_CoopAttackCooldown" || key == "Stalfos_CoopAllyStandbyTime" ||
           key == "Stalfos_AfterCoopStrafeTime" || key == "DeadHand_NotAppearTimer";
}

inline constexpr std::size_t kLongestKey = 48;

// In the actor's component table ([actor + 0x270]).
inline constexpr std::uint64_t kBalanceClient = 0x248;
inline constexpr std::uint64_t kCounters = 0x280;

// A wait the game rolled, in its frames (a float).
inline float ScaledFrames(float own, unsigned percent) {
    if (!std::isfinite(own) || own <= 0.0f || percent >= 100) {
        return own;
    }
    return std::max(own * static_cast<float>(percent) / 100.0f,
                    std::min(own, static_cast<float>(CoopMinibossScale::kShortestFrames)));
}

// The request's ratio (a value of 0 or less means the game's own 1.0 to the game: left alone).
inline float ScaledRatio(float own, unsigned percent) {
    return !std::isfinite(own) || own <= 0.0f || percent >= 100 ? own : own * static_cast<float>(percent) / 100.0f;
}

// A counter by its key in the actor's counter component: two trees, at +0x20 and +0x40. A node: +0 the smaller keys, +8
// the larger, +0x18 its key. read(at, out, size) reads the game's memory. 0 when it is not there.
template <typename Read>
std::uint64_t FindCounter(std::uint64_t component, std::string_view key, const Read& read) {
    for (const std::uint64_t root : {component + 0x20, component + 0x40}) {
        std::uint64_t node = 0;
        if (!read(root, &node, sizeof node)) {
            return 0;
        }
        for (int depth = 0; node != 0 && depth < 64; ++depth) {
            std::uint64_t name = 0;
            if (!read(node + 0x18, &name, sizeof name) || name == 0) {
                return 0;
            }
            int order = 0;
            for (std::size_t i = 0; i <= key.size() && order == 0; ++i) {
                unsigned char theirs = 0;
                if (!read(name + i, &theirs, 1)) {
                    return 0;
                }
                order = (i < key.size() ? static_cast<unsigned char>(key[i]) : 0) - theirs;
            }
            if (order == 0) {
                return node;
            }
            if (!read(node + (order < 0 ? 0 : 8), &node, sizeof node)) {
                return 0;
            }
        }
    }
    return 0;
}

// What the wraps read.
class Table {
public:
    static constexpr std::size_t kSlots = 16;

    struct Entry {
        std::uint64_t client = 0;     // its game balance client: who asks for an attack
        std::uint64_t counters = 0;   // its counter component
        unsigned percent = 100;
    };

    bool Any() const { return count_.load(std::memory_order_acquire) != 0; }

    // An attack asked for by this client: its percent (100: not one of ours). Notes that its fight is on.
    unsigned Asks(std::uint64_t client) {
        for (Slot& s : slots_) {
            if (client != 0 && s.client.load(std::memory_order_acquire) == client) {
                s.asked.store(true, std::memory_order_relaxed);
                return s.percent.load(std::memory_order_relaxed);
            }
        }
        return 100;
    }
    unsigned OfCounters(std::uint64_t counters) const {
        for (const Slot& s : slots_) {
            if (counters != 0 && s.counters.load(std::memory_order_acquire) == counters) {
                return s.percent.load(std::memory_order_relaxed);
            }
        }
        return 100;
    }

    // The writer's.
    bool Asked(std::uint64_t client) const {
        for (const Slot& s : slots_) {
            if (client != 0 && s.client.load(std::memory_order_relaxed) == client) {
                return s.asked.load(std::memory_order_relaxed);
            }
        }
        return false;
    }
    // The enemies here now (any other goes); one past kSlots keeps the game's own waits.
    void Set(const std::vector<Entry>& entries) {
        const auto same = [](const Slot& s, const Entry& e) {
            return s.client.load(std::memory_order_relaxed) == e.client &&
                   s.counters.load(std::memory_order_relaxed) == e.counters;
        };
        for (Slot& s : slots_) {
            if (s.client.load(std::memory_order_relaxed) != 0 &&
                std::none_of(entries.begin(), entries.end(), [&](const Entry& e) { return same(s, e); })) {
                s.client.store(0, std::memory_order_release);
                s.counters.store(0, std::memory_order_release);
            }
        }
        std::size_t count = 0;
        for (const Entry& e : entries) {
            if (e.client == 0) {
                continue;
            }
            Slot* at = nullptr;
            for (Slot& s : slots_) {
                if (same(s, e)) {
                    at = &s;
                    break;
                }
                if (at == nullptr && s.client.load(std::memory_order_relaxed) == 0) {
                    at = &s;
                }
            }
            if (at == nullptr) {
                break;
            }
            at->percent.store(e.percent, std::memory_order_relaxed);
            if (!same(*at, e)) {
                at->asked.store(false, std::memory_order_relaxed);
                at->counters.store(e.counters, std::memory_order_release);
                at->client.store(e.client, std::memory_order_release);
            }
            ++count;
        }
        count_.store(count, std::memory_order_release);
    }

private:
    struct Slot {
        std::atomic<std::uint64_t> client{0}, counters{0};
        std::atomic<unsigned> percent{100};
        std::atomic<bool> asked{false};
    };
    std::array<Slot, kSlots> slots_{};
    std::atomic<std::size_t> count_{0};
};

inline Table& TheTable() {
    static Table table;
    return table;
}

// The fights of the enemies here, by their shared ids.
class Fights {
public:
    struct Here {
        std::uint64_t id = 0;        // the same number in every game
        std::uint64_t client = 0, counters = 0;
        unsigned players = 1;        // near it now
        unsigned enemies = 1;        // of its kind near it now, itself too
        bool at_once = false;        // AttackAtOnce: two of them keep the game's own waits
        // Another game may run its AI, so that ours never asks for its attacks: it attacks, and our Link is near it.
        bool attacks_us = false;
        bool hurt = false;           // it has lost life
        bool walks = false;          // Knuckle: its waits stay, its walk goes by the players
    };
    struct Values {
        bool on = false;
        unsigned players = 1;
    };
    struct Said {
        std::uint64_t id = 0;
        unsigned players = 1, enemies = 1, percent = 100;
        bool walks = false;   // the percent is a walking speed, not a wait
    };

    // Each frame, the living ones here. ask(id, players) gives the fight's own values (CoopEnhance::ForFight, open: one
    // player ahead of the group is joined until the first life is lost), hurt(id) tells that loss, over(id) ends it. Returns the fights whose percent changed, for the log.
    template <typename Ask, typename Hurt, typename Over>
    std::vector<Said> Frame(const std::vector<Here>& here, Table& table, const Ask& ask, const Hurt& hurt,
                            const Over& over) {
        std::vector<Said> said;
        std::vector<Table::Entry> entries;
        unsigned walk_percent = 100;
        for (const Here& h : here) {
            auto fight = fights_.find(h.id);
            if (fight == fights_.end() && (table.Asked(h.client) || h.attacks_us)) {
                fight = fights_.emplace(h.id, Fight{h.players, std::max(h.enemies, 1u), 100, h.at_once}).first;
            }
            unsigned percent = 100;
            if (fight != fights_.end()) {
                Fight& f = fight->second;
                const Values v = ask(h.id, f.players);
                if (h.hurt) hurt(h.id);
                if (h.walks) {
                    percent = v.on ? CoopMinibossScale::KnuckleSpeedPercent(v.players) : 100;
                    walk_percent = std::max(walk_percent, percent);
                } else {
                    percent = v.on && !(f.at_once && f.enemies > 1)
                                  ? CoopMinibossScale::RecoveryPercent(v.players, f.enemies) : 100;
                }
                if (percent != f.percent) {
                    f.percent = percent;
                    said.push_back({h.id, v.players, f.enemies, percent, h.walks});
                }
            }
            entries.push_back({h.client, h.counters, h.walks ? 100 : percent});
        }
        for (auto fight = fights_.begin(); fight != fights_.end();) {
            if (std::none_of(here.begin(), here.end(), [&](const Here& h) { return h.id == fight->first; })) {
                over(fight->first);
                fight = fights_.erase(fight);
            } else {
                ++fight;
            }
        }
        table.Set(entries);
        walk_percent_ = walk_percent;
        return said;
    }

    // How fast the Iron Knuckles here walk. One number: all of them share one parameter object of the game's.
    unsigned WalkPercent() const { return walk_percent_; }

    // The session went, or the walk stopped: every enemy is the game's own again.
    void Clear(Table& table) {
        fights_.clear();
        walk_percent_ = 100;
        table.Set({});
    }

private:
    struct Fight {
        unsigned players = 1, enemies = 1;   // at its start
        unsigned percent = 100;
        bool at_once = false;
    };
    std::map<std::uint64_t, Fight> fights_;
    unsigned walk_percent_ = 100;
};

inline Fights& TheFights() {   // (the objects walk's only)
    static Fights fights;
    return fights;
}

}  // namespace CoopMinibossFight
