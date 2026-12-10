// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_ocarina_sound.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <mutex>

#include "coop/protocol/messages.hpp"

namespace CoopOcarinaSound {

namespace {

// OcarinaMgr's table, read from its constructor (main + 0xe7c5d0 on).
constexpr std::array<const char*, kNoteCount> kNotes{
    "LowB", "LowC", "LowCsharp", "D", "Dsharp", "E",  "F",     "Fsharp",     "G",     "Gsharp",
    "A",    "Asharp", "B",       "C", "Csharp", "HighD", "HighDsharp", "HighE", "HighF"};

} // namespace

const char* NoteName(std::uint8_t note) {
    return note >= 1 && note <= kNoteCount ? kNotes[note - 1] : "";
}

std::string AssetName(std::uint8_t note) {
    const char* name = NoteName(note);
    return *name != '\0' ? std::string("Ocarina_") + name : std::string();
}

std::uint8_t NoteOf(std::uint64_t button) {
    switch (button) {
    // What the game itself plays for each key (run epona-seen-keys-fec750ad, 2026-11-26: its own emits per key,
    // coord-multiplayer/offline/epona-seen/hs-ocarina-keys/keys.txt; tools/autotest/ocarina_notes.py holds the same table).
    // The N64 layout: A = D, C-down = F, C-left = B, C-up = high D, C-right = A. Until 0.11.13 Y, X and A were
    // inferred from the prompt's order and wrong (A, B, high D).
    case kButtonL: return 4;   // D
    case kButtonR: return 7;   // F
    case kButtonY: return 13;  // B
    case kButtonX: return 16;  // HighD
    case kButtonA: return 11;  // A
    default: return 0;
    }
}

bool Playing(std::string_view command) {
    return command.starts_with("DemoOcarina") && command.find("MelodyGet") == std::string_view::npos;
}

std::optional<std::uint8_t> NoteSender::Update(bool playing, std::uint64_t buttons) {
    const std::uint64_t held = playing ? (buttons & kNoteButtons) : 0;
    const std::uint64_t pressed = held & ~held_;
    held_ = held;
    if (pressed != 0) {
        // The newest press wins; of two in the same frame, the higher note.
        std::uint64_t pick = 0;
        std::uint8_t note = 0;
        for (std::uint64_t bit = 1; bit != 0 && bit <= kNoteButtons; bit <<= 1) {
            if ((pressed & bit) != 0 && NoteOf(bit) > note) {
                note = NoteOf(bit);
                pick = bit;
            }
        }
        button_ = pick;
        sounding_ = note;
        return note;
    }
    if (sounding_ != 0 && (held & button_) == 0) {
        // Let go. Another note button still held sounds again (as the game
        // goes back to it; the highest if several); none: silence.
        button_ = 0;
        sounding_ = 0;
        for (std::uint64_t bit = 1; bit <= kNoteButtons; bit <<= 1) {
            if ((held & bit) != 0 && NoteOf(bit) > sounding_) {
                button_ = bit;
                sounding_ = NoteOf(bit);
            }
        }
        return sounding_;
    }
    return std::nullopt;
}

namespace {

// The twelve playbacks, ids kSongFirst on (the SLink "Ocarina" user's assets; Sound/Resource/Stream/*.bwav).
constexpr std::array<const char*, kSongCount> kSongs{
    "ZeldaLullaby", "EponaSong",     "SariaSong",    "SunSong",        "TimeSong",       "StormSong",
    "ForestMinuet", "FireBolero",    "WaterSerenade", "ShadowNocturne", "SpiritRequiem", "LightPrelude"};

std::string Hex(std::uint64_t v) {
    char out[24];
    std::snprintf(out, sizeof out, "%#llx", static_cast<unsigned long long>(v));
    return out;
}

} // namespace

std::uint8_t SoundId(std::string_view name) {
    constexpr std::string_view kPrefix = "Ocarina_";
    if (!name.starts_with(kPrefix)) {
        return 0;
    }
    const std::string_view rest = name.substr(kPrefix.size());
    for (std::size_t i = 0; i < kNotes.size(); ++i) {
        if (rest == kNotes[i]) return static_cast<std::uint8_t>(i + 1);
    }
    for (std::size_t i = 0; i < kSongs.size(); ++i) {
        if (rest == kSongs[i]) return static_cast<std::uint8_t>(kSongFirst + i);
    }
    return 0;
}

std::string SoundName(std::uint8_t id) {
    if (IsNote(id)) return AssetName(id);
    if (id >= kSongFirst && id < kSongFirst + kSongCount) return std::string("Ocarina_") + kSongs[id - kSongFirst];
    return {};
}

bool OpensSession(std::string_view command) {
    return Playing(command) || command.starts_with("Ocarina");
}

SessionRule::Step SessionRule::Update(const std::optional<std::string>& command, const std::string& scene,
                                      bool blocked, std::uint64_t now_ms) {
    const bool was = open_;
    bool cut = false;
    if (scene != scene_) {
        scene_ = scene;
        cut = open_;
        open_ = false;
    }
    if (blocked) {
        open_ = false;
    } else if (command && OpensSession(*command)) {
        open_ = true;
        last_ms_ = now_ms;
    } else if (open_ && now_ms >= last_ms_ && now_ms - last_ms_ >= kTailMs) {
        open_ = false;
    }
    return Step{open_, was && (cut || !open_)};
}

bool SongTracker::Catch(std::uint8_t id, std::uint64_t user, std::uint64_t now_ms) {
    if (id < kSongFirst || id > coop::protocol::kOcarinaSoundLast) {
        return false;
    }
    if (const auto it = last_.find(id); it != last_.end() && now_ms >= it->second && now_ms - it->second < kRepeatMs) {
        return false;
    }
    while (!starts_.empty() && now_ms >= starts_.front() && now_ms - starts_.front() >= 1000) {
        starts_.pop_front();
    }
    if (starts_.size() >= kStartsPerSecond || tracked_.size() >= kTrackedMax) {
        return false;
    }
    last_[id] = now_ms;
    starts_.push_back(now_ms);
    tracked_.push_back(Tracked{id, user, now_ms, 0});
    return true;
}

std::vector<std::uint8_t> SongTracker::Watch(std::uint64_t user, const Events& events, std::uint64_t now_ms) {
    std::vector<std::uint8_t> ended;
    auto& known = known_[user];
    std::set<std::uint64_t> bound;
    for (const auto& t : tracked_) {
        if (t.user == user && t.event != 0) bound.insert(t.event);
    }
    for (auto it = tracked_.begin(); it != tracked_.end();) {
        if (it->user != user) {
            ++it;
            continue;
        }
        const std::uint64_t age = now_ms >= it->caught_ms ? now_ms - it->caught_ms : 0;
        bool done = age >= kTrackLongestMs;
        if (!done && it->event == 0) {
            const std::string name = SoundName(it->id);
            std::uint64_t fresh = 0;
            std::uint64_t any = 0;
            for (const auto& [event, n] : events) {
                if (n != name || bound.contains(event)) continue;
                if (fresh == 0 && !known.contains(event)) fresh = event;
                if (any == 0) any = event;
            }
            if (fresh != 0) {
                it->event = fresh;
            } else if (age >= kBindMs) {
                it->event = any;
                done = any == 0;  // never seen in the list: it ended (or never played)
            }
            if (it->event != 0) bound.insert(it->event);
        } else if (!done) {
            done = std::none_of(events.begin(), events.end(), [&](const auto& e) { return e.first == it->event; });
        }
        if (done) {
            ended.push_back(it->id);
            it = tracked_.erase(it);
        } else {
            ++it;
        }
    }
    known.clear();
    for (const auto& e : events) known.insert(e.first);
    return ended;
}

std::vector<std::uint64_t> SongTracker::Users() const {
    std::vector<std::uint64_t> out;
    for (const auto& t : tracked_) {
        if (std::find(out.begin(), out.end(), t.user) == out.end()) out.push_back(t.user);
    }
    return out;
}

void SongTracker::Clear() {
    tracked_.clear();
    known_.clear();
}

namespace {

std::atomic<bool> g_open{false};
std::atomic<std::uint64_t> g_own_user{0};

struct Sender {
    std::mutex m;
    SessionRule rule;
    SongTracker tracker;
    std::string command;               // our command this frame (for the lines)
    std::set<std::string, std::less<>> said;  // names logged this session
    std::vector<Send> sends;
    std::vector<std::string> lines;
};
Sender& TheSender() {
    static Sender s;
    return s;
}

} // namespace

bool SessionOpen() {
    return g_open.load(std::memory_order_relaxed);
}

std::uint64_t OwnOcarinaUser() {
    return g_own_user.load(std::memory_order_relaxed);
}

void Caught(const std::string& name, std::uint64_t user, bool replay, std::uint64_t now_ms) {
    const std::uint8_t id = SoundId(name);
    if (!replay && IsNote(id)) {
        g_own_user.store(user, std::memory_order_relaxed);
    }
    auto& s = TheSender();
    std::lock_guard lock(s.m);
    if (!g_open.load(std::memory_order_relaxed)) {
        return;  // closed meanwhile
    }
    std::string what;
    if (replay) {
        what = "a replay (its cell is in a puppet block): not sent";
    } else if (id == 0) {
        what = "not on the list";
    } else if (IsNote(id)) {
        what = "note, still sent by the pad path";
    } else if (s.tracker.Catch(id, user, now_ms)) {
        s.sends.push_back(Send{id, coop::protocol::ocarina_sound::start});
        what = "sent id " + std::to_string(id);
    } else {
        what = "id " + std::to_string(id) + " not sent (limiter)";
    }
    if (s.said.size() < kHeardLinesMax && s.said.insert(name).second) {
        s.lines.push_back("ocarina heard: our game started '" + name + "' on user " + Hex(user) + " (cmd '" +
                          s.command + "'): " + what);
    }
}

std::vector<std::uint64_t> WatchedUsers() {
    if (!g_open.load(std::memory_order_relaxed)) {
        return {};  // the tracker is empty outside a session (Step clears it)
    }
    auto& s = TheSender();
    std::lock_guard lock(s.m);
    // The game's Ocarina user our notes went to is read every walk while the session is open, tracked or not: its
    // entries are then known before a song is caught, so a replay already playing there is never bound as ours.
    std::vector<std::uint64_t> users = s.tracker.Users();
    if (const std::uint64_t own = g_own_user.load(std::memory_order_relaxed);
        own != 0 && std::find(users.begin(), users.end(), own) == users.end()) {
        users.push_back(own);
    }
    return users;
}

void Watch(std::uint64_t user, const Events& events, std::uint64_t now_ms) {
    auto& s = TheSender();
    std::lock_guard lock(s.m);
    for (const std::uint8_t id : s.tracker.Watch(user, events, now_ms)) {
        s.sends.push_back(Send{id, coop::protocol::ocarina_sound::stop});
    }
}

FrameOut Step(const std::optional<std::string>& command, const std::string& scene, bool blocked,
              std::uint64_t now_ms) {
    auto& s = TheSender();
    std::lock_guard lock(s.m);
    const bool was = s.rule.open();
    const auto step = s.rule.Update(command, scene, blocked, now_ms);
    s.command = command.value_or(std::string());
    if (step.closed_now) {
        s.tracker.Clear();
        s.sends.push_back(Send{0, coop::protocol::ocarina_sound::stop_all});
        s.lines.push_back("ocarina heard: session closed (" + std::to_string(s.said.size()) + " names seen)");
        s.said.clear();
    }
    if (step.open && (!was || step.closed_now)) {
        s.lines.push_back("ocarina heard: session open (cmd '" + s.command + "')");
    }
    g_open.store(step.open, std::memory_order_relaxed);
    return FrameOut{std::exchange(s.sends, {}), std::exchange(s.lines, {})};
}

void ResetSender() {
    auto& s = TheSender();
    std::lock_guard lock(s.m);
    s.rule = SessionRule{};
    s.tracker = SongTracker{};
    s.command.clear();
    s.said.clear();
    s.sends.clear();
    s.lines.clear();
    g_open.store(false, std::memory_order_relaxed);
    g_own_user.store(0, std::memory_order_relaxed);
}

} // namespace CoopOcarinaSound

