// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_features.h"

#include <algorithm>
#include <atomic>
#include <utility>

namespace CoopRogueFeatures {

namespace wire = CoopRogueWire;
using RS = CoopRogue::RunState;

void Driver::End() {
    for (const Feature& f : list_) {
        if (f.on_run_end != nullptr) f.on_run_end(last_);
    }
    for (Slot& s : slots_) {
        s.heard.clear();
        s.heard_from = 0;
        s.gone_at.reset();
        s.each.clear();
    }
    run_id_ = 0;
    wave_ = 0;
    ours_ = false;
}

void Driver::Put(std::size_t i, Bytes value, const Now& now, std::uint64_t wall, const Io& io) {
    Slot& s = slots_[i];
    if (value == s.sent) return;
    if (!value.empty()) {
        if (!now.session) return;   // (as trial_run: nothing is set alone; it goes once a session is on)
        const std::uint64_t since = wall > s.sent_at ? wall - s.sent_at : 0;
        if (!s.sent.empty() && s.sent_state == now.run.state && since < list_[i].gap_ms) return;
    }
    const std::string problem = io.set(list_[i].key, value);
    s.sent = std::move(value);
    s.sent_at = wall;
    s.sent_state = now.run.state;
    if (!problem.empty() && !s.said) {
        s.said = true;
        io.log(std::string(list_[i].name) + ": value not kept: " + problem);
    }
}

void Driver::Hear(std::size_t i, const Now& now, std::uint64_t wall, const Io& io) {
    const Feature& f = list_[i];
    Slot& s = slots_[i];
    const std::optional<Bytes> value = now.session && now.from != 0 ? io.get(now.from, f.key) : std::nullopt;
    if (value) {
        if (const auto body = wire::Read(*value, now.run.run_id, f.least)) {
            s.heard_from = now.from;
            s.gone_at.reset();
            if (s.heard == *value) return;   // (a new owner's first value, the same as the old one's: no news)
            s.heard = *value;
            if (f.on_value != nullptr) f.on_value(now, now.from, *body);
            return;
        }
    }
    if (s.heard.empty()) return;
    // Its owner took it back (cleared, or a value that is not of this run); else its owner is gone, or a new one's
    // value is still on its way: kept for kKeepMs. (A new owner's old clear, of a run before, says nothing here.)
    const bool same = now.from != 0 && now.from == s.heard_from;
    if (!(same && now.session && (value || io.cleared(now.from, f.key)))) {
        if (!s.gone_at) s.gone_at = wall;
        if (wall < *s.gone_at || wall - *s.gone_at < kKeepMs) return;
    }
    s.heard.clear();
    s.heard_from = 0;
    s.gone_at.reset();
    if (f.on_value != nullptr) f.on_value(now, now.from, {});
}

void Driver::HearEach(std::size_t i, const Now& now, const Io& io) {
    const Feature& f = list_[i];
    Slot& s = slots_[i];
    const std::vector<std::uint8_t> others = now.session ? io.others() : std::vector<std::uint8_t>{};
    for (auto it = s.each.begin(); it != s.each.end();) {   // (a player who left)
        if (std::find(others.begin(), others.end(), it->first) != others.end()) {
            ++it;
            continue;
        }
        const std::uint8_t player = it->first;
        it = s.each.erase(it);
        if (f.on_value != nullptr) f.on_value(now, player, {});
    }
    for (const std::uint8_t player : others) {
        const std::optional<Bytes> value = io.get(player, f.key);
        const auto body = value ? wire::ReadAsk(*value, f.least) : std::nullopt;
        if (!body) {
            if (s.each.erase(player) != 0 && f.on_value != nullptr) f.on_value(now, player, {});
            continue;
        }
        Bytes& had = s.each[player];
        if (had == *value) continue;
        had = *value;
        if (f.on_value != nullptr) f.on_value(now, player, *body);
    }
}

void Driver::Step(const Now& now, std::uint64_t wall, const Io& io) {
    const bool on = now.run.state != RS::idle && now.run.run_id != 0;
    if (run_id_ != 0 && (!on || now.run.run_id != run_id_)) End();
    if (!on) {
        for (std::size_t i = 0; i < list_.size(); ++i) Put(i, {}, now, wall, io);
        return;
    }
    const bool first = run_id_ == 0;
    run_id_ = now.run.run_id;
    last_ = now;
    // Whose the run is. A guest that ends its own run alone is its owner from then on, in leaving (Run::Drop): it wrote
    // nothing and starts nothing now.
    if (!now.owner) {
        if (ours_) {   // (we hosted it: whatever its new owner has is news, no value too, after kKeepMs)
            for (Slot& s : slots_) {
                s.heard.assign(1, 0);   // (version 0: never a value)
                s.heard_from = 0;
                s.gone_at.reset();
            }
        }
        ours_ = false;
    } else if (!ours_ && now.run.state != RS::leaving) {
        ours_ = true;
        if (!first) {
            for (const Feature& f : list_) {
                if (f.on_take_over != nullptr) f.on_take_over(now);
            }
        }
    }
    for (const Feature& f : list_) {
        if (f.on_step != nullptr) f.on_step(now);
    }
    for (std::size_t i = 0; i < list_.size(); ++i) {
        if (list_[i].key.empty()) continue;
        if (list_[i].each) {
            HearEach(i, now, io);
        } else if (!now.owner) {
            Hear(i, now, wall, io);
        }
    }
    if (now.run.state == RS::waves && now.run.wave != wave_) {
        wave_ = now.run.wave;
        for (const Feature& f : list_) {
            if (f.on_wave_start != nullptr) f.on_wave_start(now);
        }
    }
    for (std::size_t i = 0; i < list_.size(); ++i) {
        const Feature& f = list_[i];
        if (f.key.empty() || f.pack == nullptr) continue;
        const bool writes = (f.each ? !now.owner || ours_ : ours_) && (!f.prop || now.props);
        const Bytes body = writes ? f.pack(now) : Bytes{};
        Bytes value = f.each ? wire::PackAsk(body) : wire::Pack(run_id_, body);
        if (value.empty() && !body.empty() && !slots_[i].said) {
            slots_[i].said = true;
            io.log(std::string(f.name) + ": value of " + std::to_string(body.size()) + " bytes is too long: not sent");
        }
        Put(i, std::move(value), now, wall, io);
    }
}

namespace {
std::atomic<std::uint8_t> g_my_kit{0};
}  // namespace
void SetMyKit(std::uint8_t kit) { g_my_kit.store(kit, std::memory_order_relaxed); }
std::uint8_t MyKit() { return g_my_kit.load(std::memory_order_relaxed); }

}  // namespace CoopRogueFeatures
