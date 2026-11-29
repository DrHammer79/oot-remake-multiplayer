// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_enemy_forms_unlock.h"

#include <algorithm>
#include <mutex>
#include <utility>

namespace CoopEnemyFormsUnlock {

namespace {

const std::vector<Counter> kCounters = {
#include "coop_enemy_defeat_counters.inc"
};

struct Shared {
    std::mutex mutex;
    Book book;
    Credits credits;
    std::uint64_t next_read_ms = 0;
};

Shared& The() {
    static Shared s;
    return s;
}

std::string Join(const std::vector<std::string>& kinds) {
    std::string out;
    for (const auto& k : kinds) {
        out += (out.empty() ? "" : ", ") + k;
    }
    return out.empty() ? "none" : out;
}

}  // namespace

const std::vector<Counter>& Counters() {
    return kCounters;
}

std::optional<Counter> CounterFor(std::string_view actor) {
    const auto it = std::lower_bound(kCounters.begin(), kCounters.end(), actor,
                                     [](const Counter& c, std::string_view a) { return c.actor < a; });
    if (it == kCounters.end() || it->actor != actor) {
        return std::nullopt;
    }
    return *it;
}

bool IsCounter(std::uint32_t hash) {
    return hash != 0 &&
           std::any_of(kCounters.begin(), kCounters.end(), [hash](const Counter& c) { return c.hash == hash; });
}

bool Book::Read(const std::vector<std::string_view>& kinds, const ReadInt& read) {
    bool changed = false;
    std::vector<std::string> order;
    std::map<std::string, bool, std::less<>> now;
    for (const auto kind : kinds) {
        std::string k(kind);
        if (now.count(k) != 0) {
            continue;
        }
        bool on = false;
        if (const auto c = CounterFor(kind)) {
            const auto n = read ? read(c->hash) : std::nullopt;
            if (n) {
                on = *n > 0;
            } else {
                on = Unlocked(kind);  // (not read this time: as it was)
            }
        }
        order.push_back(k);
        now[k] = on;
    }
    for (const auto& [k, on] : now) {
        if (on != Unlocked(k)) {
            changed = true;
        }
    }
    for (const auto& [k, on] : unlocked_) {
        if (on && now.count(k) == 0) {
            changed = true;  // (a kind no longer listed)
        }
    }
    order_ = std::move(order);
    unlocked_ = std::move(now);
    if (changed) {
        ++generation_;
    }
    return changed;
}

bool Book::Clear() {
    const bool changed = std::any_of(unlocked_.begin(), unlocked_.end(), [](const auto& e) { return e.second; });
    unlocked_.clear();
    order_.clear();
    if (changed) {
        ++generation_;
    }
    return changed;
}

bool Book::Unlocked(std::string_view kind) const {
    const auto it = unlocked_.find(kind);
    return it != unlocked_.end() && it->second;
}

std::vector<std::string> Book::Kinds() const {
    std::vector<std::string> out;
    for (const auto& k : order_) {
        if (Unlocked(k)) {
            out.push_back(k);
        }
    }
    return out;
}

bool Credits::Add(std::uint32_t hash) {
    if (!IsCounter(hash) || waiting_.size() >= kMax) {
        return false;
    }
    waiting_.push_back(hash);
    return true;
}

std::vector<std::uint32_t> Credits::Apply(const ReadInt& read, const WriteInt& write) {
    std::vector<std::uint32_t> done;
    std::deque<std::uint32_t> keep;
    std::map<std::uint32_t, std::int32_t> written;  // (two credits of one counter in one call: the second on the first)
    for (const auto hash : waiting_) {
        std::optional<std::int32_t> n;
        if (const auto it = written.find(hash); it != written.end()) {
            n = it->second;
        } else if (read) {
            n = read(hash);
        }
        if (!n || !write || !write(hash, *n + 1)) {
            keep.push_back(hash);
            continue;
        }
        written[hash] = *n + 1;
        done.push_back(hash);
    }
    waiting_ = std::move(keep);
    return done;
}

std::vector<std::string> Frame(bool switch_on, bool in_play, const std::vector<std::string_view>& kinds,
                               const ReadInt& read, const WriteInt& write, std::uint64_t now_ms) {
    std::vector<std::string> lines;
    auto& s = The();
    std::lock_guard lock(s.mutex);
    if (!switch_on || !in_play) {
        if (s.book.Clear()) {
            lines.push_back("no save in play: no kind unlocked");
        }
        s.next_read_ms = 0;
        return lines;
    }
    for (const auto hash : s.credits.Apply(read, write)) {
        std::string_view name = "?";
        for (const auto& c : kCounters) {
            if (c.hash == hash) {
                name = c.counter;
                break;
            }
        }
        lines.push_back("another game's kill credited to us: DefeatedEnemyNum." + std::string(name) + " +1");
        s.next_read_ms = 0;  // (read it back at once)
    }
    if (now_ms < s.next_read_ms) {
        return lines;
    }
    s.next_read_ms = now_ms + kReadMs;
    const auto before = s.book.Kinds();
    if (s.book.Read(kinds, read)) {
        lines.push_back("unlocked kinds (killed on this save): " + Join(s.book.Kinds()) + " (were " + Join(before) +
                        ")");
    }
    return lines;
}

bool Unlocked(std::string_view kind) {
    auto& s = The();
    std::lock_guard lock(s.mutex);
    return s.book.Unlocked(kind);
}

std::vector<std::string> UnlockedKinds() {
    auto& s = The();
    std::lock_guard lock(s.mutex);
    return s.book.Kinds();
}

std::uint64_t Generation() {
    auto& s = The();
    std::lock_guard lock(s.mutex);
    return s.book.Generation();
}

bool Credit(std::uint32_t counter_hash) {
    auto& s = The();
    std::lock_guard lock(s.mutex);
    return s.credits.Add(counter_hash);
}

}  // namespace CoopEnemyFormsUnlock
