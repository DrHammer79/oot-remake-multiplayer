// SPDX-License-Identifier: GPL-3.0-or-later
// design-ruto-meeting-under-way-0153: one game at a time for a scene only its starter can play (coop_scene_hold.h).
#include "coop_scene_hold.h"

#include <algorithm>
#include <cmath>

#include "coop/host/game_flags.hpp"  // flag_hash
#include "coop_boss_watch.h"    // SettingOf

namespace CoopSceneHold {

namespace {
// Read from the Banc files (romfs 1.1.1). A scene fits when all three hold: it waits for a named NPC's own AI (nobody can
// join it), it plays once for the group, and its end (`done`) is shared.
constexpr Row kOneGame[] = {
    // Its three areas and the air wall at the hole go by its own played flag (Level_Room_02_Prefab_d81f), a shared
    // story flag since 0.15.2 (coop_story.cpp).
    {"Get_StoneOfWater_MeetRuto", "InsideJabuJabuBelly", {1.5f, 95.5f, -73.5f}, 0x64d3877fu},
    // Mido after the Deku Tree: HavePlayedEvent.Dm_Kokiri_0145, the scene inside it (KokiriForest_Child_Level_All_02_35ae).
    {"KokiriForest_Get_StoneOfForest_Completed_Event", "KokiriForest", {19.1f, 116.0f, 3.6f}, 0x4fb5bc83u},
    // Nabooru as a child: HavePlayedEvent.Dm_DesertColossus_0025, its second inner scene (SpiritTemple_Level_Room_01).
    // The event's own played flag is not shared.
    {"SageOfSpirit_MeetNabooru", "SpiritTemple", {-8.9f, 111.3f, -26.7f}, 0xbba5040bu},
    // Saria's Song: HavePlayedEvent.Dm_MelodyGet_Saria (SacredForestMeadow_Child_Prefab_bbc3). Own flag not shared.
    {"SacredForestMeadow_Field_MelodyGet_Saria", "SacredForestMeadow", {-0.3f, 126.4f, -88.9f}, 0x35307febu},
    // Zelda in the courtyard: her area goes by the live quest step Goto_HyruleCastle Complete (HyruleCastle_Prefab_941f).
    // `done` is the event's own played flag, which can come first: CoopStory::ZeldaMetMend sets it 3 s after the last
    // inner scene (Dm_HrlCastle_0060). Never a lock for good: that same scene raises our own quest (CoopQuest kImpaCame).
    {"HyruleCastle_Goto_HyruleCastle_MeetZelda", "HyruleCastle", {8.6f, 148.4f, -249.2f}, 0xe4938d0eu, true},
};
constexpr std::size_t kLinesMax = 32;  // waiting to be taken

// The network, game and frame threads each read the clock: one may be a little behind.
std::uint64_t Gone(std::uint64_t from, std::uint64_t now) {
    return now > from ? now - from : 0;
}

float Apart(const Vec3& a, const Vec3& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

std::size_t IndexOf(const Row* row) {
    return static_cast<std::size_t>(row - kOneGame);
}
}  // namespace

std::span<const Row> Rows() {
    return kOneGame;
}

const Row* RowOf(std::string_view request) {
    const std::string_view setting = CoopBossWatch::SettingOf(request);
    for (const Row& row : kOneGame) {
        if (row.name == setting) return &row;
    }
    return nullptr;
}

void Book::Say(std::string line) {
    if (lines_.size() < kLinesMax) lines_.push_back("scene hold: " + std::move(line));
}

bool Book::Lives(std::size_t row, std::uint64_t now_us) const {
    return std::any_of(holds_.begin(), holds_.end(),
                       [&](const auto& h) { return h.first.second == row && now_us < h.second.until; });
}

bool Book::Heard(std::uint8_t player, std::string_view name, std::string_view scene, std::uint64_t now_us) {
    const Row* row = RowOf(name);
    if (row == nullptr || row->scene != scene) return false;
    std::lock_guard lock(mutex_);
    if (row->by_step) played_here_.try_emplace(IndexOf(row), false);
    Hold& h = holds_[{player, IndexOf(row)}];
    if (h.since == 0 || h.ended || Gone(h.heard, now_us) >= kSilentUs) {
        h = Hold{};
        h.since = std::max<std::uint64_t>(now_us, 1);
        Say("player " + std::to_string(player) + " plays " + std::string(row->name) + ": ours waits");
    }
    h.heard = now_us;
    // Past the limit the repeats hold nothing, until STORY_END or kSilentUs of silence (then it is a new start).
    h.until = std::min(now_us + kSilentUs, h.since + kHoldMaxUs);
    return true;
}

void Book::Ended(std::uint8_t player, std::uint32_t name, std::uint64_t now_us) {
    std::lock_guard lock(mutex_);
    for (auto& [key, h] : holds_) {
        if (key.first == player && !h.ended && coop::host::flag_hash(kOneGame[key.second].name) == name) {
            h.ended = true;
            h.until = std::min(h.until, now_us + kEndedUs);
        }
    }
}

// Our game asked by itself (not our way back) after a held ask: said once, with what tells a repeat by the asker (at
// once, at the same place) from our Link walking out and in again.
void Book::OwnAsk(Refused& r, std::size_t row, std::uint64_t now_us) {
    if (!r.said_again) {
        r.said_again = true;
        std::string line = std::string(kOneGame[row].name) + ": our game asked again by itself, " +
                           std::to_string(Gone(r.own_at, now_us) / 1000) + " ms after its last ask";
        if (r.place && link_) {
            line += ", " + std::to_string(static_cast<int>(Apart(*r.place, *link_) * 100.0f)) + " cm from there";
        }
        Say(std::move(line));
    }
    r.own_at = now_us;
}

bool Book::Gate(std::string_view request, std::uint64_t now_us) {
    const Row* row = RowOf(request);
    if (row == nullptr) return false;
    const std::size_t i = IndexOf(row);
    std::lock_guard lock(mutex_);
    if (scene_ != row->scene) return false;
    const auto done = done_.find(i);
    if (done == done_.end()) return false;
    if (done->second) {
        const auto played = played_here_.find(i);
        if (played == played_here_.end()) return false;
        if (!std::exchange(played->second, true)) {
            Say(std::string(row->name) + ": played by the group, our quest step still on its way: ours not started");
        }
        return true;
    }
    const auto it = refused_.find(i);
    // Our way back's own ask: it is no new ask of our game, so it starts no new count.
    const bool way_back =
        it != refused_.end() && it->second.asked_at != 0 && Gone(it->second.asked_at, now_us) < kAskAgeUs;
    if (!way_back && it != refused_.end()) OwnAsk(it->second, i, now_us);
    if (!Lives(i, now_us)) return false;
    if (way_back) return true;
    Refused& r = refused_[i];
    r.place = link_;
    r.own_at = now_us;
    r.asked_at = 0;
    r.asks = 0;
    return true;
}

Step Book::Tick(const Frame& frame, const std::function<std::optional<bool>(std::uint32_t)>& flag) {
    std::array<std::optional<bool>, std::size(kOneGame)> read{};  // (the game's memory: read before the lock)
    for (std::size_t i = 0; i < read.size(); ++i) {
        if (kOneGame[i].scene == frame.scene) read[i] = flag(kOneGame[i].done);
    }
    const std::uint64_t now = frame.now_us;
    Step step;
    std::lock_guard lock(mutex_);
    if (!frame.scene.empty() && frame.scene != scene_) {
        scene_ = frame.scene;
        refused_.clear();
        std::erase_if(holds_, [&](const auto& h) { return kOneGame[h.first.second].scene != scene_; });
        std::erase_if(played_here_, [&](const auto& p) { return kOneGame[p.first].scene != scene_; });
        if (ours_ && kOneGame[ours_->row].scene != scene_) ours_.reset();  // the others' holds end by silence
    }
    link_ = frame.link;
    done_.clear();
    for (std::size_t i = 0; i < read.size(); ++i) {
        if (read[i]) done_[i] = *read[i];
    }
    const auto open = [&](std::size_t i) {
        const auto d = done_.find(i);
        return d != done_.end() && !d->second;
    };

    for (auto it = holds_.begin(); it != holds_.end();) {
        Hold& h = it->second;
        const bool silent = Gone(h.heard, now) >= kSilentUs;
        if (now >= h.until && !h.said_over) {
            h.said_over = true;
            const char* why = h.ended ? "ended" : silent ? "silent 6 s" : "5 min";
            Say("player " + std::to_string(it->first.first) + "'s " + std::string(kOneGame[it->first.second].name) +
                " over (" + why + ")");
        }
        // Kept past the 5 min limit while its repeats still come (Heard starts no new hold then).
        it = now >= h.until && (h.ended || silent) ? holds_.erase(it) : std::next(it);
    }

    // Our own start. What the game asked before this session's first frame counts only if it still runs.
    std::span<const std::string> taken(frame.taken);
    if (std::exchange(fresh_, false)) {
        taken = taken.empty() || !frame.event_running.value_or(false) ? std::span<const std::string>{} : taken.last(1);
    }
    for (const std::string& name : taken) {
        const Row* row = RowOf(name);
        if (row == nullptr || row->scene != scene_) continue;
        const std::size_t i = IndexOf(row);
        refused_.erase(i);
        if (open(i)) ours_ = Ours{i, now, now, true};
    }
    if (ours_) {
        const Row& row = kOneGame[ours_->row];
        if (frame.event_running.value_or(false)) ours_->ran_at = now;
        // (not read for a moment, a load inside the scene: not over yet)
        if (Gone(ours_->ran_at, now) >= (frame.event_running ? kOverUs : kSilentUs)) {
            step.over = &row;
            ours_.reset();
        } else if (now >= ours_->say_at) {
            step.say = &row;
            step.first = std::exchange(ours_->first, false);
            ours_->say_at = now + kRepeatUs;
        }
    }

    for (auto it = refused_.begin(); it != refused_.end();) {
        const std::size_t i = it->first;
        Refused& r = it->second;
        if (const auto d = done_.find(i); d != done_.end() && d->second) {
            it = refused_.erase(it);  // the group has it
            continue;
        }
        if (!r.place) r.place = link_;
        ++it;
        if (step.ask != nullptr || ours_ || !open(i) || Lives(i, now) || !frame.can_start ||
            frame.event_running.value_or(true) || !link_ || !r.place || Apart(*link_, *r.place) > kPlaceM ||
            Gone(r.own_at, now) < kQuietUs || r.asks >= kAsksMax ||
            (r.asked_at != 0 && Gone(r.asked_at, now) < kAskAgainUs)) {
            continue;
        }
        r.asked_at = std::max<std::uint64_t>(now, 1);
        ++r.asks;
        step.ask = &kOneGame[i];
        Say(std::string(kOneGame[i].name) + " is open again and our Link still stands there: asking it through its asker (" +
            std::to_string(r.asks) + " of " + std::to_string(kAsksMax) + ")");
    }
    return step;
}

void Book::Loaded() {
    std::lock_guard lock(mutex_);
    refused_.clear();
    played_here_.clear();
}

void Book::Forget() {
    std::lock_guard lock(mutex_);
    holds_.clear();
    refused_.clear();
    done_.clear();
    played_here_.clear();
    ours_.reset();
    scene_.clear();
    link_.reset();
    fresh_ = true;
}

std::vector<std::string> Book::TakeLines() {
    std::lock_guard lock(mutex_);
    return std::exchange(lines_, {});
}

Book& TheBook() {
    static Book book;
    return book;
}

}  // namespace CoopSceneHold