#ifdef LICHII_COOP

#include <chrono>

#include "common/logging.h"
#include "coop/host/session.hpp"
#include "coop/net/client.hpp"
#include "coop/protocol/messages.hpp"
#include "core/core.h"
#ifdef COOP_HOOKSHOT
#include "coop_runtime.h"
#else
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "hid_core/hid_types.h"
#endif

namespace CoopOcarinaSound {

namespace {

NoteSender g_sender;  // the present thread only

std::uint64_t Buttons(Core::System& system) {
#ifdef COOP_HOOKSHOT
    // Hookshot: the word its nn::hid gave the game (our patch's
    // HosCoopApi::pad_buttons), the same bits as the emulated pad's.
    (void)system;
    std::uint64_t buttons = 0;
    return CoopRuntime::PadButtons(buttons) ? buttons : 0;
#else
    auto& hid = system.HIDCore();
    for (const auto id : {Core::HID::NpadIdType::Player1, Core::HID::NpadIdType::Handheld}) {
        auto* c = hid.GetEmulatedController(id);
        if (c != nullptr && c->IsConnected()) {
            return static_cast<std::uint64_t>(c->GetNpadButtons().raw);
        }
    }
    return 0;
#endif
}

} // namespace

std::uint64_t OwnPadButtons(Core::System& system) {
    return Buttons(system);
}

void Frame(Core::System& system, const std::optional<std::string>& command,
           coop::host::Session* session, const std::string& scene, bool blocked) {
    // design-ocarina-songs-heard: the songs' session (co-op idle = no session: closed, nothing read in the wrap).
    const auto now_ms = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                       std::chrono::steady_clock::now().time_since_epoch())
                                                       .count());
    auto out = Step(command, scene, blocked || session == nullptr, now_ms);
    for (const auto& line : out.lines) {
        LOG_INFO(Core, "coop: {}", line);
    }
    if (session != nullptr && !out.sends.empty()) {
        static std::uint8_t seq = 0;  // the present thread only
        session->with_client([&](coop::net::Client& c) {
            for (const auto& s : out.sends) {
                c.send(coop::protocol::OcarinaSound{coop::protocol::kPlayerSelf, s.id, s.what, seq++});
            }
        });
    }
    const bool playing = command && Playing(*command);
    const auto note = g_sender.Update(playing, playing ? Buttons(system) : 0);
    if (!note || session == nullptr) {
        return;
    }
    session->with_client([&](coop::net::Client& c) {
        c.send(coop::protocol::OcarinaNote{coop::protocol::kPlayerSelf, *note});
    });
    LOG_INFO(Core, "coop: ocarina note {} ({}) sent", *note,
             *note != 0 ? AssetName(*note) : std::string("let go"));
}

} // namespace CoopOcarinaSound

#endif // LICHII_COOP
